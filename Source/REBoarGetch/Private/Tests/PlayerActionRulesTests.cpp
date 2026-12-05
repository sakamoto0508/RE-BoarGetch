#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/PlayerActionRules.h"

// FPlayerActionRulesはWorldもActorも使わないため、状態の組み合わせを渡して判定だけを確かめる。

namespace PlayerActionRulesTests
{
	bool IsState(const TOptional<EPlayerActionState>& State, EPlayerActionState Expected)
	{
		return State.IsSet() && State.GetValue() == Expected;
	}
}

// 行動の可否：Stage停止・Stun・Downed・ガジェット使用中（移動可否・Hold/OneShot・空中アミ）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerActionRulesPermissionTest, "REBoarGetch.Spec.PlayerActionRules.Permission",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerActionRulesPermissionTest::RunTest(const FString& Parameters)
{
	FPlayerActionStatus Free;
	TestFalse(TEXT("通常は止まっていない"), FPlayerActionRules::IsGameplayBlocked(Free));
	TestTrue(TEXT("通常は移動できる"), FPlayerActionRules::CanUseMovement(Free));
	TestTrue(TEXT("通常はSlotを切り替えられる"), FPlayerActionRules::CanSwitchGadgetSlot(Free));
	TestFalse(TEXT("通常はロックしない"), FPlayerActionRules::IsActionLocked(Free));

	// Stage停止・Stun・Downedはどれも全行動を止める。
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FPlayerActionStatus Blocked;
		Blocked.bStageProgressAllowed = Index != 0;
		Blocked.bStunned = Index == 1;
		Blocked.bDowned = Index == 2;
		Blocked.bGadgetInUse = true;
		Blocked.bGadgetUseAllowsMovement = true;
		Blocked.bGadgetUseIsHold = true;
		const FString Case = FString::Printf(TEXT("[%s] "), Index == 0 ? TEXT("Stage停止") : Index == 1 ? TEXT("Stun") : TEXT("Downed"));
		TestTrue(Case + TEXT("止まっている"), FPlayerActionRules::IsGameplayBlocked(Blocked));
		TestFalse(Case + TEXT("移動可能な使用中でも移動できない"), FPlayerActionRules::CanUseMovement(Blocked));
		TestFalse(Case + TEXT("Hold使用中でもSlotを切り替えられない"), FPlayerActionRules::CanSwitchGadgetSlot(Blocked));
		TestTrue(Case + TEXT("ロックする"), FPlayerActionRules::IsActionLocked(Blocked));
	}

	// 使用中の移動は開始時に保存した可否に従う。使用中は他の行動をロックする。
	FPlayerActionStatus OneShot;
	OneShot.bGadgetInUse = true;
	TestFalse(TEXT("移動を止める使用中は移動できない"), FPlayerActionRules::CanUseMovement(OneShot));
	TestFalse(TEXT("OneShot使用中はSlotを切り替えない"), FPlayerActionRules::CanSwitchGadgetSlot(OneShot));
	TestTrue(TEXT("使用中は行動をロック"), FPlayerActionRules::IsActionLocked(OneShot));

	FPlayerActionStatus Hold = OneShot;
	Hold.bGadgetUseAllowsMovement = true;
	Hold.bGadgetUseIsHold = true;
	TestTrue(TEXT("移動可能な使用中は移動できる"), FPlayerActionRules::CanUseMovement(Hold));
	TestTrue(TEXT("Hold使用中はSlotを切り替えられる"), FPlayerActionRules::CanSwitchGadgetSlot(Hold));

	FPlayerActionStatus AirNet = Hold;
	AirNet.bAirNetDropActive = true;
	TestFalse(TEXT("空中アミ中はSlotを切り替えない"), FPlayerActionRules::CanSwitchGadgetSlot(AirNet));
	return true;
}

