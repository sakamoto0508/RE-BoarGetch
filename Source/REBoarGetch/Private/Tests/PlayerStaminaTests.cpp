#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/PlayerStamina.h"

// FPlayerStaminaはWorldもActorも使わないため、経過時間と扱い（消費・保留・回復）を渡して計算だけを確かめる。

namespace PlayerStaminaTests
{
	constexpr float Tolerance = 1.0e-3f;

	FPlayerStaminaSettings MakeSettings()
	{
		FPlayerStaminaSettings Settings;
		Settings.MaxStamina = 100.0f;
		Settings.DrainPerSecond = 25.0f;
		Settings.RegenPerSecond = 20.0f;
		Settings.RegenDelay = 0.7f;
		Settings.RestartThresholdRatio = 0.25f;
		return Settings;
	}
}

// 消費・枯渇・Dashの再使用禁止としきい値での解除。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerStaminaDrainTest, "REBoarGetch.Spec.PlayerStamina.Drain",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerStaminaDrainTest::RunTest(const FString& Parameters)
{
	using namespace PlayerStaminaTests;
	const FPlayerStaminaSettings Settings = MakeSettings();

	FPlayerStamina Stamina;
	Stamina.Reset(Settings);
	TestEqual(TEXT("満タンから始める"), Stamina.GetCurrent(), 100.0f);
	TestTrue(TEXT("満タンならDashを始められる"), Stamina.CanStartDash());

	TestFalse(TEXT("残っている間は尽きない"), Stamina.Tick(1.0f, EPlayerStaminaTickMode::Drain, Settings));
	TestEqual(TEXT("1秒で25消費"), Stamina.GetCurrent(), 75.0f, Tolerance);
	TestEqual(TEXT("消費したら回復待ちをやり直す"), Stamina.GetTimeSinceDrain(), 0.0f);

	TestTrue(TEXT("尽きたフレームでtrue"), Stamina.Tick(4.0f, EPlayerStaminaTickMode::Drain, Settings));
	TestEqual(TEXT("0未満にならない"), Stamina.GetCurrent(), 0.0f);
	TestTrue(TEXT("尽きたらDashを禁止"), Stamina.IsExhausted());
	TestFalse(TEXT("禁止中はDashを始められない"), Stamina.CanStartDash());
	TestFalse(TEXT("0のまま消費しても尽きた合図は繰り返さない"), Stamina.Tick(0.1f, EPlayerStaminaTickMode::Drain, Settings));
	TestTrue(TEXT("0のまま消費しても禁止は続く"), Stamina.IsExhausted());
	TestEqual(TEXT("0のまま消費しても0のまま"), Stamina.GetCurrent(), 0.0f);

	// 回復待ち（0.7秒）の後、しきい値（25）まで回復したら禁止を解除する。
	Stamina.Tick(0.7f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("回復待ちの間は回復しない"), Stamina.GetCurrent(), 0.0f);
	Stamina.Tick(1.0f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("待ち終えたら1秒で20回復"), Stamina.GetCurrent(), 20.0f, Tolerance);
	TestTrue(TEXT("しきい値未満は禁止のまま"), Stamina.IsExhausted());
	Stamina.Tick(0.25f, EPlayerStaminaTickMode::Regen, Settings);
	TestFalse(TEXT("しきい値まで回復したら禁止を解除"), Stamina.IsExhausted());
	TestTrue(TEXT("解除後はDashを始められる"), Stamina.CanStartDash());

	// 自発的に止めた（尽きていない）場合は、残量があればすぐ再使用できる。
	FPlayerStamina Partial;
	Partial.Reset(Settings);
	Partial.Tick(3.9f, EPlayerStaminaTickMode::Drain, Settings);
	TestFalse(TEXT("尽きていなければ禁止しない"), Partial.IsExhausted());
	TestTrue(TEXT("少しでも残っていればDashを始められる"), Partial.CanStartDash());

	// 再使用しきい値0なら、尽きたフレームのうちに禁止を解除する（尽きた合図は返す）。
	FPlayerStaminaSettings NoThreshold = Settings;
	NoThreshold.RestartThresholdRatio = 0.0f;
	FPlayerStamina Instant;
	Instant.Reset(NoThreshold);
	TestTrue(TEXT("しきい値0でも尽きた合図は返す"), Instant.Tick(5.0f, EPlayerStaminaTickMode::Drain, NoThreshold));
	TestFalse(TEXT("しきい値0なら禁止は残らない"), Instant.IsExhausted());
	TestFalse(TEXT("残量0ではDashを始められない"), Instant.CanStartDash());
	return true;
}

// 回復：遅延をまたぐフレームの按分・上限・空中で勢いを保つ間の保留・経過時間の上限。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerStaminaRegenTest, "REBoarGetch.Spec.PlayerStamina.Regen",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerStaminaRegenTest::RunTest(const FString& Parameters)
{
	using namespace PlayerStaminaTests;
	const FPlayerStaminaSettings Settings = MakeSettings();

	FPlayerStamina Stamina;
	Stamina.Reset(Settings);
	TestEqual(TEXT("開始時は回復待ちを終えている"), Stamina.GetTimeSinceDrain(), 0.7f, Tolerance);
	Stamina.Tick(2.0f, EPlayerStaminaTickMode::Drain, Settings); // 残り50

	// 0.5秒 → 0.5秒：2フレーム目の途中（0.7秒）で回復が始まり、超えた0.3秒分だけ回復する。
	Stamina.Tick(0.5f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("遅延内は回復しない"), Stamina.GetCurrent(), 50.0f, Tolerance);
	Stamina.Tick(0.5f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("遅延を超えた0.3秒分だけ回復"), Stamina.GetCurrent(), 56.0f, Tolerance);

	// 空中でDashの勢いを保っている間は、回復も回復待ちも進めない。
	Stamina.Tick(0.5f, EPlayerStaminaTickMode::Hold, Settings);
	TestEqual(TEXT("保留中は回復しない"), Stamina.GetCurrent(), 56.0f, Tolerance);
	TestEqual(TEXT("保留中は回復待ちをやり直す"), Stamina.GetTimeSinceDrain(), 0.0f);
	Stamina.Tick(0.5f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("保留の後は回復待ちからやり直す"), Stamina.GetCurrent(), 56.0f, Tolerance);

	// 最大値を超えず、経過時間は遅延+1秒で止まる。
	Stamina.Tick(10.0f, EPlayerStaminaTickMode::Regen, Settings);
	TestEqual(TEXT("最大値を超えない"), Stamina.GetCurrent(), 100.0f);
	TestEqual(TEXT("経過時間は遅延+1秒で止まる"), Stamina.GetTimeSinceDrain(), 1.7f, Tolerance);

	// 経過時間0以下のフレームは何もしない。
	Stamina.Tick(1.0f, EPlayerStaminaTickMode::Drain, Settings);
	TestFalse(TEXT("経過時間0は尽きない"), Stamina.Tick(0.0f, EPlayerStaminaTickMode::Drain, Settings));
	TestEqual(TEXT("経過時間0では消費しない"), Stamina.GetCurrent(), 75.0f, Tolerance);
	return true;
}
#endif
