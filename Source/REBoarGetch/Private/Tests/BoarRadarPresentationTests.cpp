#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Gadget/BoarRadarGadget.h"
#include "Presentation/Gadget/BoarRadarPresentationComponent.h"
#include "Presentation/Gadget/BoarRadarPresentationData.h"
#include "Presentation/Gadget/BoarRadarPresentationMath.h"
#include "TimerManager.h"

// 反応演出のうち、World・音・画面を使わない計算（ビープの間隔・色）と、
// レーダーの使用開始・終了の通知で演出が開始・停止し、購読や状態が増えないことを確かめる。

namespace BoarRadarPresentationTests
{
	constexpr float Tolerance = 1.0e-4f;
	constexpr float MinInterval = 0.18f;
	constexpr float MaxInterval = 1.2f;

	/** 一定の強度でSeconds秒進め、鳴った回数を返す。 */
	int32 CountBeeps(FBoarRadarBeepScheduler& Scheduler, float Seconds, float Strength, bool bHasTarget, float Step = 1.0f / 60.0f)
	{
		int32 Count = 0;
		for (float T = 0.0f; T < Seconds - 1.0e-5f; T += Step)
			Count += Scheduler.Update(Step, Strength, bHasTarget, MinInterval, MaxInterval) ? 1 : 0;
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarBeepSchedulerTest, "REBoarGetch.Spec.Radar.Presentation.BeepInterval",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarBeepSchedulerTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarPresentationTests;

	TestEqual(TEXT("強度0は最長間隔"), FBoarRadarBeepScheduler::ComputeInterval(0.0f, MinInterval, MaxInterval), MaxInterval, Tolerance);
	TestEqual(TEXT("強度1は最短間隔"), FBoarRadarBeepScheduler::ComputeInterval(1.0f, MinInterval, MaxInterval), MinInterval, Tolerance);
	TestEqual(TEXT("強度0.5は中間（Lerp）"), FBoarRadarBeepScheduler::ComputeInterval(0.5f, MinInterval, MaxInterval), 0.69f, Tolerance);
	TestEqual(TEXT("最短・最長が逆でも短い方が最短"), FBoarRadarBeepScheduler::ComputeInterval(1.0f, MaxInterval, MinInterval), MinInterval, Tolerance);

	// 対象なし・強度0は鳴らない。
	FBoarRadarBeepScheduler Silent;
	TestEqual(TEXT("対象なしは無音"), CountBeeps(Silent, 3.0f, 0.8f, false), 0);
	TestEqual(TEXT("強度0は無音"), CountBeeps(Silent, 3.0f, 0.0f, true), 0);
	TestFalse(TEXT("無音中は発音状態でない"), Silent.IsSounding());

	// 対象を捉えた瞬間に1回鳴り、以後は間隔ごと。
	FBoarRadarBeepScheduler Scheduler;
	TestTrue(TEXT("捉えた最初のフレームで鳴る"), Scheduler.Update(1.0f / 60.0f, 0.5f, true, MinInterval, MaxInterval));
	TestFalse(TEXT("直後のフレームでは鳴らない"), Scheduler.Update(1.0f / 60.0f, 0.5f, true, MinInterval, MaxInterval));
	// 0.69秒間隔で2.3秒進めると3回（0.69・1.38・2.07付近。次は2.76付近）。
	TestEqual(TEXT("強度0.5は約0.69秒ごと"), CountBeeps(Scheduler, 2.3f, 0.5f, true), 3);

	// 1回の更新で鳴るのは最大1回（長いフレームでも連打しない）。
	FBoarRadarBeepScheduler Long;
	Long.Update(0.0f, 1.0f, true, MinInterval, MaxInterval);
	TestTrue(TEXT("長いフレームでも1回だけ鳴る"), Long.Update(2.0f, 1.0f, true, MinInterval, MaxInterval));
	TestEqual(TEXT("次は今の間隔だけ先"), Long.GetTimeUntilNextBeep(), MinInterval, Tolerance);

	// 強度が上がったら残り時間を新しい間隔まで縮める（遅い間隔のまま待たない）。
	FBoarRadarBeepScheduler Rising;
	Rising.Update(0.0f, 0.0001f, true, MinInterval, MaxInterval);
	TestTrue(TEXT("弱い反応の残り時間は長い"), Rising.GetTimeUntilNextBeep() > 1.0f);
	Rising.Update(0.01f, 1.0f, true, MinInterval, MaxInterval);
	TestTrue(TEXT("強くなったら最短間隔以内へ縮む"), Rising.GetTimeUntilNextBeep() <= MinInterval);

	// 対象の切替（強度が下がるだけで対象ありのまま）では待ち時間を作り直さず、すぐ鳴らない。
	FBoarRadarBeepScheduler Switching;
	Switching.Update(0.0f, 0.9f, true, MinInterval, MaxInterval);
	TestFalse(TEXT("強度が下がっても直後に重ねて鳴らない"), Switching.Update(0.05f, 0.3f, true, MinInterval, MaxInterval));

	// 一瞬見失ってすぐ捉え直しても、最短間隔が経つまでは鳴らさない。
	FBoarRadarBeepScheduler Flicker;
	TestTrue(TEXT("最初は鳴る"), Flicker.Update(0.0f, 0.5f, true, MinInterval, MaxInterval));
	TestFalse(TEXT("見失うと無音"), Flicker.Update(0.05f, 0.0f, false, MinInterval, MaxInterval));
	TestFalse(TEXT("0.05秒後に捉え直しても鳴らさない"), Flicker.Update(0.05f, 0.5f, true, MinInterval, MaxInterval));
	TestTrue(TEXT("最短間隔が経てば鳴る"), Flicker.Update(MinInterval, 0.5f, true, MinInterval, MaxInterval));

	// Resetで無音へ戻る。
	Flicker.Reset();
	TestFalse(TEXT("Reset後は発音状態でない"), Flicker.IsSounding());
	TestTrue(TEXT("Reset後に捉えたら待たずに鳴る"), Flicker.Update(0.0f, 0.5f, true, MinInterval, MaxInterval));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarSignalColorTest, "REBoarGetch.Spec.Radar.Presentation.SignalColor",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarSignalColorTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarPresentationTests;
	const FLinearColor Cyan(0.0f, 1.0f, 1.0f);
	const FLinearColor Yellow(1.0f, 1.0f, 0.0f);
	const FLinearColor Red(1.0f, 0.0f, 0.0f);
	auto Eval = [&](float S) { return FBoarRadarPresentationMath::EvaluateSignalColor(S, Cyan, Yellow, Red, 0.4f, 0.6f, 0.8f); };

	TestTrue(TEXT("無反応はシアン"), Eval(0.0f).Equals(Cyan, Tolerance));
	TestTrue(TEXT("弱い反応（0.4まで）はシアンのまま"), Eval(0.4f).Equals(Cyan, Tolerance));
	TestTrue(TEXT("0.5はシアンと黄の中間"), Eval(0.5f).Equals(FLinearColor(0.5f, 1.0f, 0.5f), Tolerance));
	TestTrue(TEXT("0.6で黄（中程度）"), Eval(0.6f).Equals(Yellow, Tolerance));
	TestTrue(TEXT("0.7は黄と赤の中間"), Eval(0.7f).Equals(FLinearColor(1.0f, 0.5f, 0.0f), Tolerance));
	TestTrue(TEXT("0.8で赤（最大反応）"), Eval(0.8f).Equals(Red, Tolerance));
	TestTrue(TEXT("0.8以上は赤のまま"), Eval(1.0f).Equals(Red, Tolerance));
	TestTrue(TEXT("範囲外は端の色"), Eval(2.0f).Equals(Red, Tolerance) && Eval(-1.0f).Equals(Cyan, Tolerance));

	TestEqual(TEXT("補間速度0は目標値そのまま"), FBoarRadarPresentationMath::SmoothSignal(0.0f, 0.7f, 0.016f, 0.0f), 0.7f, Tolerance);
	const float Smoothed = FBoarRadarPresentationMath::SmoothSignal(0.0f, 1.0f, 0.016f, 8.0f);
	TestTrue(TEXT("補間ありは目標へ少し近づく"), Smoothed > 0.0f && Smoothed < 1.0f);

	const float Phase = FBoarRadarPresentationMath::AdvanceWavePhase(0.0f, 0.5f, 0.0f, 1.0f, 3.0f);
	TestEqual(TEXT("強度0は待機速度（1周/秒×0.5秒＝π）"), Phase, PI, Tolerance);
	TestEqual(TEXT("波形の両端は0（包絡線）"), FBoarRadarPresentationMath::EvaluateWave(0.0f, 1.3f, 0.8f, 2.5f), 0.0f, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarPresentationLifecycleTest, "REBoarGetch.Spec.Radar.Presentation.Lifecycle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarPresentationLifecycleTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Initialization);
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
	AActor* Holder = World->SpawnActor<AActor>();
	AActor* PresenterOwner = World->SpawnActor<AActor>();
	// 正面20mのボア（強度0.5）。
	ABoarBase* Boar = World->SpawnActor<ABoarBase>(FVector(2000, 0, 0), FRotator::ZeroRotator, Spawn);
	FActorSpawnParameters Owned = Spawn;
	Owned.Owner = Holder;
	ABoarRadarGadget* Radar = World->SpawnActor<ABoarRadarGadget>(ABoarRadarGadget::StaticClass(), FTransform::Identity, Owned);
	if (!TestNotNull(TEXT("Holder"), Holder) || !TestNotNull(TEXT("PresenterOwner"), PresenterOwner)
		|| !TestNotNull(TEXT("Boar"), Boar) || !TestNotNull(TEXT("Radar"), Radar))
		return false;

	// C++のGadgetにはMeshが無く、既定の調整値にはビープ音源が無い（どちらも演出だけを省いて続ける）。
	AddExpectedMessage(TEXT("Material Slot"), EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("ビープ音源が未設定"), EAutomationExpectedMessageFlags::Contains, 0);
	auto* Presentation = NewObject<UBoarRadarPresentationComponent>(PresenterOwner);
	Presentation->RegisterComponent();
	Presentation->BindRadar(Radar);
	TestTrue(TEXT("レーダーへ接続"), Presentation->GetBoundRadar() == Radar);
	TestFalse(TEXT("装備しただけでは演出しない"), Presentation->IsPresentationActive());
	TestFalse(TEXT("装備しただけではTickしない"), Presentation->IsComponentTickEnabled());
	TestNull(TEXT("PlayerControllerでない持ち主にはHUDを作らない"), Presentation->GetWaveformWidget());

	auto Step = [&](float DeltaSeconds)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(DeltaSeconds);
		if (Presentation->IsComponentTickEnabled())
			Presentation->TickComponent(DeltaSeconds, LEVELTICK_All, nullptr);
	};

	for (int32 Cycle = 0; Cycle < 3; ++Cycle)
	{
		Radar->BeginUse(Holder);
		TestTrue(TEXT("使用開始で演出開始"), Presentation->IsPresentationActive());
		TestTrue(TEXT("使用中はTickする"), Presentation->IsComponentTickEnabled());
		TestTrue(TEXT("購読は1つだけ（使用開始の通知）"), Radar->OnRadarActiveChanged.Contains(Presentation, TEXT("HandleRadarActiveChanged")));

		const int32 BeepsBefore = Presentation->GetBeepCount();
		for (int32 i = 0; i < 90; ++i)
			Step(1.0f / 60.0f);
		TestTrue(TEXT("対象ありで表示用の強度が上がる"), Presentation->GetDisplayStrength() > 0.3f);
		TestTrue(TEXT("対象ありでビープする"), Presentation->GetBeepCount() > BeepsBefore);

		Radar->EndUse(Holder);
		TestFalse(TEXT("使用終了で演出停止"), Presentation->IsPresentationActive());
		TestFalse(TEXT("使用終了でTickしない"), Presentation->IsComponentTickEnabled());
		TestEqual(TEXT("使用終了で表示用の強度は0"), Presentation->GetDisplayStrength(), 0.0f);
		TestEqual(TEXT("使用終了で発光なし"), Presentation->GetFlash(), 0.0f);
	}

	// 対象がいなくなったら即無音（Hold中は無反応表示へ戻る）。
	Radar->BeginUse(Holder);
	Step(1.0f / 60.0f);
	Boar->Destroy();
	Step(0.1f);
	const int32 BeepsAfterLoss = Presentation->GetBeepCount();
	for (int32 i = 0; i < 120; ++i)
		Step(1.0f / 60.0f);
	TestEqual(TEXT("対象がいない間は鳴らない"), Presentation->GetBeepCount(), BeepsAfterLoss);
	TestTrue(TEXT("Hold中は演出を続ける"), Presentation->IsPresentationActive());
	TestTrue(TEXT("無反応表示へ戻っていく"), Presentation->GetDisplayStrength() < 0.2f);

	// Gadget Actorの破棄（装備解除・Level遷移）でも止まり、購読が残らない。
	// 検証用Worldの Actor は初期化されていないため、Destroy は EndPlay を呼ばない。本番の破棄と同じく先に EndPlay を通す。
	Radar->EndPlay(EEndPlayReason::Destroyed);
	Radar->Destroy();
	TestFalse(TEXT("Gadget破棄で演出停止"), Presentation->IsPresentationActive());
	Presentation->BindRadar(nullptr);
	TestNull(TEXT("接続を外す"), Presentation->GetBoundRadar());
	Presentation->Shutdown();
	return true;
}
#endif
