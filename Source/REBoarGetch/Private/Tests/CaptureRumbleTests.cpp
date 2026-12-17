#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Capture/CapturePresentationComponent.h"
#include "Capture/CaptureRumble.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/BoarPlayerController.h"

// 実機のコントローラーが無くても確かめられる範囲を検証する：強さの時間変化と、PlayerControllerへの開始・更新・停止の依頼。
// 実際の振動の手触りは実機で確認する。

namespace CaptureRumbleTests
{
	constexpr float Tolerance = 1.0e-3f;

	FCaptureRumbleSettings MakeLinear(float Intensity, float Duration)
	{
		FCaptureRumbleSettings Settings;
		Settings.Intensity = Intensity;
		Settings.Fade = FBoarTweenSettings(Duration, EBoarEase::Linear);
		return Settings;
	}

	/** Handleの振動がControllerに残っているか。Updateは存在しないHandleに対して0を返す。 */
	bool IsPlayingOn(APlayerController* PC, FDynamicForceFeedbackHandle Handle)
	{
		return Handle != 0
			&& PC->PlayDynamicForceFeedback(.5f, -1.f, true, true, true, true, EDynamicForceFeedbackAction::Update, Handle) == Handle;
	}

	/** Controllerを置くだけの検証World。破棄はON_SCOPE_EXITで呼び出し側が行う。 */
	UWorld* CreateTestWorld()
	{
		const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
			ERHIFeatureLevel::Num, &Initialization);
		if (World)
		{
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}
		return World;
	}
}

// 強さ：開始値からEaseに沿って0まで弱まり、無音の設定では常に0。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureRumbleSampleTest, "REBoarGetch.Spec.CaptureRumble.Sample",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureRumbleSampleTest::RunTest(const FString& Parameters)
{
	using namespace CaptureRumbleTests;

	const FCaptureRumbleSettings Linear = MakeLinear(.8f, .4f);
	TestEqual(TEXT("開始時は設定した強さ"), FCaptureRumble::Sample(Linear, 0.f), .8f, Tolerance);
	TestEqual(TEXT("Linearの中間は半分"), FCaptureRumble::Sample(Linear, .2f), .4f, Tolerance);
	TestEqual(TEXT("時間を過ぎたら0"), FCaptureRumble::Sample(Linear, .4f), 0.f, Tolerance);
	TestEqual(TEXT("負の経過時間は開始時と同じ"), FCaptureRumble::Sample(Linear, -1.f), .8f, Tolerance);

	// Easeが変われば同じ時刻の強さが変わる（OutQuadは早く弱まり、InQuadは長く強さを保つ）。
	FCaptureRumbleSettings Out = Linear;
	Out.Fade.Ease = EBoarEase::OutQuad;
	FCaptureRumbleSettings In = Linear;
	In.Fade.Ease = EBoarEase::InQuad;
	TestTrue(TEXT("OutQuadは中間でLinearより弱い"), FCaptureRumble::Sample(Out, .2f) < FCaptureRumble::Sample(Linear, .2f));
	TestTrue(TEXT("InQuadは中間でLinearより強い"), FCaptureRumble::Sample(In, .2f) > FCaptureRumble::Sample(Linear, .2f));

	// Back・Elasticは進みが0～1の外へ出るが、強さはモーターの有効範囲に収める。
	FCaptureRumbleSettings Elastic = MakeLinear(1.f, 1.f);
	Elastic.Fade.Ease = EBoarEase::OutElastic;
	FCaptureRumbleSettings Back = MakeLinear(1.f, 1.f);
	Back.Fade.Ease = EBoarEase::InBack;
	for (float Age = 0.f; Age < 1.f; Age += .05f)
	{
		const float E = FCaptureRumble::Sample(Elastic, Age);
		const float B = FCaptureRumble::Sample(Back, Age);
		TestTrue(TEXT("Elasticでも0～1"), E >= 0.f && E <= 1.f);
		TestTrue(TEXT("Backでも0～1"), B >= 0.f && B <= 1.f);
	}

	// 無音の設定。
	FCaptureRumbleSettings Disabled = Linear;
	Disabled.bEnabled = false;
	FCaptureRumbleSettings ZeroTime = MakeLinear(.8f, 0.f);
	FCaptureRumbleSettings NoMotor = Linear;
	NoMotor.bLargeMotor = NoMotor.bSmallMotor = false;
	TestEqual(TEXT("無効なら0"), FCaptureRumble::Sample(Disabled, 0.f), 0.f, Tolerance);
	TestEqual(TEXT("時間0なら0"), FCaptureRumble::Sample(ZeroTime, 0.f), 0.f, Tolerance);
	TestTrue(TEXT("モーター未選択は無音扱い"), NoMotor.IsSilent());
	TestFalse(TEXT("既定値は振動する"), FCaptureRumbleSettings().IsSilent());
	return true;
}

