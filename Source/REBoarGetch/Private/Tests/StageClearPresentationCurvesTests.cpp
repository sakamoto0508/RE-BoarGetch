#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/StageClearPresentationCurves.h"

// FStageClearPresentationCurvesはWorldもActorも使わないため、壁の判定結果・経過時間・調整値を渡して値だけを確かめる。

namespace StageClearPresentationCurvesTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// 勝利カメラの向きの選び方と配置。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageClearCurvesCameraTest, "REBoarGetch.Spec.StageClearPresentationCurves.Camera",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageClearCurvesCameraTest::RunTest(const FString& Parameters)
{
	using namespace StageClearPresentationCurvesTests;

	const TStaticArray<float, FStageClearPresentationCurves::CameraCandidateCount> Yaws =
		FStageClearPresentationCurves::GetCameraYawCandidates(30.f);
	TestEqual(TEXT("最初は斜め前の片側"), Yaws[0], 30.f);
	TestEqual(TEXT("次に反対側"), Yaws[1], -30.f);
	TestEqual(TEXT("片側のさらに外側"), Yaws[2], 75.f);
	TestEqual(TEXT("反対側のさらに外側"), Yaws[3], -75.f);
	TestEqual(TEXT("最後は真正面"), Yaws[4], 0.f);

	const float Open = FStageClearPresentationCurves::ScoreCameraCandidate(1.f, false);
	const float BlendBlocked = FStageClearPresentationCurves::ScoreCameraCandidate(1.f, true);
	const float WallButBlendOpen = FStageClearPresentationCurves::ScoreCameraCandidate(.6f, false);
	TestTrue(TEXT("切り替えの経路が通る向きを優先する"), Open > BlendBlocked);
	TestTrue(TEXT("経路が通れば多少壁に近くても優先する"), WallButBlendOpen > BlendBlocked);
	TestFalse(TEXT("僅差なら先に試した向きを残す"), FStageClearPresentationCurves::IsBetterCameraScore(1.02f, 1.f));
	TestTrue(TEXT("はっきり良ければ替える"), FStageClearPresentationCurves::IsBetterCameraScore(1.1f, 1.f));
	TestTrue(TEXT("最初の候補は必ず選ばれる"), FStageClearPresentationCurves::IsBetterCameraScore(0.f, -1.f));

	// 開始位置: 水平300・高さ0、最終位置: 水平700・高さ300（距離はそれぞれ300・約761.6）。
	TestEqual(TEXT("最終位置まで通っても、壁際の余裕の分だけ手前で止める"),
	          FStageClearPresentationCurves::GetRetreatScale(300.f, 0.f, 400.f, 300.f, 1.f),
	          (761.577f - 20.f - 300.f) / (761.577f - 300.f), Tolerance);
	TestEqual(TEXT("近くで塞がれば後退しない（近距離側は維持）"),
	          FStageClearPresentationCurves::GetRetreatScale(300.f, 0.f, 400.f, 300.f, .2f), 0.f, Tolerance);
	const float Half = FStageClearPresentationCurves::GetRetreatScale(300.f, 0.f, 400.f, 300.f, .8f);
	TestTrue(TEXT("途中で塞がれば壁の手前まで"), Half > 0.f && Half < 1.f);
	TestEqual(TEXT("壁から少し手前で止める"), Half, (761.577f * .8f - 20.f - 300.f) / (761.577f - 300.f), Tolerance);
	TestEqual(TEXT("後退量が無ければ割合は1"),
	          FStageClearPresentationCurves::GetRetreatScale(300.f, 100.f, 0.f, 0.f, .1f), 1.f, Tolerance);

	FStageClearCameraLayout Layout;
	Layout.FocusPoint = FVector(0.0, 0.0, 100.0);
	Layout.Direction = FVector(0.0, 1.0, 0.0);
	Layout.Distance = 300.f;
	Layout.Height = 50.f;
	Layout.RetreatDistance = 200.f;
	Layout.RetreatHeight = 100.f;
	TestTrue(TEXT("開始位置"), FStageClearPresentationCurves::GetCameraLocation(Layout, 0.f).Equals(FVector(0.0, 300.0, 150.0)));
	TestTrue(TEXT("後退しきった位置"),
	         FStageClearPresentationCurves::GetCameraLocation(Layout, 1.f).Equals(FVector(0.0, 500.0, 250.0)));

