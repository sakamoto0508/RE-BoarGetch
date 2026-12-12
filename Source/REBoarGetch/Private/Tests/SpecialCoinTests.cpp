#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Component/SpecialCoinPresentationComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Presentation/SpecialCoinMotion.h"
#include "Stage/SpecialCoin.h"
#include "Player/BoarPlayerCharacter.h"
#include "TimerManager.h"

// 特別コインの待機・取得演出の回帰テスト。
// 見た目（大きさ・光り方・気持ちよさ）はPIEで確認する。ここでは位置がずれないこと、取得演出の段階、
// 取得通知が重なっても演出が1回だけで、最後にActorが非表示になることを検証する。

/** Componentの保護されたTickを直接進めるためのテスト専用の窓口（SpecialCoinPresentationComponent.hでfriend指定）。 */
struct FSpecialCoinPresentationTestAccess
{
	/** DeltaTime秒だけTickを進めます。 */
	static void Tick(USpecialCoinPresentationComponent* Component, float DeltaTime)
	{
		Component->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
	}

	/** 中断用Timerが実際に登録されているか確認します。 */
	static bool HasTimeout(const USpecialCoinPresentationComponent* Component)
	{
		return Component->GetWorld()->GetTimerManager().TimerExists(Component->CollectTimeout);
	}

	/** 取得演出の経過時間（秒）。 */
	static float CollectElapsed(const USpecialCoinPresentationComponent* Component)
	{
		return Component->CollectElapsed;
	}
};

namespace SpecialCoinTests
{
	constexpr float Tolerance = 1.0e-3f;
	/** 60fps相当の1フレーム（秒）。 */
	constexpr float FrameTime = 1.f / 60.f;
}

// 待機：回転角・位相は範囲内へ折り返し、何周しても基準位置からの上下Offsetが振れ幅を超えない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialCoinIdleMotionTest, "REBoarGetch.Spec.SpecialCoin.IdleMotion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpecialCoinIdleMotionTest::RunTest(const FString& Parameters)
{
	using namespace SpecialCoinTests;
	const FSpecialCoinIdleMotion Motion;
	TestEqual(TEXT("既定は約2.5秒で1回転"), 360.f / Motion.SpinDegreesPerSecond, 2.5f, Tolerance);

	FSpecialCoinIdleState State;
	TestEqual(TEXT("位相0では基準位置"), FSpecialCoinMotion::GetBobOffset(State, Motion), 0.f, Tolerance);

	float MaxOffset = 0.f;
	// 10分ぶん進めても角度・位相は範囲内で、Offsetは振れ幅に収まる（毎フレームの加算で高さがずれない）。
	for (int32 Frame = 0; Frame < 60 * 600; ++Frame)
	{
		State = FSpecialCoinMotion::Advance(State, FrameTime, Motion);
		MaxOffset = FMath::Max(MaxOffset, FMath::Abs(FSpecialCoinMotion::GetBobOffset(State, Motion)));
		if (State.SpinDegrees < 0.f || State.SpinDegrees >= 360.f || State.BobPhase < 0.f || State.BobPhase >= 1.f)
		{
			AddError(FString::Printf(TEXT("%dフレームで範囲外: Spin=%f Phase=%f"), Frame, State.SpinDegrees, State.BobPhase));
			return false;
		}
	}
	TestTrue(TEXT("上下は振れ幅以内"), MaxOffset <= Motion.BobAmplitude + Tolerance);
	TestTrue(TEXT("上下に十分動いている"), MaxOffset > Motion.BobAmplitude * 0.95f);

	// 1周期進めると同じ高さへ戻る。
	FSpecialCoinIdleState Quarter;
	Quarter = FSpecialCoinMotion::Advance(Quarter, Motion.BobPeriod * 0.25f, Motion);
	TestEqual(TEXT("1/4周期で最上点"), FSpecialCoinMotion::GetBobOffset(Quarter, Motion), Motion.BobAmplitude, Tolerance);
	const FSpecialCoinIdleState Later = FSpecialCoinMotion::Advance(Quarter, Motion.BobPeriod, Motion);
	TestEqual(TEXT("1周期後に同じ高さ"), FSpecialCoinMotion::GetBobOffset(Later, Motion), Motion.BobAmplitude, Tolerance);

	const FSpecialCoinIdleState Fast = FSpecialCoinMotion::Advance(FSpecialCoinIdleState(), 0.5f, Motion, 2.f);
	TestEqual(TEXT("回転の倍率は角度だけに掛かる"), Fast.SpinDegrees, Motion.SpinDegreesPerSecond, Tolerance);
	return true;
}

