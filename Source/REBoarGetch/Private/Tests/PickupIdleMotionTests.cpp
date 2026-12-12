#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/BoarEase.h"
#include "Presentation/PickupIdleMotion.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPickupIdleMotionTest, "REBoarGetch.Spec.Pickup.IdleMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPickupIdleMotionTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 1.e-6f;
	TestEqual(TEXT("逆回転と倍率"), FPickupIdleMotion::AdvanceSpin(10.f, 1.f, -30.f, 2.f), 310.f, Tolerance);
	TestEqual(TEXT("大きな経過時間でも一周未満"), FPickupIdleMotion::AdvanceSpin(5.f, 10001.f, 90.f), 95.f, Tolerance);
	TestEqual(TEXT("一周期後は同位相"), FPickupIdleMotion::AdvancePhase(0.25f, 2.f, 2.f), 0.25f, Tolerance);
	TestEqual(TEXT("四分の一周期で最大振幅"), FPickupIdleMotion::BobOffset(0.25f, 6.f), 6.f, Tolerance);
	const float Phase = FPickupIdleMotion::AdvancePhase(0.f, 1.f, 0.f);
	TestTrue(TEXT("周期0でも位相は有限で範囲内"), Phase >= 0.f && Phase < 1.f);

	// 旧式は呼び出し元でClamp済み。範囲外を含め、展開式の丸め誤差だけを許す。
	constexpr int32 Steps = 1000;
	for (int32 Index = -1; Index <= Steps + 1; ++Index)
	{
		const float Alpha = static_cast<float>(Index) / Steps;
		const float T = FMath::Clamp(Alpha, 0.f, 1.f);
		TestEqual(TEXT("加速の互換性"), FBoarEase::Evaluate(EBoarEase::InQuad, Alpha), T * T, Tolerance);
		TestEqual(TEXT("減速の互換性"), FBoarEase::Evaluate(EBoarEase::OutQuad, Alpha), 1.f - (1.f - T) * (1.f - T), Tolerance);
	}
	return true;
}
#endif
