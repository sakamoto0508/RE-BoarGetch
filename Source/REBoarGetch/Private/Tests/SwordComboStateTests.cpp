#include "Gadget/SwordComboState.h"
#include "Misc/AutomationTest.h"
#include "Player/PlayerActionRules.h"
#include "Player/PlayerSwordAttackComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SwordComboStateTests
{
	/** 判定しやすい切りのよい時間を持つ調整値です。実際の値（DA_Sword_Attacks）を変えても結果は変わりません。 */
	FSwordAttackSettings MakeSettings()
	{
		FSwordAttackSettings Settings;
		Settings.ChainTime = 0.3f;
		Settings.CancelTime = 0.35f;
		Settings.EndTime = 0.5f;
		return Settings;
	}

	constexpr float Delta = 0.05f;
	constexpr float Buffer = 0.15f;
}

// 最初の攻撃の選択：空中・使用権・着地後の受付・ダッシュ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordComboFirstAttackTest, "REBoarGetch.Spec.Sword.Combo.FirstAttack",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwordComboFirstAttackTest::RunTest(const FString& Parameters)
{
	FSwordComboState Combo;
	TestTrue(TEXT("地上は1段目"), Combo.ChooseFirstAttack(false, false, true) == ESwordAttack::Attack1);
	TestTrue(TEXT("速いダッシュ中はダッシュ攻撃"), Combo.ChooseFirstAttack(false, true, true) == ESwordAttack::Dash);
	TestTrue(TEXT("空中はダッシュの勢いがあっても空中攻撃"), Combo.ChooseFirstAttack(true, true, true) == ESwordAttack::Air);
	TestTrue(TEXT("使用済みの空中では出せない"), Combo.ChooseFirstAttack(true, false, false) == ESwordAttack::None);

	Combo.NotifyAirAttackLanded(0.1f);
	TestTrue(TEXT("着地後の受付中はダッシュ中でも2段目"), Combo.ChooseFirstAttack(false, true, true) == ESwordAttack::Attack2);
	Combo.TickLandingWindow(0.05f);
	TestTrue(TEXT("受付時間内は続く"), Combo.ChooseFirstAttack(false, false, true) == ESwordAttack::Attack2);
	Combo.TickLandingWindow(0.05f);
	TestTrue(TEXT("受付が切れたら1段目"), Combo.ChooseFirstAttack(false, false, true) == ESwordAttack::Attack1);

	Combo.NotifyAirAttackLanded(1.0f);
	Combo.Begin(ESwordAttack::Attack2);
	Combo.End();
	TestTrue(TEXT("受付は一度使ったら残らない"), Combo.ChooseFirstAttack(false, false, true) == ESwordAttack::Attack1);
	return true;
}

// 先行入力とつなぎ：期限・受付位置・1回の入力で1段だけ進むこと。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordComboChainTest, "REBoarGetch.Spec.Sword.Combo.Chain",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwordComboChainTest::RunTest(const FString& Parameters)
{
	using namespace SwordComboStateTests;
	const FSwordAttackSettings Settings = MakeSettings();

	FSwordComboState Combo;
	Combo.Begin(ESwordAttack::Attack1);
	TestTrue(TEXT("入力なしではつながらない"), Combo.Advance(Delta, 0.4f, Settings, false) == ESwordComboResult::Continue);
	TestTrue(TEXT("終わりの位置で終える"), Combo.Advance(Delta, 0.5f, Settings, false) == ESwordComboResult::End);

	Combo.Begin(ESwordAttack::Attack1);
	Combo.PressAttack(Buffer);
	TestTrue(TEXT("つなぎの位置までは待つ"), Combo.Advance(Delta, 0.25f, Settings, false) == ESwordComboResult::Continue);
	TestTrue(TEXT("期限内ならつながる"), Combo.Advance(Delta, 0.3f, Settings, false) == ESwordComboResult::Next);
	TestTrue(TEXT("1段目の次は2段目"), Combo.GetNextAttack() == ESwordAttack::Attack2);

	Combo.Begin(ESwordAttack::Attack2);
	TestTrue(TEXT("1回の入力で2段は進まない"), Combo.Advance(Delta, 0.3f, Settings, false) == ESwordComboResult::Continue);
	TestTrue(TEXT("2段目の次は3段目"), Combo.GetNextAttack() == ESwordAttack::Attack3);

	Combo.Begin(ESwordAttack::Attack1);
	Combo.PressAttack(Buffer);
	Combo.Advance(1.0f, 0.1f, Settings, false);
	TestTrue(TEXT("期限を過ぎた入力ではつながらない"), Combo.Advance(Delta, 0.3f, Settings, false) == ESwordComboResult::Continue);

	Combo.Begin(ESwordAttack::Attack1);
	Combo.PressAttack(Buffer);
	TestTrue(TEXT("足場から落ちている間はつながらない"), Combo.Advance(Delta, 0.3f, Settings, true) == ESwordComboResult::Continue);

	Combo.Begin(ESwordAttack::Attack3);
	TestTrue(TEXT("3段目の次は1段目へ戻る"), Combo.GetNextAttack() == ESwordAttack::Attack1);
	Combo.Begin(ESwordAttack::Dash);
	TestTrue(TEXT("ダッシュ攻撃の次は2段目"), Combo.GetNextAttack() == ESwordAttack::Attack2);
	return true;
}