	TestEqual(TEXT("後退は0から"), FStageClearPresentationCurves::EvaluateRetreat(0.f, nullptr, 2.2f), 0.f, Tolerance);
	TestEqual(TEXT("後退は中間で半分（Ease In-Out）"), FStageClearPresentationCurves::EvaluateRetreat(.5f, nullptr, 2.2f), .5f, Tolerance);
	TestEqual(TEXT("時間を過ぎても1で止まる"), FStageClearPresentationCurves::EvaluateRetreat(1.5f, nullptr, 2.2f), 1.f, Tolerance);
	return true;
}

// 発光・分解・粒子・アニメーション。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageClearCurvesVisualTest, "REBoarGetch.Spec.StageClearPresentationCurves.Visual",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageClearCurvesVisualTest::RunTest(const FString& Parameters)
{
	using namespace StageClearPresentationCurvesTests;

	TestEqual(TEXT("発光は控えめに始まる"), FStageClearPresentationCurves::GetGlowAmount(0.f, .4f), .1f, Tolerance);
	TestEqual(TEXT("発光は上げきると1"), FStageClearPresentationCurves::GetGlowAmount(.4f, .4f), 1.f, Tolerance);

	const FStageClearDissolveSample Begin = FStageClearPresentationCurves::SampleDissolve(0.f, 1.f);
	TestEqual(TEXT("分解の開始は消えていない"), Begin.Progress, 0.f, Tolerance);
	TestEqual(TEXT("分解の開始は強く光る"), Begin.GlowAmount, 1.5f, Tolerance);
	const FStageClearDissolveSample End = FStageClearPresentationCurves::SampleDissolve(1.f, 1.f);
	TestTrue(TEXT("分解の終わりは1を超えて完全に消える"), End.Progress > 1.f);
	TestEqual(TEXT("分解の終わりの発光は1"), End.GlowAmount, 1.f, Tolerance);

	TestEqual(TEXT("粒子は後退の終わりから薄くし始める"), FStageClearPresentationCurves::GetParticleFadeStart(2.f, .5f), 1.5f, Tolerance);
	TestEqual(TEXT("薄くする前は不透明"), FStageClearPresentationCurves::GetParticleAlpha(1.f, 2.f, .5f), 1.f, Tolerance);
	TestEqual(TEXT("途中で半分"), FStageClearPresentationCurves::GetParticleAlpha(1.75f, 2.f, .5f), .5f, Tolerance);
	TestEqual(TEXT("後退の終わりで消える"), FStageClearPresentationCurves::GetParticleAlpha(2.f, 2.f, .5f), 0.f, Tolerance);

	TestEqual(TEXT("Blend Outがあれば、その分＋余裕だけ手前で止める"),
	          FStageClearPresentationCurves::GetMontageHoldPosition(2.f, .25f), 1.7f, Tolerance);
	TestEqual(TEXT("Blend Outが無くても余裕の分は手前で止める"),
	          FStageClearPresentationCurves::GetMontageHoldPosition(2.f, 0.f), 1.95f, Tolerance);

	TestEqual(TEXT("代替ジャンプは遅れて始まる"), FStageClearPresentationCurves::GetFallbackJumpHeight(.1f, .2f, 30.f), 0.f, Tolerance);
	TestEqual(TEXT("滞空の中間で最も高い"), FStageClearPresentationCurves::GetFallbackJumpHeight(.2f + .275f, .2f, 30.f), 30.f, Tolerance);
	TestEqual(TEXT("着地後は0"), FStageClearPresentationCurves::GetFallbackJumpHeight(2.f, .2f, 30.f), 0.f, Tolerance);
	return true;
}
#endif
