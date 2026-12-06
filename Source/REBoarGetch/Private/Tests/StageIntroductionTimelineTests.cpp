#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/StageIntroductionCameraRig.h"
#include "Presentation/StageIntroductionTimeline.h"

// FStageIntroductionTimelineはWorldもActorも使わないため、モード設定とカットの長さだけを渡して区間の並び・時刻の判定を確かめる。
// 初回の想定（全景0.8秒・特徴的な場所0.5秒×2・転送0.9秒・TPS復帰0.7秒＝3.4秒）を基準にする。

namespace StageIntroductionTimelineTests
{
	constexpr float Tolerance = 1.0e-3f;

	/** 初回の想定の設定（Directorの既定値と同じ）。 */
	FStageIntroductionModeSettings MakeFirstVisit()
	{
		FStageIntroductionModeSettings S;
		S.bPlayOverview = true;
		S.OverviewTimeScale = 1.f;
		S.MaxLandmarkShots = 2;
		S.TransferDuration = .9f;
		S.CameraReturnDuration = .7f;
		return S;
	}
}

// 初回：全景 → 特徴的な場所2カット → 転送 → TPS復帰の順で、合計が各区間の和になる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageIntroductionTimelineFirstVisitTest, "REBoarGetch.Spec.StageIntroduction.Timeline.FirstVisit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageIntroductionTimelineFirstVisitTest::RunTest(const FString& Parameters)
{
	using namespace StageIntroductionTimelineTests;
	const float Landmarks[] = {.5f, .5f};
	const FStageIntroductionTimeline T = FStageIntroductionTimeline::Build(MakeFirstVisit(), .8f, Landmarks);

	TestEqual(TEXT("区間は5つ"), T.GetSegments().Num(), 5);
	TestEqual(TEXT("合計は3.4秒"), T.GetTotalDuration(), 3.4f, Tolerance);
	TestEqual(TEXT("全景は0秒から"), T.GetPhaseStartTime(EStageIntroductionPhase::Overview), 0.f, Tolerance);
	TestEqual(TEXT("特徴的な場所は0.8秒から"), T.GetPhaseStartTime(EStageIntroductionPhase::Landmark), .8f, Tolerance);
	TestEqual(TEXT("転送は1.8秒から"), T.GetPhaseStartTime(EStageIntroductionPhase::Transfer), 1.8f, Tolerance);
	TestEqual(TEXT("TPS復帰は2.7秒から"), T.GetPhaseStartTime(EStageIntroductionPhase::CameraReturn), 2.7f, Tolerance);

	const FStageIntroductionSample SecondCut = T.Sample(1.55f);
	TestEqual(TEXT("1.55秒は特徴的な場所"), SecondCut.Phase, EStageIntroductionPhase::Landmark);
	TestEqual(TEXT("1.55秒は2カット目"), SecondCut.ShotIndex, 1);
	TestEqual(TEXT("2カット目の半分"), SecondCut.Alpha, .5f, Tolerance);

	const FStageIntroductionSample Transfer = T.Sample(2.25f);
	TestEqual(TEXT("2.25秒は転送"), Transfer.Phase, EStageIntroductionPhase::Transfer);
	TestEqual(TEXT("転送はカメラのカットではない"), Transfer.ShotIndex, int32(INDEX_NONE));
	TestEqual(TEXT("転送の半分"), Transfer.Alpha, .5f, Tolerance);

	TestEqual(TEXT("負の時刻は先頭"), T.Sample(-1.f).Phase, EStageIntroductionPhase::Overview);
	const FStageIntroductionSample Done = T.Sample(3.4f);
	TestEqual(TEXT("終わりの時刻はFinished"), Done.Phase, EStageIntroductionPhase::Finished);
	TestEqual(TEXT("Finishedは区間数の次"), Done.SegmentIndex, 5);
	return true;
}

