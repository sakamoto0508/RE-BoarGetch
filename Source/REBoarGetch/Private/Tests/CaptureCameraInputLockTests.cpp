#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Capture/CapturePresentationComponent.h"
#include "Component/HealthComponent.h"
#include "Core/BoarInitializationContext.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Gadget/GadgetBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"

// 捕獲カメラの再生中だけ操作と被弾を止め、終わればどちらも元へ戻ることを検証する。
// カメラの動きそのものはPIEで確認する。ここでは再生中を表すHandleを直接切り替える。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureCameraInputLockTest, "REBoarGetch.Spec.CaptureCameraInputLock",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureCameraInputLockTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;

	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass) || !TestNotNull(TEXT("既存Net BP"), NetClass))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Boar = World->SpawnActor<ABoarBase>(FVector(200, 0, 100), FRotator(0, 180, 0), Spawn);
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Boar"), Boar) || !TestNotNull(TEXT("Controller"), PC)
		|| !TestNotNull(TEXT("捕獲演出Component"), PC->CapturePresentation.Get()))
		return false;

	Boar->InitializeForStage();
	FBoarGadgetLoadoutContext Context;
	Context.bTemporary = true;
	Context.TestGadgetClass = NetClass;
	if (!TestTrue(TEXT("Netを保存なしで装備"), Player->InitializeForPlay(Context)))
		return false;

	Player->DispatchBeginPlay();
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);

	// UI生成を伴うPossessは通さず、操作対象の参照だけを結ぶ。
	PC->SetPawn(Player);
	Player->Controller = PC;

	FACFCameraSequenceHandle& Camera = PC->CapturePresentation->ActiveFocus;
	const FInputActionValue Forward(FVector2D(0.0, 1.0));
	UHealthComponent* Health = Player->GetHealthComponent();
	const float HealthStart = Health->GetCurrentHealth();

	// 1) カメラ再生前：移動とダッシュを受け付ける。
	PC->Move(Forward);
	TestFalse(TEXT("通常時は移動入力を受け付ける"), Player->ConsumeMovementInputVector().IsNearlyZero());
	PC->GadgetModifierStarted();
	PC->DashStarted();
	TestTrue(TEXT("通常時はダッシュできる"), Player->IsDashing());

	// 2) カメラ再生中：新しい入力を拒否し、離した通知だけは処理する。
	Camera = FACFCameraSequenceHandle(1);
	TestTrue(TEXT("再生中と判定する"), PC->IsCaptureCameraActive());
	PC->Move(Forward);
	TestTrue(TEXT("再生中は移動入力を積まない"), Player->ConsumeMovementInputVector().IsNearlyZero());
	PC->JumpStarted();
	TestFalse(TEXT("再生中はジャンプできない"), Player->bPressedJump);
	PC->GadgetStarted();
	TestFalse(TEXT("再生中はガジェットを使えない"), Player->bIsGadgetInUse);
	PC->DashCompleted();
	TestFalse(TEXT("再生中に離したダッシュが残らない"), Player->IsDashing());
	PC->DashStarted();
	TestFalse(TEXT("再生中は新しくダッシュできない"), Player->IsDashing());
	PC->GadgetModifierCompleted();
	TestFalse(TEXT("再生中に離したガジェット選択が残らない"), PC->bIsGadgetModifierHeld);

	// 3) カメラ再生中：突進が当たっても被弾しない。
	Boar->BeginChargeHitTracking();
	Player->HandleBoarContact(Boar);
	TestEqual(TEXT("再生中はHPが減らない"), Health->GetCurrentHealth(), HealthStart);
	TestFalse(TEXT("再生中はStunしない"), Player->IsStunned());

	// 4) カメラ終了：操作も被弾もすぐ元へ戻る。
	Camera.Invalidate();
	PC->Move(Forward);
	TestFalse(TEXT("終了後は移動入力を受け付ける"), Player->ConsumeMovementInputVector().IsNearlyZero());
	Player->HandleBoarContact(Boar);
	TestTrue(TEXT("終了後は被弾する"), Player->IsStunned());
	TestEqual(TEXT("終了後はHPが減る"), Health->GetCurrentHealth(), HealthStart - Player->ContactDamage);

	// 5) Stage停止は捕獲カメラと独立に、離した通知も含めて遮断する。
	PC->SetStageInputBlocked(true);
	TestFalse(TEXT("Stage停止中は入力を拒否する"), PC->CanProcessGameplayInput() || PC->CanProcessInputRelease());

	Boar->EndChargeHitTracking();
	return true;
}
#endif
