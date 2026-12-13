#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/Common/BoarEase.h"

// FBoarEaseはWorldもActorも使わないため、進みを渡して値だけを確かめる（期待値はDOTweenの式で手計算した値）。

namespace BoarEaseTests
{
	constexpr float Tolerance = 1.0e-4f;

	TArray<EBoarEase> AllEases()
	{
		TArray<EBoarEase> Eases;
		const UEnum* Enum = StaticEnum<EBoarEase>();
		for (int32 I = 0; I < Enum->NumEnums() - 1; ++I)
			Eases.Add(static_cast<EBoarEase>(Enum->GetValueByIndex(I)));
		return Eases;
	}
}

// どのEaseも0で始まり1で終わり、範囲外の進みは丸める。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEaseEndpointsTest, "REBoarGetch.Spec.BoarEase.Endpoints",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEaseEndpointsTest::RunTest(const FString& Parameters)
{
	using namespace BoarEaseTests;

	const TArray<EBoarEase> Eases = AllEases();
	TestEqual(TEXT("DOTweenと同じ31種類"), Eases.Num(), 31);

	for (const EBoarEase Ease : Eases)
	{
		const FString Name = StaticEnum<EBoarEase>()->GetNameStringByValue(static_cast<int64>(Ease));
		TestEqual(*FString::Printf(TEXT("%s は0で0"), *Name), FBoarEase::Evaluate(Ease, 0.f), 0.f, Tolerance);
		TestEqual(*FString::Printf(TEXT("%s は1で1"), *Name), FBoarEase::Evaluate(Ease, 1.f), 1.f, Tolerance);
		TestEqual(*FString::Printf(TEXT("%s は負の進みを0に丸める"), *Name), FBoarEase::Evaluate(Ease, -.5f), 0.f, Tolerance);
		TestEqual(*FString::Printf(TEXT("%s は1を超える進みを1に丸める"), *Name), FBoarEase::Evaluate(Ease, 2.f), 1.f, Tolerance);
	}
	return true;
}

// 途中の値がDOTweenの式どおりか。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEaseShapeTest, "REBoarGetch.Spec.BoarEase.Shape",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEaseShapeTest::RunTest(const FString& Parameters)
{
	using namespace BoarEaseTests;

	TestEqual(TEXT("Linear"), FBoarEase::Evaluate(EBoarEase::Linear, .3f), .3f, Tolerance);
	TestEqual(TEXT("InQuad は出だしがゆっくり"), FBoarEase::Evaluate(EBoarEase::InQuad, .5f), .25f, Tolerance);
	TestEqual(TEXT("OutQuad は終わりがゆっくり"), FBoarEase::Evaluate(EBoarEase::OutQuad, .5f), .75f, Tolerance);
	TestEqual(TEXT("InOutCubic は中間で半分"), FBoarEase::Evaluate(EBoarEase::InOutCubic, .5f), .5f, Tolerance);
	TestEqual(TEXT("InCubic"), FBoarEase::Evaluate(EBoarEase::InCubic, .5f), .125f, Tolerance);
	TestEqual(TEXT("OutCubic"), FBoarEase::Evaluate(EBoarEase::OutCubic, .5f), .875f, Tolerance);
	TestEqual(TEXT("InSine"), FBoarEase::Evaluate(EBoarEase::InSine, .5f), 1.f - FMath::Cos(UE_PI / 4.f), Tolerance);
	TestEqual(TEXT("InExpo"), FBoarEase::Evaluate(EBoarEase::InExpo, .5f), FMath::Pow(2.f, -5.f), Tolerance);
	TestEqual(TEXT("OutBounce の最初の着地"), FBoarEase::Evaluate(EBoarEase::OutBounce, 1.f / 2.75f), 1.f, Tolerance);

	// InBack：s=1.70158、t=0.5 → 0.25 × (2.70158 × 0.5 − 1.70158) ＝ −0.0876975（いったん逆へ戻る）。
	TestEqual(TEXT("InBack は出だしで逆へ戻る"), FBoarEase::Evaluate(EBoarEase::InBack, .5f), -.0876975f, Tolerance);
	TestTrue(TEXT("OutBack は終わりで行き過ぎる"), FBoarEase::Evaluate(EBoarEase::OutBack, .7f) > 1.f);
	TestTrue(TEXT("Overshoot 0 の InBack は戻らない"), FBoarEase::Evaluate(EBoarEase::InBack, .2f, 0.f) >= 0.f);
	TestTrue(TEXT("Overshoot を大きくすると戻りが大きい"),
	         FBoarEase::Evaluate(EBoarEase::InBack, .3f, 3.f) < FBoarEase::Evaluate(EBoarEase::InBack, .3f, 1.f));
	TestTrue(TEXT("OutElastic は行き過ぎて揺れる"), FBoarEase::Evaluate(EBoarEase::OutElastic, .1f) > 1.f);

	FBoarTweenSettings Tween;
	Tween.Duration = .2f;
	Tween.Ease = EBoarEase::InQuad;
	TestEqual(TEXT("Tween は経過秒を時間で割って Ease に渡す"), Tween.Evaluate(.1f), .25f, Tolerance);
	TestEqual(TEXT("Tween は時間を過ぎたら1"), Tween.Evaluate(1.f), 1.f, Tolerance);
	Tween.Duration = 0.f;
	TestEqual(TEXT("時間0は一瞬で終わる"), Tween.Evaluate(0.f), 1.f, Tolerance);
	return true;
}
#endif