// Rigが無い・モードで省く・カット数の上限：カメラの区間だけが減り、転送とTPS復帰は必ず残る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageIntroductionTimelineOptionalShotsTest, "REBoarGetch.Spec.StageIntroduction.Timeline.OptionalShots",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageIntroductionTimelineOptionalShotsTest::RunTest(const FString& Parameters)
{
	using namespace StageIntroductionTimelineTests;
	const float ThreeLandmarks[] = {.4f, .4f, .4f};

	const FStageIntroductionTimeline NoRig = FStageIntroductionTimeline::Build(MakeFirstVisit(), 0.f, {});
	TestEqual(TEXT("Rigが無ければ転送とTPS復帰だけ"), NoRig.GetSegments().Num(), 2);
	TestEqual(TEXT("Rigが無ければ転送から始まる"), NoRig.Sample(0.f).Phase, EStageIntroductionPhase::Transfer);
	TestTrue(TEXT("Rigが無ければ全景は無い"), NoRig.GetPhaseStartTime(EStageIntroductionPhase::Overview) < 0.f);

	const FStageIntroductionTimeline Capped = FStageIntroductionTimeline::Build(MakeFirstVisit(), .8f, ThreeLandmarks);
	TestEqual(TEXT("特徴的な場所は最大2カット"), Capped.GetSegments().Num(), 5);

	FStageIntroductionModeSettings Retry = MakeFirstVisit();
	Retry.bPlayOverview = false;
	Retry.MaxLandmarkShots = 0;
	Retry.TransferDuration = .7f;
	Retry.CameraReturnDuration = .5f;
	const FStageIntroductionTimeline RetryTimeline = FStageIntroductionTimeline::Build(Retry, .8f, ThreeLandmarks);
	TestEqual(TEXT("Retryは転送とTPS復帰だけ"), RetryTimeline.GetSegments().Num(), 2);
	TestEqual(TEXT("Retryの合計は1.2秒"), RetryTimeline.GetTotalDuration(), 1.2f, Tolerance);

	FStageIntroductionModeSettings Replay = MakeFirstVisit();
	Replay.OverviewTimeScale = .75f;
	Replay.MaxLandmarkShots = 0;
	Replay.TransferDuration = .8f;
	Replay.CameraReturnDuration = .6f;
	const FStageIntroductionTimeline ReplayTimeline = FStageIntroductionTimeline::Build(Replay, .8f, ThreeLandmarks);
	TestEqual(TEXT("再プレイの全景は0.6秒"), ReplayTimeline.GetSegments()[0].Duration, .6f, Tolerance);
	TestEqual(TEXT("再プレイの合計は2.0秒"), ReplayTimeline.GetTotalDuration(), 2.f, Tolerance);

	FStageIntroductionModeSettings Zero = MakeFirstVisit();
	Zero.TransferDuration = 0.f;
	const FStageIntroductionTimeline Clamped = FStageIntroductionTimeline::Build(Zero, 0.f, {});
	TestTrue(TEXT("長さ0の区間も下限で丸める"), Clamped.GetSegments()[0].Duration > 0.f);
	return true;
}

// 再生モード：Retryを最優先し、クリア済みなら再プレイ、それ以外は初回。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageIntroductionResolveModeTest, "REBoarGetch.Spec.StageIntroduction.ResolveMode",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageIntroductionResolveModeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("未クリアは初回"), FStageIntroductionTimeline::ResolveMode(false, false), EStageIntroductionMode::FirstVisit);
	TestEqual(TEXT("クリア済みは再プレイ"), FStageIntroductionTimeline::ResolveMode(false, true), EStageIntroductionMode::Replay);
	TestEqual(TEXT("RetryはRetry"), FStageIntroductionTimeline::ResolveMode(true, false), EStageIntroductionMode::Retry);
	TestEqual(TEXT("クリア済みでもRetryはRetry"), FStageIntroductionTimeline::ResolveMode(true, true), EStageIntroductionMode::Retry);
	return true;
}

