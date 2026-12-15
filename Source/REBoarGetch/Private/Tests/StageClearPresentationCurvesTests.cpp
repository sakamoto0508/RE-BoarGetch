#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/StageFlow/StageClearPresentationCurves.h"

// FStageClearPresentationCurvesはWorldもActorも使わないため、壁の判定結果・経過時間・調整値を渡して値だけを確かめる。

namespace StageClearPresentationCurvesTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// 初回Clear報酬コインの降下：開始位置は勝利カメラから見た向き、軌道は始点・到達点で揺れず、終盤ほど速く吸い寄せる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageClearCurvesRewardCoinTest, "REBoarGetch.Spec.StageClearPresentationCurves.RewardCoin",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageClearCurvesRewardCoinTest::RunTest(const FString& Parameters)
{
	using namespace StageClearPresentationCurvesTests;

	const FVector Target(0.0, 0.0, 100.0);
	FVector Sway;
	// カメラは+X側（-Xを見ている）。画面の右は-Y。
	const FVector Start = FStageClearPresentationCurves::GetRewardCoinStart(Target, FVector(3.0, 0.0, 2.0), FVector(60.0, 45.0, 165.0), Sway);
	TestTrue(TEXT("画面の右はカメラの視線と上方向から決まる"), Sway.Equals(FVector(0.0, -1.0, 0.0), Tolerance));
	TestTrue(TEXT("開始位置はカメラ側・画面の右・上"), Start.Equals(FVector(60.0, -45.0, 265.0), Tolerance));
	FVector FallbackSway;
	FStageClearPresentationCurves::GetRewardCoinStart(Target, FVector::UpVector, FVector::ZeroVector, FallbackSway);
	TestTrue(TEXT("水平の向きが無ければX軸をカメラ側として使う"), FallbackSway.Equals(FVector(0.0, -1.0, 0.0), Tolerance));

	TestEqual(TEXT("開始時は進まない"), FStageClearPresentationCurves::EvaluateRewardCoinDrop(0.f, nullptr, 2.f), 0.f, Tolerance);
	TestEqual(TEXT("終了時に到達"), FStageClearPresentationCurves::EvaluateRewardCoinDrop(1.f, nullptr, 2.f), 1.f, Tolerance);
	TestEqual(TEXT("範囲外はClamp"), FStageClearPresentationCurves::EvaluateRewardCoinDrop(1.5f, nullptr, 2.f), 1.f, Tolerance);
	TestEqual(TEXT("Ease In：前半はゆっくり"), FStageClearPresentationCurves::EvaluateRewardCoinDrop(.5f, nullptr, 2.f), .25f, Tolerance);
	TestTrue(TEXT("終盤ほど速く吸い寄せる"),
		FStageClearPresentationCurves::EvaluateRewardCoinDrop(1.f, nullptr, 2.f) - FStageClearPresentationCurves::EvaluateRewardCoinDrop(.9f, nullptr, 2.f)
		> FStageClearPresentationCurves::EvaluateRewardCoinDrop(.1f, nullptr, 2.f));

	TestTrue(TEXT("開始時は出現位置（揺れなし）"),
		FStageClearPresentationCurves::GetRewardCoinLocation(Start, Target, Sway, 0.f, 0.f, 25.f).Equals(Start, Tolerance));
	TestTrue(TEXT("終了時はPlayerの位置（揺れなし）"),
		FStageClearPresentationCurves::GetRewardCoinLocation(Start, Target, Sway, 1.f, 1.f, 25.f).Equals(Target, Tolerance));
	const FVector Moved(10.0, 20.0, 120.0);
	TestTrue(TEXT("Playerが動いても到達点に付いて行く"),
		FStageClearPresentationCurves::GetRewardCoinLocation(Start, Moved, Sway, 1.f, 1.f, 25.f).Equals(Moved, Tolerance));
	const FVector Middle = FStageClearPresentationCurves::GetRewardCoinLocation(Start, Target, Sway, .5f, .5f, 25.f);
	TestTrue(TEXT("中間で画面の横へ最大にふくらむ"), Middle.Equals(FMath::Lerp(Start, Target, .5) + Sway * 25.0, Tolerance));

	TestEqual(TEXT("出現直後は大きさ0"), FStageClearPresentationCurves::GetRewardCoinAppearScale(0.f, .15f), 0.f, Tolerance);
	TestEqual(TEXT("出現時間で等倍"), FStageClearPresentationCurves::GetRewardCoinAppearScale(.15f, .15f), 1.f, Tolerance);
	TestTrue(TEXT("Ease Out：前半で素早く広がる"), FStageClearPresentationCurves::GetRewardCoinAppearScale(.075f, .15f) > .5f);
	TestEqual(TEXT("出現時間0なら最初から等倍"), FStageClearPresentationCurves::GetRewardCoinAppearScale(0.f, 0.f), 1.f, Tolerance);
	return true;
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
	TestEqual(TEXT("次に真正面"), Yaws[4], 0.f);
	TestEqual(TEXT("正面側が塞がれたときの片側の真横寄り"), Yaws[5], 120.f);
	TestEqual(TEXT("反対側の真横寄り"), Yaws[6], -120.f);

