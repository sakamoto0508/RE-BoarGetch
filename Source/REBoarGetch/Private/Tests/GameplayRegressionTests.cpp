#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Boar/StateTree/BoarAttackPlayerTask.h"
#include "Gadget/GadgetComponent.h"
#include "Component/HealthComponent.h"
#include "Capture/CaptureComponent.h"
#include "Gadget/NetGadget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BoarPlayerCharacter.h"
#include "Core/BoarInitializationContext.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGameplayRegressionTest, "REBoarGetch.Spec.GameplayRegression",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGameplayRegressionTest::RunTest(const FString& Parameters)
{
	// PIE・実セーブを使わず、状態遷移と移動値の副作用だけを独立Worldで検証する。
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).
		CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("回帰検証World"), World))
		return false;

	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Boar = World->SpawnActor<ABoarBase>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass))
		return false;

	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(500, 0, 100), FRotator::ZeroRotator,
		Spawn);
	if (!TestNotNull(TEXT("Boar"), Boar) || !TestNotNull(TEXT("Player"), Player))
		return false;

	Boar->InitializeForStage();
	Boar->PerceivedPlayer = Player;
	Boar->PerceivedPlayerDistance = 100.f;
	Boar->ActiveSettings.PlayerAttackCooldown = 10.f;
	Boar->ActiveSettings.AttackRetreatDistance = 0.f;
	Boar->ActiveSettings.AttackRecoveryDuration = .5f;
	Boar->StartPlayerAttackCooldown();

	// 対象が見え続ける後退完了でも、予兆へ直帰せず硬直→判断終了になること。
	FStateTreeBoarAttackPlayerTask Task;
	FBoarAttackPlayerTaskInstanceData Data;
	Data.NPC = Boar;
	Data.Attack.Begin(FVector::ForwardVector);
	Data.Attack.TryStartCharge(FVector::ForwardVector, 0.f);
	Data.Attack.TryStartRetreat(true, false, 0.f);
	Data.Attack.RecordRetreatStart(Boar->GetActorLocation());
	Data.SavedMovement.WalkSpeed = Boar->GetCharacterMovement()->MaxWalkSpeed;
	Task.TickAttack(Data, .01f);
	TestTrue(TEXT("認識中でも必ず硬直へ進む"), Data.Attack.GetPhase() == EBoarChargeAttackPhase::Recovery);
	TestTrue(TEXT("硬直時間中は終了しない"), Task.TickAttack(Data, .1f) == EStateTreeRunStatus::Running);
	TestTrue(TEXT("硬直後はStateTreeへ判断を返す"), Task.TickAttack(Data, .5f) == EStateTreeRunStatus::Succeeded);
	TestFalse(TEXT("長いCooldown中は再攻撃不可"), Boar->CanStartPlayerAttack());
	Boar->NextPlayerAttackTime = 0.;
	TestTrue(TEXT("射程内かつCooldown終了なら再攻撃可能"), Boar->CanStartPlayerAttack());
	Boar->PerceivedPlayerDistance = Boar->GetPlayerAttackRange() + 1.f;
	TestFalse(TEXT("射程外では再攻撃不可"), Boar->CanStartPlayerAttack());

	// 同一個体で中断と再入場を繰り返し、予兆・突進の終了時以外にCooldownを延長しないことを確認する。
	Boar->PerceivedPlayerDistance = 100.f;
	Data.TargetPlayer = Player;
	auto BeginAttack = [&]()
	{
		Boar->NextPlayerAttackTime = 0.;
		FBoarAttackUtilities::BeginAttack(*Boar, Data.Attack, Data.SavedMovement);
	};
	BeginAttack();
	Task.FinishAttack(Data, Boar);
	TestFalse(TEXT("予兆中断時にCooldown開始"), Boar->IsPlayerAttackReady());
	BeginAttack();
	Task.TickAttack(Data, Boar->GetAttackTelegraphDuration());
	TestTrue(TEXT("突進中はCooldown未開始"), Boar->IsPlayerAttackReady() && Boar->IsPlayerAttackHitActive());
	const FVector Locked = Data.Attack.GetChargeDirection();
	const FVector OriginalLocation = Player->GetActorLocation();
	Player->SetActorLocation(FVector(0., 500., 100.));
	Task.TickAttack(Data, .01f);
	TestEqual(TEXT("移動したPlayerを追尾しない"), Data.Attack.GetChargeDirection(), Locked);
	Task.FinishAttack(Data, Boar);
	TestTrue(TEXT("突進中断時に接触終了とCooldown開始"), !Boar->IsPlayerAttackHitActive() && !Boar->IsPlayerAttackReady());
	Player->SetActorLocation(OriginalLocation);

	BeginAttack();
	Task.TickAttack(Data, Boar->GetAttackTelegraphDuration());
	Task.TickAttack(Data, Boar->GetChargeMaxDuration());
	TestTrue(TEXT("後退開始時にCooldown開始"), Data.Attack.GetPhase() == EBoarChargeAttackPhase::Retreat && !Boar->IsPlayerAttackReady());
	Boar->NextPlayerAttackTime = 0.;
	Task.FinishAttack(Data, Boar);
	Task.FinishAttack(Data, Boar);
	TestTrue(TEXT("後退中断とExitではCooldown再開なし"), Boar->IsPlayerAttackReady());

	// 捕獲による停止を攻撃終了が上書きしないことを独立した個体で確認する。
	auto* Captured = World->SpawnActor<ABoarBase>(FVector(1000., 0., 0.), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("攻撃中断検証の個体"), Captured))
		return false;
	Captured->InitializeForStage();
	FBoarAttackPlayerTaskInstanceData Interrupted;
	Interrupted.NPC = Captured;
	Interrupted.TargetPlayer = Player;
	FBoarAttackUtilities::BeginAttack(*Captured, Interrupted.Attack, Interrupted.SavedMovement);
	Task.TickAttack(Interrupted, Captured->GetAttackTelegraphDuration());
	TestTrue(TEXT("突進中に捕獲"), Captured->IsPlayerAttackHitActive() && Captured->CaptureComponent->Capture(nullptr));
	TestTrue(TEXT("捕獲時は失敗で終了"), Task.TickAttack(Interrupted, 0.f) == EStateTreeRunStatus::Failed);
	TestFalse(TEXT("捕獲後は接触判定を残さない"), Captured->IsPlayerAttackHitActive());
	TestTrue(TEXT("攻撃終了で移動を再開しない"), Captured->GetCharacterMovement()->MovementMode == MOVE_None);

	FBoarGadgetLoadoutContext Context;
	Context.bTemporary = true;
	Context.TestGadgetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));

	if (!TestTrue(TEXT("既存装備を保存なしで準備"), Player->InitializeForPlay(Context)))
		return false;

	auto* Net = Cast<ANetGadget>(Player->GetGadgetComponent()->GetCurrentGadget());
	if (!TestNotNull(TEXT("既存Net BP"), Net))
		return false;

	auto* Move = Player->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = FVector(123, 45, 678);
	const FVector BeforeVelocity = Move->Velocity;
	const float BeforeGravity = Move->GravityScale;
	const float BeforeControl = Move->AirControl;
	UPlayerAirNetDropComponent* AirNetDrop = Player->GetAirNetDropComponent();
	if (!TestNotNull(TEXT("空中アミComponent"), AirNetDrop))
		return false;

	AirNetDrop->SwingAnimation = nullptr;
	TestTrue(TEXT("演出欠落でも空中の使用方式を維持"), AirNetDrop->ShouldStart(Net));
	Player->StartGadgetUse();
	TestTrue(TEXT("演出欠落の拒否で速度を消さない"), Move->Velocity.Equals(BeforeVelocity));
	TestEqual(TEXT("拒否で重力を変えない"), Move->GravityScale, BeforeGravity);
	TestTrue(TEXT("拒否でCooldownを消費しない"), Net->CanUse());
	TestFalse(TEXT("拒否で操作ロックを残さない"), Player->bIsGadgetInUse);

	// Swingの長さにかかわらず、Swing/Dropのどちらでも上限が判定窓と移動設定を復元する。
	for (EAirNetDropPhase Phase : {EAirNetDropPhase::Swing, EAirNetDropPhase::Drop})
	{
		AirNetDrop->Phase = Phase;
		Player->bIsGadgetInUse = true;
		AirNetDrop->bMovementOverridden = true;
		AirNetDrop->SavedGravityScale = BeforeGravity;
		AirNetDrop->SavedAirControl = BeforeControl;
		AirNetDrop->MaxDiveDuration = .05f;
		AirNetDrop->DiveElapsed = 0.f;
		Move->GravityScale = 0.f;
		Move->AirControl = 0.f;
		Move->Velocity.Z = -900.f;
		Net->BeginCaptureWindow();
		AirNetDrop->TickDrop(.1f);
		TestTrue(
			TEXT("上限で急降下段階を抜ける"),
			AirNetDrop->GetPhase() != EAirNetDropPhase::Swing && AirNetDrop->GetPhase() != EAirNetDropPhase::Drop);
		TestEqual(TEXT("重力を復元"), Move->GravityScale, BeforeGravity);
		TestEqual(TEXT("空中操作を復元"), Move->AirControl, BeforeControl);
		TestEqual(TEXT("上限を超えたフレームで追加加速しない"), Move->Velocity.Z, -900.0);
		TestFalse(TEXT("Notify未到達でも判定窓を閉じる"), Net->IsCaptureWindowActive());
		Player->InterruptGadgetUse();
		TestFalse(TEXT("中断後は操作ロックを残さない"), Player->bIsGadgetInUse);
	}

	// 地上でもCooldown拒否をPlayerへ返し、演出・移動停止を開始しない。
	Move->SetMovementMode(MOVE_Walking);
	Move->Velocity = FVector(123, 45, 0);
	Net->Use(Player);
	TestFalse(TEXT("地上拒否検証のCooldownを開始"), Net->CanUse());
	TestFalse(TEXT("Componentは使用拒否を返す"), Player->GetGadgetComponent()->BeginUseCurrentGadget());
	Player->StartGadgetUse();
	TestFalse(TEXT("地上Cooldown中は操作ロックを開始しない"), Player->bIsGadgetInUse);
	TestTrue(TEXT("地上Cooldown中は移動速度を消さない"), Move->Velocity.Equals(FVector(123, 45, 0)));

	// 攻撃（突進）中でないBoarとの接触は無害。
	const float HealthBeforeContact = Player->GetHealthComponent()->GetCurrentHealth();
	Boar->EndChargeHitTracking();
	Player->HandleBoarContact(Boar);
	TestEqual(TEXT("攻撃中でない接触ではHPを減らさない"), Player->GetHealthComponent()->GetCurrentHealth(), HealthBeforeContact);
	TestFalse(TEXT("攻撃中でない接触ではStunを開始しない"), Player->bIsStunned);

	// 同じBoarでも捕獲中は接触無害、解放後は攻撃（突進）中の接触でダメージ対象へ戻る。
	Boar->BeginChargeHitTracking();
	TestTrue(TEXT("接触検証Boarを捕獲"), Boar->CaptureComponent->Capture(nullptr));
	Player->HandleBoarContact(Boar);
	TestEqual(TEXT("捕獲中の接触ではHPを減らさない"), Player->GetHealthComponent()->GetCurrentHealth(), HealthBeforeContact);
	TestFalse(TEXT("捕獲中の接触ではStunを開始しない"), Player->bIsStunned);
	TestTrue(TEXT("接触検証Boarを解放"), Boar->CaptureComponent->Release());
	Player->HandleBoarContact(Boar);
	TestTrue(TEXT("解放後の突進中の接触はダメージを与える"), Player->GetHealthComponent()->GetCurrentHealth() < HealthBeforeContact);
	Boar->EndChargeHitTracking();
	return true;
}
#endif