// 再生：Controllerへ開始し、実時間で終われば止まる。再開・停止・Controller破棄でも振動を残さない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureRumblePlaybackTest, "REBoarGetch.Spec.CaptureRumble.Playback",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureRumblePlaybackTest::RunTest(const FString& Parameters)
{
	using namespace CaptureRumbleTests;

	UWorld* World = CreateTestWorld();
	if (!TestNotNull(TEXT("検証World"), World))
		return false;

	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto* PC = World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Controller"), PC))
		return false;

	const FCaptureRumbleSettings Settings = MakeLinear(.8f, .3f);
	FCaptureRumblePlayback Rumble;

	// 1) 開始と時間経過による終了。
	TestTrue(TEXT("開始できる"), Rumble.Start(PC, Settings));
	const FDynamicForceFeedbackHandle First = Rumble.GetHandle();
	TestTrue(TEXT("Controllerで振動している"), IsPlayingOn(PC, First));
	Rumble.Update(.1f);
	TestTrue(TEXT("途中は再生を続ける"), Rumble.IsActive() && IsPlayingOn(PC, First));
	Rumble.Update(.25f);
	TestFalse(TEXT("時間を過ぎたら停止扱い"), Rumble.IsActive());
	TestFalse(TEXT("Controllerからも消える"), IsPlayingOn(PC, First));

	// 2) 再生中に再開すると、古い振動を残さず1つだけ鳴らす。
	Rumble.Start(PC, Settings);
	const FDynamicForceFeedbackHandle Old = Rumble.GetHandle();
	Rumble.Start(PC, Settings);
	TestFalse(TEXT("古い振動は止まる"), IsPlayingOn(PC, Old));
	TestTrue(TEXT("新しい振動は鳴っている"), IsPlayingOn(PC, Rumble.GetHandle()));

	// 3) 明示的な停止（Pause・キャンセル）。2回呼んでも安全。
	const FDynamicForceFeedbackHandle Stopped = Rumble.GetHandle();
	Rumble.Stop();
	Rumble.Stop();
	TestFalse(TEXT("停止で再生中でなくなる"), Rumble.IsActive());
	TestFalse(TEXT("停止でControllerからも消える"), IsPlayingOn(PC, Stopped));

	// 4) 無音の設定・無効なControllerでは何も始めない。
	FCaptureRumbleSettings Disabled = Settings;
	Disabled.bEnabled = false;
	TestFalse(TEXT("無効設定では開始しない"), Rumble.Start(PC, Disabled));
	TestFalse(TEXT("Controllerなしでは開始しない"), Rumble.Start(nullptr, Settings));

	// 5) Controllerが先に破棄されても、更新・停止で落ちず停止扱いになる。
	Rumble.Start(PC, Settings);
	PC->Destroy();
	Rumble.Update(.05f);
	TestFalse(TEXT("Controller破棄後は停止扱い"), Rumble.IsActive());
	Rumble.Stop();
	return true;
}

// 捕獲演出Componentの調整値がBPに残っていて、演出のキャンセル（Clear・GameOver・Level遷移）で振動を止める。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureRumbleComponentTest, "REBoarGetch.Spec.CaptureRumble.Component",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureRumbleComponentTest::RunTest(const FString& Parameters)
{
	using namespace CaptureRumbleTests;

	const auto ControllerClass = LoadClass<ABoarPlayerController>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_BoarPlayerController.BP_BoarPlayerController_C"));
	if (!TestNotNull(TEXT("既存PlayerController BP"), ControllerClass))
		return false;

	const auto* Defaults = ControllerClass->GetDefaultObject<ABoarPlayerController>();
	if (!TestNotNull(TEXT("BPの捕獲演出Component"), Defaults->CapturePresentation.Get()))
		return false;
	TestFalse(TEXT("BPの既定では捕獲時に振動する"), Defaults->CapturePresentation->RumbleSettings.IsSilent());

	UWorld* World = CreateTestWorld();
	if (!TestNotNull(TEXT("検証World"), World))
		return false;

	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto* PC = World->SpawnActor<ABoarPlayerController>();
	if (!TestNotNull(TEXT("Controller"), PC) || !TestNotNull(TEXT("捕獲演出Component"), PC->CapturePresentation.Get()))
		return false;

	UCapturePresentationComponent* Presentation = PC->CapturePresentation;
	TestTrue(TEXT("振動を開始できる"), Presentation->CaptureRumble.Start(PC, MakeLinear(.8f, 1.f)));
	const FDynamicForceFeedbackHandle Handle = Presentation->CaptureRumble.GetHandle();

	Presentation->CancelPresentation(false);
	TestFalse(TEXT("キャンセルで停止する"), Presentation->CaptureRumble.IsActive());
	TestFalse(TEXT("Controllerにも振動を残さない"), IsPlayingOn(PC, Handle));
	return true;
}

#endif