	const float Open = FStageClearPresentationCurves::ScoreCameraCandidate(1.f, false);
	const float BlendBlocked = FStageClearPresentationCurves::ScoreCameraCandidate(1.f, true);
	const float WallButBlendOpen = FStageClearPresentationCurves::ScoreCameraCandidate(.6f, false);
	TestTrue(TEXT("切り替えの経路が通る向きを優先する"), Open > BlendBlocked);
	TestTrue(TEXT("経路が通れば多少壁に近くても優先する"), WallButBlendOpen > BlendBlocked);
	TestTrue(TEXT("開始位置の手前で塞がれる向き（檻越し）は、経路が塞がれた向きより後回し"),
	         FStageClearPresentationCurves::ScoreCameraCandidate(.3f, false, .6f) < FStageClearPresentationCurves::ScoreCameraCandidate(.7f, true, .6f));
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

// 通常カメラ（プレイヤーの背後）から勝利カメラ（正面）への回り込み。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageClearCurvesApproachTest, "REBoarGetch.Spec.StageClearPresentationCurves.Approach",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageClearCurvesApproachTest::RunTest(const FString& Parameters)
{
	using namespace StageClearPresentationCurvesTests;

	// 注視点(100,0,120)の背後（-X側）水平350cm・高さ10cmから、ほぼ反対側の正面寄り（+X側から20度）水平560cm・高さ25cmへ。
	FStageClearCameraApproach Approach;
	Approach.FocusPoint = FVector(100.0, 0.0, 120.0);
	Approach.StartOffset = FVector(-350.0, 0.0, 10.0);
	Approach.EndOffset = FRotator(0.f, 20.f, 0.f).Vector() * 560.0 + FVector(0.0, 0.0, 25.0);

	TestTrue(TEXT("開始は通常カメラの位置"),
	         FStageClearPresentationCurves::GetApproachLocation(Approach, 0.f).Equals(Approach.FocusPoint + Approach.StartOffset, Tolerance));
	TestTrue(TEXT("終了は勝利カメラの開始位置"),
	         FStageClearPresentationCurves::GetApproachLocation(Approach, 1.f).Equals(Approach.FocusPoint + Approach.EndOffset, .01f));
	TestTrue(TEXT("範囲外の進み具合は終点に止める"),
	         FStageClearPresentationCurves::GetApproachLocation(Approach, 1.5f).Equals(Approach.FocusPoint + Approach.EndOffset, .01f));

	// 直線補間なら中間で注視点の約130cm横を通るが、回り込みは水平距離を開始と終了の間に保つ。
	float MinDistance = TNumericLimits<float>::Max();
	for (int32 I = 0; I <= 20; ++I)
	{
		const FVector P = FStageClearPresentationCurves::GetApproachLocation(Approach, I / 20.f);
		MinDistance = FMath::Min(MinDistance, float(FVector::Dist2D(P, Approach.FocusPoint)));
	}
	TestTrue(TEXT("途中でプレイヤーへ近づかない"), MinDistance >= 350.f - Tolerance);

	// 背後(180度)から20度へは、近い側（+Yを通って160度）を回る。
	const FVector Mid = FStageClearPresentationCurves::GetApproachLocation(Approach, .5f) - Approach.FocusPoint;
	TestEqual(TEXT("中間の向きは近い側"), float(FMath::RadiansToDegrees(FMath::Atan2(Mid.Y, Mid.X))), 100.f, .01f);
	TestEqual(TEXT("中間の高さは開始と終了の間"), float(Mid.Z), 17.5f, Tolerance);

	// 真上から始まる（水平の向きが無い）場合は、終了側の向きのまま距離を変える。
	FStageClearCameraApproach Above = Approach;
	Above.StartOffset = FVector(0.0, 0.0, 300.0);
	const FVector AboveMid = FStageClearPresentationCurves::GetApproachLocation(Above, .5f) - Above.FocusPoint;
	TestEqual(TEXT("真上からは終了側の向き"), float(FMath::RadiansToDegrees(FMath::Atan2(AboveMid.Y, AboveMid.X))), 20.f, .01f);

	// Cameraチャンネルで当たらない檻は箱で判定する。箱は x=200〜400 の範囲。
	const FBox Cage(FVector(200.0, -100.0, 0.0), FVector(400.0, 100.0, 300.0));
	const TArray<FBox> Boxes = { Cage };
	TestEqual(TEXT("箱の手前の面で止まる"),
	          FStageClearPresentationCurves::GetBoxBlockFraction(Boxes, FVector(0.0, 0.0, 100.0), FVector(800.0, 0.0, 100.0)), .25f, Tolerance);
	TestEqual(TEXT("箱を外れる線分は1"),
	          FStageClearPresentationCurves::GetBoxBlockFraction(Boxes, FVector(0.0, 300.0, 100.0), FVector(800.0, 300.0, 100.0)), 1.f, Tolerance);
	TestEqual(TEXT("内側から始まる箱は無視する"),
	          FStageClearPresentationCurves::GetBoxBlockFraction(Boxes, FVector(300.0, 0.0, 100.0), FVector(800.0, 0.0, 100.0)), 1.f, Tolerance);

	TestEqual(TEXT("回り込みは0から"), FStageClearPresentationCurves::EvaluateApproach(0.f, 2.f), 0.f, Tolerance);
	TestEqual(TEXT("回り込みは中間で半分"), FStageClearPresentationCurves::EvaluateApproach(.5f, 2.f), .5f, Tolerance);
	TestEqual(TEXT("時間を過ぎても1で止まる"), FStageClearPresentationCurves::EvaluateApproach(2.f, 2.f), 1.f, Tolerance);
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
