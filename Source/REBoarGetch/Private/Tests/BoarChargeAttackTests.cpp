#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Boar/StateTree/BoarAttackPlayerTask.h"
#include "Boar/StateTree/BoarAttackTask.h"
#include "Cage/Cage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "StateTree.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarChargeProgressTest, "REBoarGetch.Spec.BoarCharge.Progress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarChargeProgressTest::RunTest(const FString& Parameters)
{
	using EPhase = EBoarChargeAttackPhase;
	FBoarChargeAttackExecutor First;
	FBoarChargeAttackExecutor Second;
	First.Begin(FVector::ForwardVector);
	Second.Begin(FVector::RightVector);
	First.AdvanceTime(-1.f);
	TestEqual(TEXT("負の時間は進めない"), First.GetElapsed(), 0.f);
	TestFalse(TEXT("予兆中は進まない"), First.TryStartCharge(FVector::RightVector, 1.f));
	First.AdvanceTime(100.f);
	TestTrue(TEXT("大きな時間でも予兆から突進だけ"), First.TryStartCharge(FVector::RightVector, 1.f));
	TestEqual(TEXT("余り時間を捨てる"), First.GetElapsed(), 0.f);
	TestFalse(TEXT("突進中は方向を更新できない"), First.TryStartCharge(FVector::ForwardVector, 0.f));
	TestEqual(TEXT("対象を失っても固定方向を向く"), First.GetFacing(FVector::ZeroVector), FVector::RightVector);
	TestEqual(TEXT("後退時は最新の認識を優先"), First.GetFacing(FVector::ForwardVector), FVector::ForwardVector);
	TestTrue(TEXT("別個体は予兆のまま"), Second.GetPhase() == EPhase::Telegraph && Second.GetElapsed() == 0.f);
	TestTrue(TEXT("零方向なら開始時の向きを維持"), Second.TryStartCharge(FVector::ZeroVector, 0.f)
		&& Second.GetChargeDirection() == FVector::RightVector);

	const FVector Start(500., 0., 0.);
	constexpr float Distance = 100.f;
	constexpr float Speed = 200.f;
	First.AdvanceTime(.5f);
	TestFalse(TEXT("接触前は突進を継続"), First.TryStartRetreat(false, false, 1.f));
	TestTrue(TEXT("Blocking Hitで後退"), First.TryStartRetreat(true, false, 1.f));
	First.RecordRetreatStart(Start);
	TestEqual(TEXT("後退開始時に時間をリセット"), First.GetElapsed(), 0.f);
	First.AdvanceTime(.1f);
	TestFalse(TEXT("高さだけでは終了しない"), First.TryStartRecovery(Start + FVector(0., 0., 200.), Distance, Speed));
	TestTrue(TEXT("水平距離で硬直へ"), First.TryStartRecovery(Start - FVector(Distance, 0., 0.), Distance, Speed));
	TestEqual(TEXT("硬直開始時に時間をリセット"), First.GetElapsed(), 0.f);
	TestFalse(TEXT("硬直の省略禁止"), First.IsRecoveryComplete(.5f));
	First.AdvanceTime(.5f);
	TestTrue(TEXT("硬直終了"), First.IsRecoveryComplete(.5f));
	First.Finish();
	TestFalse(TEXT("終了後は進めない"), First.IsActive());

	Second.AdvanceTime(1.f);
	TestTrue(TEXT("突進時間の上限で後退"), Second.TryStartRetreat(false, false, 1.f));
	Second.RecordRetreatStart(Start);
	Second.AdvanceTime(FBoarAttackUtilities::GetRetreatTimeLimit(Distance, Speed));
	TestTrue(TEXT("壁で動けなくても硬直へ"), Second.TryStartRecovery(Start, Distance, Speed));

	for (const EPhase Phase : {EPhase::Telegraph, EPhase::Charge, EPhase::Retreat, EPhase::Recovery})
	{
		First.Begin(FVector::ForwardVector);
		TestTrue(TEXT("再入場で予兆から初期化"), First.IsActive() && First.GetPhase() == EPhase::Telegraph
			&& First.GetElapsed() == 0.f && First.GetChargeDirection() == FVector::ForwardVector);
		if (Phase != EPhase::Telegraph)
		{
			First.TryStartCharge(FVector::RightVector, 0.f);
			TestTrue(TEXT("新しい突進は命中可能"), First.ClaimImpact());
			TestFalse(TEXT("同じ突進は再命中不可"), First.ClaimImpact());
		}
		if (Phase == EPhase::Retreat || Phase == EPhase::Recovery)
		{
			First.TryStartRetreat(false, true, 1.f);
			First.RecordRetreatStart(Start);
		}
		if (Phase == EPhase::Recovery)
			First.TryStartRecovery(Start, 0.f, Speed);

		const EBoarAttackCleanup Expected = Phase == EPhase::Recovery ? EBoarAttackCleanup::None
			: Phase == EPhase::Retreat ? EBoarAttackCleanup::RestoreOnly : EBoarAttackCleanup::RestoreAndNotify;
		TestTrue(TEXT("各段階の中断で残っている処理だけを実行"), First.Finish() == Expected && !First.IsActive());
		TestTrue(TEXT("Exitで復元・通知を繰り返さない"), First.Finish() == EBoarAttackCleanup::None);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarAttackBindingTest, "REBoarGetch.Spec.BoarCharge.Bindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarAttackBindingTest::RunTest(const FString& Parameters)
{
	const UStateTree* Tree = LoadObject<UStateTree>(nullptr, TEXT("/Game/REBoarGetch/AI/Boar/ST_Boar_Normal.ST_Boar_Normal"));
	if (!TestTrue(TEXT("既存StateTreeをリンクできる"), Tree && Tree->IsReadyToRun()))
		return false;

	bool bPlayer = false;
	bool bCage = false;
	for (const FConstStructView Node : Tree->GetNodes())
	{
		const auto* Player = Node.GetPtr<const FStateTreeBoarAttackPlayerTask>();
		const auto* Cage = Node.GetPtr<const FStateTreeBoarAttackTask>();
		if (!Player && !Cage)
			continue;

		bPlayer |= Player != nullptr;
		bCage |= Cage != nullptr;
		const FStateTreeNodeBase& Task = Node.Get<const FStateTreeNodeBase>();
		const UStruct* Type = Task.GetInstanceDataType();
		TestTrue(TEXT("InstanceData型を維持"), Type == (Player ? FBoarAttackPlayerTaskInstanceData::StaticStruct()
			: FBoarAttackTaskInstanceData::StaticStruct()));
		if (!TestTrue(TEXT("入力バインドあり"), Task.BindingsBatch.IsValid()))
			continue;

		TSet<FName> Targets;
		for (const auto& Copy : Tree->GetPropertyBindings().GetBatchCopies(Task.BindingsBatch))
		{
			const FProperty* Property = Copy.TargetLeafProperty;
			if (Property)
			{
				Targets.Add(Property->GetFName());
				AddInfo(FString::Printf(TEXT("%s: %s -> %s"), *Type->GetName(),
					Copy.SourceLeafProperty ? *Copy.SourceLeafProperty->GetName() : TEXT("Context"), *Property->GetName()));
			}
		}
		TestTrue(TEXT("NPC入力"), Targets.Contains(TEXT("NPC")));
		if (Cage)
			TestTrue(TEXT("TargetCage入力"), Targets.Contains(TEXT("TargetCage")));
		else
			TestNotNull(TEXT("TargetPlayerの反映を維持"), FindFProperty<FObjectProperty>(Type, TEXT("TargetPlayer")));
	}
	TestTrue(TEXT("両攻撃Taskを使用中"), bPlayer && bCage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarCageAttackTest, "REBoarGetch.Spec.BoarCharge.CageImpact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarCageAttackTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	const auto CageClass = LoadClass<ACage>(nullptr, TEXT("/Game/REBoarGetch/BP/Cage/BP_Cage.BP_Cage_C"));
	if (!TestNotNull(TEXT("既存の檻BP"), CageClass))
		return false;
	auto* Cage = World->SpawnActor<ACage>(CageClass, FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("檻"), Cage))
		return false;
	Cage->InitializeForStage();
	// 檻の中心からは遠く、表面だけが命中範囲に入る大きさにする。
	auto* Box = NewObject<UBoxComponent>(Cage);
	Box->SetupAttachment(Cage->GetRootComponent());
	constexpr float Extent = 200.f;
	Box->InitBoxExtent(FVector(Extent));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();

	float ExpectedHP = Cage->GetMaxHP();
	for (const float Side : {-1.f, 1.f})
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Location(Side * (Extent + 10.f), 0., 0.);
		auto* Boar = World->SpawnActor<ABoarBase>(Location, FRotator::ZeroRotator, Spawn);
		if (!TestNotNull(TEXT("攻撃個体"), Boar))
			return false;
		Boar->InitializeForStage();
		FBoarAttackTaskInstanceData Data;
		Data.NPC = Boar;
		Data.TargetCage = Cage;
		auto* Move = Boar->GetCharacterMovement();
		const float OriginalSpeed = Move->MaxWalkSpeed;
		const bool bOrient = Move->bOrientRotationToMovement;
		const bool bDesired = Move->bUseControllerDesiredRotation;
		FBoarAttackUtilities::BeginAttack(*Boar, Data.Attack, Data.SavedMovement);
		const FVector Direction = -Location.GetSafeNormal2D();
		auto Tick = [&](float Seconds, const FVector& Target, bool bReached = false)
		{
			return FBoarAttackUtilities::TickAttack(*Boar, Data.Attack, Data.SavedMovement, Seconds, Target, bReached);
		};
		Tick(Boar->GetAttackTelegraphDuration(), Direction);
		TestTrue(TEXT("表面距離で命中"), FStateTreeBoarAttackTask::TryHitCage(Data, *Boar, *Cage));
		TestFalse(TEXT("同じ個体の二重命中を拒否"), FStateTreeBoarAttackTask::TryHitCage(Data, *Boar, *Cage));
		ExpectedHP -= Boar->GetCageAttackDamage();
		TestEqual(TEXT("個体ごとのダメージを合算"), Cage->GetHP(), ExpectedHP);
		Tick(0.f, Direction, true);
		TestFalse(TEXT("後退で接触判定を終了"), Boar->IsPlayerAttackHitActive());
		Tick(FBoarAttackUtilities::GetRetreatTimeLimit(Boar->GetAttackRetreatDistance(), Boar->GetAttackRetreatSpeed()), Direction);
		TestEqual(TEXT("速度復元"), Move->MaxWalkSpeed, OriginalSpeed);
		TestTrue(TEXT("回転復元"), Move->bOrientRotationToMovement == bOrient && Move->bUseControllerDesiredRotation == bDesired);
		const FRotator Before = Boar->GetActorRotation();
		Tick(Boar->GetAttackRecoveryDuration(), FVector::RightVector);
		TestFalse(TEXT("檻は硬直中も旋回"), Boar->GetActorRotation().Equals(Before));
		TestTrue(TEXT("檻攻撃ではPlayer用Cooldownなし"), Boar->IsPlayerAttackReady());
	}

	// 距離だけでは命中しない位置で、同じ突進中の複数の接触通知を再現する。
	const FVector Outside(Extent + 500.f, 0., 0.);
	auto* Attacker = World->SpawnActor<ABoarBase>(Outside, FRotator::ZeroRotator);
	auto* OtherCage = World->SpawnActor<ACage>(CageClass, -Outside, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("接触検証用の個体"), Attacker) || !TestNotNull(TEXT("別の檻"), OtherCage))
		return false;
	Attacker->InitializeForStage();
	auto* OtherWall = NewObject<UBoxComponent>(OtherCage);
	OtherWall->SetupAttachment(OtherCage->GetRootComponent());
	OtherWall->SetCollisionProfileName(TEXT("BlockAll"));
	OtherWall->RegisterComponent();
	FBoarAttackTaskInstanceData ContactData;
	ContactData.NPC = Attacker;
	ContactData.TargetCage = Cage;
	FBoarAttackUtilities::BeginAttack(*Attacker, ContactData.Attack, ContactData.SavedMovement);
	FBoarAttackUtilities::TickAttack(*Attacker, ContactData.Attack, ContactData.SavedMovement,
		Attacker->GetAttackTelegraphDuration(), -FVector::ForwardVector, false);
	auto Notify = [&](UPrimitiveComponent* Wall, FVector Normal)
	{
		FHitResult Hit(Wall->GetOwner(), Wall, Wall->GetComponentLocation(), Normal);
		Hit.bBlockingHit = true;
		Attacker->NotifyHit(Attacker->GetCapsuleComponent(), Wall->GetOwner(), Wall, true,
			Hit.ImpactPoint, Normal, FVector::ZeroVector, Hit);
	};
	auto TryHit = [&]() { return FStateTreeBoarAttackTask::TryHitCage(ContactData, *Attacker, *Cage); };
	Notify(Box, FVector::UpVector);
	TestFalse(TEXT("歩行面は命中しない"), TryHit());
	Notify(OtherWall, FVector::ForwardVector);
	TestTrue(TEXT("別の檻でも後退条件は成立"), Attacker->HasChargeBlockingHit());
	TestFalse(TEXT("別の檻への接触では対象にダメージを与えない"), TryHit());
	Notify(Box, FVector::ForwardVector);
	Notify(Box, FVector::ForwardVector);
	Notify(OtherWall, FVector::ForwardVector);
	TestTrue(TEXT("後続の衝突があっても対象の壁への接触で命中"), TryHit());
	TestFalse(TEXT("接触が重複しても一撃一回"), TryHit());
	TestEqual(TEXT("接触によるダメージは一回分"), Cage->GetHP(), ExpectedHP - Attacker->GetCageAttackDamage());
	FBoarAttackUtilities::FinishAttack(Attacker, ContactData.Attack, ContactData.SavedMovement);
	TestFalse(TEXT("中断で壁の接触記録を破棄"), Attacker->HasChargeHitCage(*Cage));
	return true;
}
#endif