// 空中攻撃の着地と、攻撃のキャンセル。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordComboAirAndCancelTest, "REBoarGetch.Spec.Sword.Combo.AirAndCancel",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwordComboAirAndCancelTest::RunTest(const FString& Parameters)
{
	using namespace SwordComboStateTests;
	const FSwordAttackSettings Settings = MakeSettings();

	FSwordComboState Combo;
	TestFalse(TEXT("攻撃していなければキャンセルも無い"), Combo.CanCancel(1.0f, Settings));

	Combo.Begin(ESwordAttack::Air);
	TestTrue(TEXT("空中では振り切っても終わりの位置まで続く"), Combo.Advance(Delta, 0.4f, Settings, true) == ESwordComboResult::Continue);
	TestTrue(TEXT("着地しても振り切るまでは続く"), Combo.Advance(Delta, 0.2f, Settings, false) == ESwordComboResult::Continue);
	TestTrue(TEXT("着地して振り切ったら終える"), Combo.Advance(Delta, 0.3f, Settings, false) == ESwordComboResult::End);
	Combo.PressAttack(Buffer);
	TestTrue(TEXT("着地して入力があれば2段目へ"), Combo.Advance(Delta, 0.3f, Settings, false) == ESwordComboResult::Next
		&& Combo.GetNextAttack() == ESwordAttack::Attack2);

	Combo.NotifyAirAttackLanded(1.0f);
	Combo.End();
	TestFalse(TEXT("終えたら攻撃中ではない"), Combo.IsAttacking());
	TestTrue(TEXT("攻撃を終えても着地後の受付は残る"), Combo.ChooseFirstAttack(false, false, true) == ESwordAttack::Attack2);

	Combo.Begin(ESwordAttack::Attack1);
	TestFalse(TEXT("前半はキャンセルできない"), Combo.CanCancel(0.3f, Settings));
	TestTrue(TEXT("後半はキャンセルできる"), Combo.CanCancel(0.35f, Settings));

	FPlayerActionStatus Status;
	Status.bGadgetInUse = true;
	TestFalse(TEXT("打ち切れない使用中はSlotを切り替えない"), FPlayerActionRules::CanSwitchGadgetSlot(Status));
	Status.bGadgetUseCancelable = true;
	TestTrue(TEXT("打ち切れる区間はSlotを切り替えられる"), FPlayerActionRules::CanCancelGadgetUse(Status) && FPlayerActionRules::CanSwitchGadgetSlot(Status));
	TestFalse(TEXT("打ち切れる区間でも、そのまま移動はできない"), FPlayerActionRules::CanUseMovement(Status));
	Status.bStunned = true;
	TestFalse(TEXT("Stun中は打ち切れない"), FPlayerActionRules::CanCancelGadgetUse(Status));
	return true;
}

// 攻撃中の前進と、ダッシュ攻撃の減速。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordAttackMotionTest, "REBoarGetch.Spec.Sword.Motion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwordAttackMotionTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 1.0e-3f;
	FSwordAttackSettings Settings;
	Settings.MoveDistance = 60.0f;
	Settings.MoveStartTime = 0.1f;
	Settings.MoveEndTime = 0.3f;

	TestEqual(TEXT("進み始めるまでは動かない"), UPlayerSwordAttackComponent::CalcMoveDistance(Settings, 0.1f), 0.0f, Tolerance);
	TestEqual(TEXT("終わりで設定した距離に届く"), UPlayerSwordAttackComponent::CalcMoveDistance(Settings, 0.3f), 60.0f, Tolerance);
	TestEqual(TEXT("その後は進まない"), UPlayerSwordAttackComponent::CalcMoveDistance(Settings, 1.0f), 60.0f, Tolerance);
	TestTrue(TEXT("前半のほうが多く進む"), UPlayerSwordAttackComponent::CalcMoveDistance(Settings, 0.2f) > 30.0f);
	Settings.MoveEndTime = Settings.MoveStartTime;
	TestEqual(TEXT("時間が0でも距離は変わらない"), UPlayerSwordAttackComponent::CalcMoveDistance(Settings, 0.1f), 60.0f, Tolerance);

	TestEqual(TEXT("ダッシュの速さを保つ"), UPlayerSwordAttackComponent::CalcDashSpeed(900.0f, 0.1f, 0.1f, 0.5f), 900.0f, Tolerance);
	TestEqual(TEXT("終わりへ向けて減速する"), UPlayerSwordAttackComponent::CalcDashSpeed(900.0f, 0.3f, 0.1f, 0.5f), 450.0f, Tolerance);
	TestEqual(TEXT("終わりで止まる"), UPlayerSwordAttackComponent::CalcDashSpeed(900.0f, 0.5f, 0.1f, 0.5f), 0.0f, Tolerance);
	return true;
}

#endif
