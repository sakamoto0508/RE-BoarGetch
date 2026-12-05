#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/BoarDiscoveryIconCurve.h"

// FBoarDiscoveryIconCurveはWorldもActorも使わないため、経過時間と調整値だけでポップアップの形を確かめる。

namespace BoarDiscoveryIconCurveTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// 既定値（0.10／0.24／0.62／0.80秒、0.5→1.3→1.0→縮小）の各段階。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDiscoveryIconCurvePhasesTest, "REBoarGetch.Spec.BoarDiscoveryIcon.Phases",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDiscoveryIconCurvePhasesTest::RunTest(const FString& Parameters)
{
	using namespace BoarDiscoveryIconCurveTests;
	const FBoarDiscoveryIconTimeline Timeline;

	TestFalse(TEXT("表示開始前は非表示"), FBoarDiscoveryIconCurve::Evaluate(-0.01f, Timeline).bVisible);

	const FBoarDiscoveryIconPose Start = FBoarDiscoveryIconCurve::Evaluate(0.f, Timeline);
	TestTrue(TEXT("開始時は表示"), Start.bVisible);
	TestEqual(TEXT("開始時は0.5倍"), Start.Scale, 0.5f, Tolerance);
	TestEqual(TEXT("開始時は持ち上がりなし"), Start.Rise, 0.f, Tolerance);
	TestEqual(TEXT("開始時から不透明"), Start.Opacity, 1.f, Tolerance);

	const FBoarDiscoveryIconPose Peak = FBoarDiscoveryIconCurve::Evaluate(0.10f, Timeline);
	TestEqual(TEXT("0.10秒で頂点の1.3倍"), Peak.Scale, 1.3f, Tolerance);
	TestEqual(TEXT("0.10秒で持ち上がり切る"), Peak.Rise, Timeline.PopRise, Tolerance);

	// 弾み：途中で一度1.0を下回り、0.24秒で等倍に落ち着く。
	float MinSettleScale = 2.f;
	for (float Time = 0.10f; Time < 0.24f; Time += 0.005f)
	{
		MinSettleScale = FMath::Min(MinSettleScale, FBoarDiscoveryIconCurve::Evaluate(Time, Timeline).Scale);
	}
	TestTrue(TEXT("弾みで一度だけ縮みすぎる"), MinSettleScale < 1.f && MinSettleScale > 0.9f);
	TestEqual(TEXT("0.24秒で等倍"), FBoarDiscoveryIconCurve::Evaluate(0.24f, Timeline).Scale, 1.f, Tolerance);

	const FBoarDiscoveryIconPose Hold = FBoarDiscoveryIconCurve::Evaluate(0.5f, Timeline);
	TestEqual(TEXT("維持中は等倍"), Hold.Scale, 1.f, Tolerance);
	TestEqual(TEXT("維持中は不透明"), Hold.Opacity, 1.f, Tolerance);

	const FBoarDiscoveryIconPose Fading = FBoarDiscoveryIconCurve::Evaluate(0.71f, Timeline);
	TestTrue(TEXT("Fade中は縮む"), Fading.Scale < 1.f && Fading.Scale > Timeline.EndScale);
	TestEqual(TEXT("Fadeの中間で半透明"), Fading.Opacity, 0.5f, Tolerance);

	TestFalse(TEXT("0.80秒で非表示"), FBoarDiscoveryIconCurve::Evaluate(0.80f, Timeline).bVisible);
	return true;
}

// Editorで時刻を前後させても段階が逆走せず、0秒の段階でも値が壊れない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDiscoveryIconCurveUnorderedTest, "REBoarGetch.Spec.BoarDiscoveryIcon.UnorderedTimeline",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDiscoveryIconCurveUnorderedTest::RunTest(const FString& Parameters)
{
	using namespace BoarDiscoveryIconCurveTests;
	FBoarDiscoveryIconTimeline Timeline;
	Timeline.PopEndTime = 0.f;
	Timeline.SettleEndTime = 0.9f;
	Timeline.FadeStartTime = 0.3f;
	Timeline.Duration = 0.6f;

	for (float Time = 0.f; Time < 0.6f; Time += 0.01f)
	{
		const FBoarDiscoveryIconPose Pose = FBoarDiscoveryIconCurve::Evaluate(Time, Timeline);
		if (!FMath::IsFinite(Pose.Scale) || !FMath::IsFinite(Pose.Opacity) || Pose.Opacity < 0.f || Pose.Opacity > 1.f)
		{
			AddError(FString::Printf(TEXT("%.2f秒で値が不正: Scale=%f Opacity=%f"), Time, Pose.Scale, Pose.Opacity));
			return false;
		}
	}
	TestFalse(TEXT("Durationで非表示"), FBoarDiscoveryIconCurve::Evaluate(0.6f, Timeline).bVisible);
	return true;
}

// 板の範囲：下端中央を基準に置き、最大の大きさでも板からはみ出さない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDiscoveryIconCurveRectTest, "REBoarGetch.Spec.BoarDiscoveryIcon.IconRect",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDiscoveryIconCurveRectTest::RunTest(const FString& Parameters)
{
	using namespace BoarDiscoveryIconCurveTests;
	const FBoarDiscoveryIconTimeline Timeline;
	constexpr float Height = 40.f;
	constexpr float Aspect = 0.5f;
	const float Half = FBoarDiscoveryIconCurve::GetBoardHalfSize(Height, Aspect, Timeline);
	TestEqual(TEXT("板は1.3倍の高さ＋持ち上がりを収める"), Half, 0.5f * (Height * 1.3f + Timeline.PopRise), Tolerance);

	FBoarDiscoveryIconPose Unit;
	Unit.bVisible = true;
	Unit.Scale = 1.f;
	const FBoarDiscoveryIconRect Rest = FBoarDiscoveryIconCurve::GetIconRect(Unit, Height, Aspect, Half);
	TestEqual(TEXT("等倍・持ち上がりなしは板の下端に接する"), Rest.V1, 1.f, Tolerance);
	TestEqual(TEXT("等倍の高さ"), (Rest.V1 - Rest.V0) * 2.f * Half, Height, Tolerance);
	TestEqual(TEXT("左右中央"), Rest.U0 + Rest.U1, 1.f, Tolerance);
	TestEqual(TEXT("等倍の幅"), (Rest.U1 - Rest.U0) * 2.f * Half, Height * Aspect, Tolerance);

	const FBoarDiscoveryIconRect Top = FBoarDiscoveryIconCurve::GetIconRect(
		FBoarDiscoveryIconCurve::Evaluate(Timeline.PopEndTime, Timeline), Height, Aspect, Half);
	TestTrue(TEXT("頂点でも板の上端からはみ出さない"), Top.V0 >= -Tolerance);
	TestTrue(TEXT("頂点では持ち上がる"), Top.V1 < 1.f);
	return true;
}
#endif