// 反射：表裏どちらの面でも正面までの残り角度が求まり、正面の手前で1回だけ始まり、正面を向いた時に帯がFacingRatioまで進んでいる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialCoinShineTimingTest, "REBoarGetch.Spec.SpecialCoin.ShineTiming",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpecialCoinShineTimingTest::RunTest(const FString& Parameters)
{
	using namespace SpecialCoinTests;
	const FSpecialCoinIdleMotion Idle;
	const FSpecialCoinShineMotion Shine;
	const float Spin = Idle.SpinDegreesPerSecond;

	TestEqual(TEXT("正面まで90度"), FSpecialCoinMotion::GetDegreesUntilFacing(0.f, 90.f, Spin), 90.f, Tolerance);
	TestEqual(TEXT("裏面が向いていれば0度"), FSpecialCoinMotion::GetDegreesUntilFacing(10.f, 190.f, Spin), 0.f, Tolerance);
	TestEqual(TEXT("通り過ぎたら次の面まで"), FSpecialCoinMotion::GetDegreesUntilFacing(100.f, 90.f, Spin), 170.f, Tolerance);
	TestEqual(TEXT("逆回転"), FSpecialCoinMotion::GetDegreesUntilFacing(100.f, 90.f, -Spin), 10.f, Tolerance);

	// 2回転（＝正面を4回）進め、始まる回数と、始まりから正面までの時間を確かめる。
	for (const float Direction : {1.f, -1.f})
	{
		constexpr float CameraYaw = 37.f;
		const float FrameDegrees = Spin * Direction * FrameTime;
		float Yaw = CameraYaw + 90.f;
		float Previous = FSpecialCoinMotion::GetDegreesUntilFacing(Yaw, CameraYaw, Spin * Direction);
		int32 StartCount = 0;
		for (int32 Frame = 0; Frame < FMath::RoundToInt(720.f / (Spin * FrameTime)); ++Frame)
		{
			Yaw += FrameDegrees;
			const float Current = FSpecialCoinMotion::GetDegreesUntilFacing(Yaw, CameraYaw, Spin * Direction);
			if (FSpecialCoinMotion::ShouldStartShine(Previous, Current, Spin * Direction, Shine))
			{
				++StartCount;
				TestEqual(TEXT("正面を向いた時に帯がFacingRatioまで進む"), Current / Spin,
					Shine.SweepDuration * Shine.FacingRatio, FrameTime + Tolerance);
			}
			Previous = Current;
		}
		TestEqual(TEXT("半回転ごとに1回だけ始まる"), StartCount, 4);
	}
	TestFalse(TEXT("回転が止まっていれば始まらない"), FSpecialCoinMotion::ShouldStartShine(50.f, 50.f, 0.f, Shine));
	return true;
}

