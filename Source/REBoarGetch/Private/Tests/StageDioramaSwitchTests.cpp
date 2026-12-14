#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/StageSelect/StageDioramaSwitch.h"

// FStageDioramaSwitchはWidgetを持たないため、経過時間を渡して見え方と出来事だけを確かめる。

namespace StageDioramaSwitchTests
{
	constexpr float FadeOut = .1f;
	constexpr float FadeIn = .2f;
	constexpr float Tolerance = 1.e-4f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaSwitchSequenceTest, "REBoarGetch.Spec.StageDioramaSwitch.Sequence",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaSwitchSequenceTest::RunTest(const FString& Parameters)
{
	using namespace StageDioramaSwitchTests;
	FStageDioramaSwitch Switch;
	TestFalse(TEXT("始めは切り替え中でない"), Switch.IsActive());
	TestEqual(TEXT("始めは通常表示"), Switch.GetVisibility(), 1.f);
	TestTrue(TEXT("切り替え前は進めても何も起きない"), Switch.Advance(1.f, FadeOut, FadeIn) == EStageDioramaSwitchEvent::None);

	Switch.BeginFadeOut();
	TestTrue(TEXT("フェードアウトの途中は何も起きない"), Switch.Advance(FadeOut * .5f, FadeOut, FadeIn) == EStageDioramaSwitchEvent::None);
	TestEqual(TEXT("フェードアウトの途中は半分"), Switch.GetVisibility(), .5f, Tolerance);
	TestTrue(TEXT("見えなくなったら入れ替え"), Switch.Advance(FadeOut, FadeOut, FadeIn) == EStageDioramaSwitchEvent::Swap);
	TestEqual(TEXT("入れ替えの瞬間は非表示"), Switch.GetVisibility(), 0.f);
	TestTrue(TEXT("入れ替えの後も切り替え中（回転を止めたまま）"), Switch.IsActive());

	TestTrue(TEXT("フェードインの途中は何も起きない"), Switch.Advance(FadeIn * .25f, FadeOut, FadeIn) == EStageDioramaSwitchEvent::None);
	TestEqual(TEXT("フェードインは0から上がる"), Switch.GetVisibility(), .25f, Tolerance);
	TestTrue(TEXT("表示しきったら完了"), Switch.Advance(FadeIn, FadeOut, FadeIn) == EStageDioramaSwitchEvent::Finished);
	TestEqual(TEXT("完了後は通常表示"), Switch.GetVisibility(), 1.f);
	TestFalse(TEXT("完了後は切り替え中でない"), Switch.IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaSwitchRapidInputTest, "REBoarGetch.Spec.StageDioramaSwitch.RapidInput",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaSwitchRapidInputTest::RunTest(const FString& Parameters)
{
	using namespace StageDioramaSwitchTests;
	FStageDioramaSwitch Switch;

	// フェードアウト中の再入力は進行を巻き戻さず、入れ替えは1回だけ。
	Switch.BeginFadeOut();
	Switch.Advance(FadeOut * .6f, FadeOut, FadeIn);
	const float Before = Switch.GetVisibility();
	Switch.BeginFadeOut();
	TestEqual(TEXT("フェードアウト中の再入力で見え方は跳ばない"), Switch.GetVisibility(), Before, Tolerance);
	int32 Swaps = 0;
	for (int32 Frame = 0; Frame < 10; ++Frame)
		Swaps += Switch.Advance(FadeOut * .1f, FadeOut, FadeIn) == EStageDioramaSwitchEvent::Swap;
	TestEqual(TEXT("入れ替えは1回だけ"), Swaps, 1);

	// フェードイン中の再入力は、その時点の見え方からフェードアウトへ折り返す。
	const float Midway = Switch.GetVisibility();
	TestTrue(TEXT("フェードインの途中"), Midway > 0.f && Midway < 1.f);
	Switch.BeginFadeOut();
	Switch.Advance(0.f, FadeOut, FadeIn);
	TestEqual(TEXT("折り返しても見え方は跳ばない"), Switch.GetVisibility(), Midway, Tolerance);
	Switch.Advance(FadeOut * .01f, FadeOut, FadeIn);
	TestTrue(TEXT("折り返し後は暗くなる"), Switch.GetVisibility() < Midway);

	// 閉じたときの中断で、次に開いたときの見え方を通常へ戻す。
	Switch.Reset();
	TestFalse(TEXT("中断後は切り替え中でない"), Switch.IsActive());
	TestEqual(TEXT("中断後は通常表示"), Switch.GetVisibility(), 1.f);

	// 時間0の設定は即時に入れ替え・完了する（別フレームで返す）。
	Switch.BeginFadeOut();
	TestTrue(TEXT("時間0のフェードアウトは即入れ替え"), Switch.Advance(0.f, 0.f, 0.f) == EStageDioramaSwitchEvent::Swap);
	TestTrue(TEXT("時間0のフェードインは次で完了"), Switch.Advance(0.f, 0.f, 0.f) == EStageDioramaSwitchEvent::Finished);
	return true;
}
#endif
