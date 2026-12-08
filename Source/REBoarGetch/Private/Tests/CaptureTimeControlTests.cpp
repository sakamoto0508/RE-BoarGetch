#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Boar/BoarMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Presentation/CaptureTimeControl.h"

// FCaptureTimeControl・FPresentationAnimRateはWorldもActorも使わないため、経過時間・調整値・Meshの倍率を渡して判定だけを確かめる。

namespace CaptureTimeControlTests
{
	constexpr float Tolerance = 1.0e-4f;
}

// 段階（Hit Stop → Slow → Normal）と倍率（下限・移動をアニメーションに合わせるか）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureTimeControlPhaseTest, "REBoarGetch.Spec.CaptureTimeControl.Phase",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureTimeControlPhaseTest::RunTest(const FString& Parameters)
{
	using namespace CaptureTimeControlTests;
	FCaptureTimeControlSettings Settings;
	Settings.HitStopDuration = 0.1f;
	Settings.SlowDuration = 0.25f;

	TestTrue(TEXT("開始はHit Stop"), FCaptureTimeControl::GetPhase(0.0f, Settings) == ECaptureTimePhase::HitStop);
	TestTrue(TEXT("Hit Stopの長さちょうどでSlow"), FCaptureTimeControl::GetPhase(0.1f, Settings) == ECaptureTimePhase::Slow);
	TestTrue(TEXT("Slowの途中"), FCaptureTimeControl::GetPhase(0.3f, Settings) == ECaptureTimePhase::Slow);
	TestTrue(TEXT("Hit Stop+Slowを過ぎたらNormal"), FCaptureTimeControl::GetPhase(0.35f, Settings) == ECaptureTimePhase::Normal);

	FCaptureTimeControlSettings NoHitStop = Settings;
	NoHitStop.HitStopDuration = 0.0f;
	TestTrue(TEXT("Hit Stop 0ならすぐSlow"), FCaptureTimeControl::GetPhase(0.0f, NoHitStop) == ECaptureTimePhase::Slow);

	// 既定ではアニメーションと移動に同じ倍率を使う。
	const FCaptureTimeScale HitStop = FCaptureTimeControl::GetScale(ECaptureTimePhase::HitStop, Settings);
	TestEqual(TEXT("Hit Stopのアニメーション倍率"), HitStop.AnimRate, 0.01f, Tolerance);
	TestEqual(TEXT("移動もアニメーションと同じ倍率"), HitStop.MoveScale, 0.01f, Tolerance);
	const FCaptureTimeScale Normal = FCaptureTimeControl::GetScale(ECaptureTimePhase::Normal, Settings);
	TestEqual(TEXT("Normalは元の速さ（アニメーション）"), Normal.AnimRate, 1.0f);
	TestEqual(TEXT("Normalは元の速さ（移動）"), Normal.MoveScale, 1.0f);

	FCaptureTimeControlSettings Separate = Settings;
	Separate.bMatchMovementToAnimation = false;
	Separate.SlowMoveScale = 0.5f;
	Separate.SlowAnimRate = 0.0f;
	const FCaptureTimeScale Slow = FCaptureTimeControl::GetScale(ECaptureTimePhase::Slow, Separate);
	TestEqual(TEXT("別指定なら移動はSlow Move Scale"), Slow.MoveScale, 0.5f, Tolerance);
	TestEqual(TEXT("0は下限まで上げる"), Slow.AnimRate, FCaptureTimeControl::MinRate, Tolerance);
	return true;
}