// 取得：既定値（0.10／0.30／0.50秒、1.0→1.3→0、上昇40cm）の各段階。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialCoinCollectPhasesTest, "REBoarGetch.Spec.SpecialCoin.CollectPhases",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpecialCoinCollectPhasesTest::RunTest(const FString& Parameters)
{
	using namespace SpecialCoinTests;
	const FSpecialCoinCollectTimeline Timeline;

	const FSpecialCoinCollectPose Start = FSpecialCoinMotion::EvaluateCollect(0.f, Timeline);
	TestFalse(TEXT("開始時は演出中"), Start.bFinished);
	TestEqual(TEXT("開始時は等倍"), Start.Scale, 1.f, Tolerance);
	TestEqual(TEXT("開始時は発光なし"), Start.Glow, 0.f, Tolerance);

	const FSpecialCoinCollectPose Peak = FSpecialCoinMotion::EvaluateCollect(0.10f, Timeline);
	TestEqual(TEXT("0.10秒で拡大の頂点"), Peak.Scale, Timeline.PopScale, Tolerance);
	TestEqual(TEXT("0.10秒で発光が最大"), Peak.Glow, 1.f, Tolerance);
	TestEqual(TEXT("0.10秒まではまだ上昇しない"), Peak.Rise, 0.f, Tolerance);

	const FSpecialCoinCollectPose Risen = FSpecialCoinMotion::EvaluateCollect(0.30f, Timeline);
	TestEqual(TEXT("0.30秒で上昇し切る"), Risen.Rise, Timeline.RiseHeight, Tolerance);
	TestEqual(TEXT("0.30秒まで拡大を保つ"), Risen.Scale, Timeline.PopScale, Tolerance);

	const FSpecialCoinCollectPose Shrinking = FSpecialCoinMotion::EvaluateCollect(0.40f, Timeline);
	TestTrue(TEXT("縮小中"), Shrinking.Scale < Timeline.PopScale && Shrinking.Scale > 0.f);

	const FSpecialCoinCollectPose End = FSpecialCoinMotion::EvaluateCollect(0.50f, Timeline);
	TestTrue(TEXT("0.50秒で終了"), End.bFinished);
	TestEqual(TEXT("終了時は大きさ0"), End.Scale, 0.f, Tolerance);

	// 時刻を前後させても段階が逆走せず、値が壊れない。
	FSpecialCoinCollectTimeline Unordered;
	Unordered.PopEndTime = 0.4f;
	Unordered.RiseEndTime = 0.1f;
	Unordered.Duration = 0.3f;
	for (float Time = 0.f; Time < 0.3f; Time += 0.01f)
	{
		const FSpecialCoinCollectPose Pose = FSpecialCoinMotion::EvaluateCollect(Time, Unordered);
		if (!FMath::IsFinite(Pose.Scale) || !FMath::IsFinite(Pose.Rise) || Pose.Glow < 0.f || Pose.Glow > 1.f || Pose.bFinished)
		{
			AddError(FString::Printf(TEXT("%.2f秒で値が不正: Scale=%f Rise=%f Glow=%f"), Time, Pose.Scale, Pose.Rise, Pose.Glow));
			return false;
		}
	}
	TestTrue(TEXT("前後した設定でもDurationで終了"), FSpecialCoinMotion::EvaluateCollect(0.3f, Unordered).bFinished);
	return true;
}