// 転送の中：形成は下から0→1で、実体化が始まるときに完了する。区切りが逆順の設定でも進みは単調。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageIntroductionTransferSampleTest, "REBoarGetch.Spec.StageIntroduction.TransferSample",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageIntroductionTransferSampleTest::RunTest(const FString& Parameters)
{
	using namespace StageIntroductionTimelineTests;
	FStageIntroductionTransferTiming Timing;
	Timing.FormStart = .4f;
	Timing.SolidifyStart = .7f;

	const FStageIntroductionTransferSample Ring = FStageIntroductionTimeline::SampleTransfer(Timing, .2f);
	TestEqual(TEXT("リングの間は形成しない"), Ring.FormProgress, 0.f, Tolerance);
	TestEqual(TEXT("リングの間は実体化しない"), Ring.SolidifyAlpha, 0.f, Tolerance);

	const FStageIntroductionTransferSample Form = FStageIntroductionTimeline::SampleTransfer(Timing, .55f);
	TestEqual(TEXT("形成の半分"), Form.FormProgress, .5f, Tolerance);
	TestEqual(TEXT("形成中は実体化しない"), Form.SolidifyAlpha, 0.f, Tolerance);

	const FStageIntroductionTransferSample Solid = FStageIntroductionTimeline::SampleTransfer(Timing, .85f);
	TestEqual(TEXT("実体化中は形成済み"), Solid.FormProgress, 1.f, Tolerance);
	TestEqual(TEXT("実体化の半分"), Solid.SolidifyAlpha, .5f, Tolerance);

	const FStageIntroductionTransferSample End = FStageIntroductionTimeline::SampleTransfer(Timing, 2.f);
	TestEqual(TEXT("範囲外は終わりとして扱う"), End.SolidifyAlpha, 1.f, Tolerance);

	FStageIntroductionTransferTiming Reversed;
	Reversed.FormStart = .9f;
	Reversed.SolidifyStart = .2f;
	float LastForm = 0.f;
	float LastSolid = 0.f;
	for (int32 I = 0; I <= 20; ++I)
	{
		const FStageIntroductionTransferSample S = FStageIntroductionTimeline::SampleTransfer(Reversed, I / 20.f);
		TestTrue(TEXT("逆順の設定でも形成は戻らない"), S.FormProgress + Tolerance >= LastForm);
		TestTrue(TEXT("逆順の設定でも実体化は戻らない"), S.SolidifyAlpha + Tolerance >= LastSolid);
		TestTrue(TEXT("実体化は形成の完了後"), S.SolidifyAlpha <= 0.f || S.FormProgress >= 1.f - Tolerance);
		LastForm = S.FormProgress;
		LastSolid = S.SolidifyAlpha;
	}
	return true;
}

// CameraRigのカット：Rigのローカル座標で補間し、ワールドへ直して注視点を向く。カーブ未設定はEase In/Out。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageIntroductionCameraShotTest, "REBoarGetch.Spec.StageIntroduction.CameraShot",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageIntroductionCameraShotTest::RunTest(const FString& Parameters)
{
	using namespace StageIntroductionTimelineTests;
	FStageIntroductionCameraShot Shot;
	Shot.StartLocation = FVector(-1000, 0, 500);
	Shot.EndLocation = FVector(-600, 0, 500);
	Shot.StartLookAt = FVector::ZeroVector;
	Shot.EndLookAt = FVector::ZeroVector;
	Shot.StartFOV = 70.f;
	Shot.EndFOV = 60.f;

	const FTransform Rig(FRotator(0, 90, 0), FVector(100, 200, 0));
	const FStageIntroductionCameraPose Start = AStageIntroductionCameraRig::EvaluateShotWorld(Shot, Rig, 0.f);
	TestTrue(TEXT("開始位置はRigで回してから移動"), Start.Location.Equals(FVector(100, -800, 500), 1.f));
	TestEqual(TEXT("開始のFOV"), Start.FOV, 70.f, Tolerance);
	const FVector ToLookAt = (FVector(100, 200, 0) - Start.Location).GetSafeNormal();
	TestTrue(TEXT("注視点を向く"), Start.Rotation.Vector().Equals(ToLookAt, 1.0e-3f));

	const FStageIntroductionCameraPose Mid = AStageIntroductionCameraRig::EvaluateShotWorld(Shot, Rig, .5f);
	TestEqual(TEXT("Ease In/Outの中央は半分のFOV"), Mid.FOV, 65.f, Tolerance);
	TestTrue(TEXT("Ease In/Outは始めがゆっくり"),
		FStageIntroductionTimeline::EaseShotAlpha(.25f, nullptr) < .25f);

	Shot.EndLookAt = Shot.EndLocation;
	const FStageIntroductionCameraPose Degenerate = AStageIntroductionCameraRig::EvaluateShotWorld(Shot, Rig, 1.f);
	TestTrue(TEXT("位置と注視点が重なってもRigの前方を向く"),
		Degenerate.Rotation.Vector().Equals(Rig.GetRotation().Vector(), 1.0e-3f));
	return true;
}

#endif