// アニメーション倍率の控え：初回に元の値を控え、自分の値のままなら上書き・復元し、他の処理に変えられたら以後触らない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureTimeControlAnimRateTest, "REBoarGetch.Spec.CaptureTimeControl.AnimRate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureTimeControlAnimRateTest::RunTest(const FString& Parameters)
{
	using namespace CaptureTimeControlTests;

	FPresentationAnimRate Rate;
	const TOptional<float> First = Rate.Apply(0.8f, 0.5f);
	TestTrue(TEXT("初回は設定する"), First.IsSet());
	TestEqual(TEXT("元の倍率に掛ける"), First.Get(0.0f), 0.4f, Tolerance);

	// 段階が変わっても、控えた元の倍率に掛け直す（減速を重ねない）。
	const TOptional<float> Second = Rate.Apply(0.4f, 0.1f);
	TestEqual(TEXT("元の倍率に掛け直す"), Second.Get(0.0f), 0.08f, Tolerance);

	const TOptional<float> Restored = Rate.Restore(0.08f);
	TestEqual(TEXT("自分の値のままなら元へ戻す"), Restored.Get(0.0f), 0.8f, Tolerance);
	TestFalse(TEXT("戻したら設定中ではない"), Rate.bApplied);
	TestFalse(TEXT("設定していなければ戻さない"), Rate.Restore(0.8f).IsSet());

	// 他の処理が倍率を変えた：以後は設定も復元もしない。
	FPresentationAnimRate Taken;
	Taken.Apply(1.0f, 0.3f);
	TestFalse(TEXT("他の処理が変えたら設定しない"), Taken.Apply(2.0f, 0.3f).IsSet());
	TestTrue(TEXT("以後は触らない"), Taken.bOwnershipLost);
	TestFalse(TEXT("元の値へも戻さない"), Taken.Restore(2.0f).IsSet());
	TestFalse(TEXT("次の段階でも設定しない"), Taken.Apply(2.0f, 0.01f).IsSet());

	// 復元時に他の処理が変えていたら、その値を上書きしない。
	FPresentationAnimRate Changed;
	Changed.Apply(1.0f, 0.3f);
	TestFalse(TEXT("復元時に変わっていたら戻さない"), Changed.Restore(1.5f).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureLocalSlowTest, "REBoarGetch.Spec.CaptureTimeControl.LocalSlowRestore",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureLocalSlowTest::RunTest(const FString& Parameters)
{
	using namespace CaptureTimeControlTests;
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("局所減速を検証するWorld"), World))
		return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* First = World->SpawnActor<ABoarBase>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	auto* Second = World->SpawnActor<ABoarBase>(FVector(100.0, 0.0, 0.0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("最初のBoar"), First) || !TestNotNull(TEXT("2体目のBoar"), Second))
		return false;
	auto* Movement = Cast<UBoarMovementComponent>(First->GetCharacterMovement());
	if (!TestNotNull(TEXT("演出倍率を適用する移動コンポーネント"), Movement))
		return false;

	FCaptureLocalSlow Slow;
	const FCaptureTimeControlSettings Settings;
	constexpr float Radius = 300.f;
	Slow.Collect(World, FVector::ZeroVector, Radius);
	Slow.Apply(FCaptureTimeControl::GetScale(ECaptureTimePhase::HitStop, Settings));
	Slow.Collect(World, Second->GetActorLocation(), Radius);
	Slow.Apply(FCaptureTimeControl::GetScale(ECaptureTimePhase::Slow, Settings));
	TestEqual(TEXT("再収集した対象に減速が重ならない"), Movement->GetPresentationTimeScale(), Settings.SlowAnimRate, Tolerance);
	TestEqual(TEXT("同じ共有演出の2体目にも適用する"), Second->GetMesh()->GlobalAnimRateScale, Settings.SlowAnimRate, Tolerance);

	constexpr float GameplaySpeed = 500.f;
	Movement->MaxWalkSpeed = GameplaySpeed;
	Second->Destroy();
	Slow.Restore();
	Slow.Restore();
	TestEqual(TEXT("終了で移動の演出用倍率を戻す"), Movement->GetPresentationTimeScale(), 1.f, Tolerance);
	TestEqual(TEXT("終了でアニメーション倍率を戻す"), First->GetMesh()->GlobalAnimRateScale, 1.f, Tolerance);
	TestEqual(TEXT("演出中に変更したGameplay速度を保持する"), Movement->MaxWalkSpeed, GameplaySpeed, Tolerance);

	Slow.Apply(FCaptureTimeControl::GetScale(ECaptureTimePhase::Slow, Settings));
	TestEqual(TEXT("Pause解除後の再適用では対象を保持する"), Movement->GetPresentationTimeScale(), Settings.SlowAnimRate, Tolerance);
	Slow.Reset();
	TestEqual(TEXT("共有演出を破棄する前に演出用倍率を解除する"), Movement->GetPresentationTimeScale(), 1.f, Tolerance);
	return true;
}

#endif