// Actorとの接続：取得通知が2回来ても演出は1回だけで、終了時にActorが非表示になりTickが止まる。待機中は基準位置からずれない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialCoinPresentationLifecycleTest, "REBoarGetch.Spec.SpecialCoin.PresentationLifecycle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpecialCoinPresentationLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace SpecialCoinTests;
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

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASpecialCoin* Coin = World->SpawnActor<ASpecialCoin>(ASpecialCoin::StaticClass(), FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("コイン"), Coin))
		return false;

	USpecialCoinPresentationComponent* Visual = NewObject<USpecialCoinPresentationComponent>(Coin, TEXT("Visual"));
	Visual->SetupAttachment(Coin->GetRootComponent());
	Visual->SparkleEffect = nullptr;   // Niagaraを使わずに接続だけを確かめる
	Visual->TwinkleEffect = nullptr;
	Visual->CollectEffect = nullptr;
	Visual->CollectSound = nullptr;
	Visual->RegisterComponent();
	Coin->DispatchBeginPlay();

	TestFalse(TEXT("未取得"), Coin->IsCollected());
	TestTrue(TEXT("待機中はTickする"), Visual->IsComponentTickEnabled());

	const FVector Base = Visual->GetRelativeLocation() - FVector(0.f, 0.f,
		FSpecialCoinMotion::GetBobOffset(FSpecialCoinIdleState(), Visual->IdleMotion));
	float MaxDeviation = 0.f;
	for (int32 Frame = 0; Frame < 60 * 30; ++Frame)
	{
		FSpecialCoinPresentationTestAccess::Tick(Visual, FrameTime);
		const FVector Offset = Visual->GetRelativeLocation() - Base;
		MaxDeviation = FMath::Max(MaxDeviation, FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)));
		MaxDeviation = FMath::Max(MaxDeviation, FMath::Abs(Offset.Z) - Visual->IdleMotion.BobAmplitude);
	}
	TestTrue(TEXT("30秒待機しても基準位置からずれない"), MaxDeviation <= Tolerance);

	const USphereComponent* Trigger = Coin->FindComponentByClass<USphereComponent>();
	if (TestNotNull(TEXT("取得判定"), Trigger))
	{
		TestEqual(TEXT("取得判定は浮遊で動かない"), Trigger->GetRelativeLocation(), FVector::ZeroVector);
	}

	// GameModeの無いWorldでは進捗登録に失敗する。取得演出に進まず再試行できる状態を保つ。
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	auto* Player = PlayerClass ? World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn) : nullptr;
	if (!TestNotNull(TEXT("取得を試すPlayer"), Player))
		return false;
	TestFalse(TEXT("登録失敗"), Coin->TryCollect(Player));
	TestFalse(TEXT("未取得のまま"), Coin->IsCollected());
	TestTrue(TEXT("判定維持"), Coin->GetActorEnableCollision());
	TestFalse(TEXT("演出を開始しない"), Visual->IsPlayingCollect());

	// 取得成立の通知（GameModeを使わない検証Worldなので、ASpecialCoin::TryCollectが行う通知だけを再現する）。
	Coin->OnCollectPresentationRequested().Broadcast();
	TestTrue(TEXT("中断用Timerを開始"), FSpecialCoinPresentationTestAccess::HasTimeout(Visual));
	TestTrue(TEXT("取得演出が始まる"), Visual->IsPlayingCollect());
	FSpecialCoinPresentationTestAccess::Tick(Visual, 0.2f);
	Coin->OnCollectPresentationRequested().Broadcast();
	TestEqual(TEXT("2回目の通知で演出をやり直さない"), FSpecialCoinPresentationTestAccess::CollectElapsed(Visual), 0.2f, Tolerance);
	TestFalse(TEXT("演出中はまだ見えている"), Coin->IsHidden());

	FSpecialCoinPresentationTestAccess::Tick(Visual, 0.4f);
	TestFalse(TEXT("演出が終わる"), Visual->IsPlayingCollect());
	TestTrue(TEXT("終了時にActorを非表示"), Coin->IsHidden());
	TestFalse(TEXT("終了後にTimerを残さない"), FSpecialCoinPresentationTestAccess::HasTimeout(Visual));
	TestFalse(TEXT("終了後に購読を残さない"), Coin->OnCollectPresentationRequested().IsBound());
	TestFalse(TEXT("終了後はTickしない"), Visual->IsComponentTickEnabled());

	Coin->OnCollectPresentationRequested().Broadcast();
	TestFalse(TEXT("終了後の通知で再生しない"), Visual->IsPlayingCollect());
	ASpecialCoin* Interrupted = World->SpawnActor<ASpecialCoin>();
	if (!TestNotNull(TEXT("中断検証のコイン"), Interrupted))
		return false;
	auto* InterruptedVisual = NewObject<USpecialCoinPresentationComponent>(Interrupted);
	InterruptedVisual->SetupAttachment(Interrupted->GetRootComponent());
	InterruptedVisual->RegisterComponent();
	Interrupted->DispatchBeginPlay();
	Interrupted->OnCollectPresentationRequested().Broadcast();
	TestTrue(TEXT("中断前は取得演出中"), InterruptedVisual->IsPlayingCollect());
	InterruptedVisual->DestroyComponent();
	TestTrue(TEXT("演出の中断で非表示"), Interrupted->IsHidden());
	TestFalse(TEXT("中断後に購読を残さない"), Interrupted->OnCollectPresentationRequested().IsBound());
	return true;
}
#endif