// 行動状態：地上（UseGadget/Idle/Walk/Run）と移動モード変化（Fall/DoubleJump）、変えない場合。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerActionRulesStateTest, "REBoarGetch.Spec.PlayerActionRules.State",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerActionRulesStateTest::RunTest(const FString& Parameters)
{
	using namespace PlayerActionRulesTests;

	FPlayerActionStatus Ground;
	TestTrue(TEXT("入力なしはIdle"), IsState(FPlayerActionRules::ResolveGroundState(Ground, false), EPlayerActionState::Idle));
	TestTrue(TEXT("入力ありはWalk"), IsState(FPlayerActionRules::ResolveGroundState(Ground, true), EPlayerActionState::Walk));
	Ground.bDashing = true;
	TestTrue(TEXT("Dash中の入力はRun"), IsState(FPlayerActionRules::ResolveGroundState(Ground, true), EPlayerActionState::Run));
	Ground.bGadgetInUse = true;
	Ground.bGadgetUseAllowsMovement = true;
	TestTrue(TEXT("使用中は入力があってもUseGadget"), IsState(FPlayerActionRules::ResolveGroundState(Ground, true), EPlayerActionState::UseGadget));

	FPlayerActionStatus Air;
	Air.bFalling = true;
	TestFalse(TEXT("空中では地上の状態にしない"), FPlayerActionRules::ResolveGroundState(Air, true).IsSet());
	FPlayerActionStatus Stunned;
	Stunned.bStunned = true;
	TestFalse(TEXT("Stun中は地上の状態にしない"), FPlayerActionRules::ResolveGroundState(Stunned, false).IsSet());

	// 移動モード変化：空中はジャンプ回数で決め、地上は地上の判定に従う。
	TestTrue(TEXT("1回目のジャンプ後の空中はFall"),
	         IsState(FPlayerActionRules::ResolveMovementModeState(Air, EPlayerActionState::Jump, 1, false), EPlayerActionState::Fall));
	TestTrue(TEXT("二段ジャンプ後の空中はDoubleJump"),
	         IsState(FPlayerActionRules::ResolveMovementModeState(Air, EPlayerActionState::DoubleJump, 2, false), EPlayerActionState::DoubleJump));
	FPlayerActionStatus Landed;
	TestTrue(TEXT("着地して入力ありはWalk"),
	         IsState(FPlayerActionRules::ResolveMovementModeState(Landed, EPlayerActionState::Fall, 0, true), EPlayerActionState::Walk));

	// Stage停止中でも空中の状態は追う（地上の状態は変えない）。
	FPlayerActionStatus StoppedAir = Air;
	StoppedAir.bStageProgressAllowed = false;
	TestTrue(TEXT("Stage停止中も落下はFall"),
	         IsState(FPlayerActionRules::ResolveMovementModeState(StoppedAir, EPlayerActionState::Idle, 0, false), EPlayerActionState::Fall));
	FPlayerActionStatus StoppedGround;
	StoppedGround.bStageProgressAllowed = false;
	TestFalse(TEXT("Stage停止中は地上の状態を変えない"),
	          FPlayerActionRules::ResolveMovementModeState(StoppedGround, EPlayerActionState::Fall, 0, true).IsSet());

	// Stun・Downed・捕獲中は移動モードが変わっても状態を変えない。
	TestFalse(TEXT("Stun中は変えない"),
	          FPlayerActionRules::ResolveMovementModeState(Stunned, EPlayerActionState::Stun, 0, false).IsSet());
	FPlayerActionStatus Downed;
	Downed.bDowned = true;
	Downed.bFalling = true;
	TestFalse(TEXT("Downed中は変えない"),
	          FPlayerActionRules::ResolveMovementModeState(Downed, EPlayerActionState::Down, 1, false).IsSet());
	TestFalse(TEXT("捕獲中は変えない"),
	          FPlayerActionRules::ResolveMovementModeState(Air, EPlayerActionState::Capture, 1, false).IsSet());
	return true;
}
#endif
