#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarStamina.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStaminaMovementTest, "REBoarGetch.Spec.BoarStamina.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStaminaMovementTest::RunTest(const FString& Parameters)
{
	constexpr FBoarStaminaSettings Settings{100.0f, 20.0f, 25.0f, 0.4f, true, true};
	FBoarStamina Stamina;
	Stamina.InitializeForStage(Settings.MaxStamina, Settings.bUseStamina);
	TestEqual(TEXT("初期化後は種別の最大値"), Stamina.GetCurrent(), Settings.MaxStamina);

	// 旧UpdateStaminaの速度判定後の入力列と、その時点の残量を固定する。
	Stamina.Update(1.0f, true, true, Settings);
	TestEqual(TEXT("移動中の逃走で消費"), Stamina.GetCurrent(), 80.0f);
	TestEqual(TEXT("残量比"), Stamina.GetNormalized(Settings.MaxStamina, true), 0.8f);
	Stamina.Update(0.4f, true, false, Settings);
	TestEqual(TEXT("逃走限定では徘徊中も回復"), Stamina.GetCurrent(), 90.0f);
	Stamina.Update(0.2f, false, true, Settings);
	TestEqual(TEXT("逃走StateでもPivotなどの停止中は回復"), Stamina.GetCurrent(), 95.0f);
	Stamina.Update(1.0f, false, false, Settings);
	TestEqual(TEXT("回復は最大値で止まる"), Stamina.GetCurrent(), Settings.MaxStamina);

	FBoarStaminaSettings AllMovement = Settings;
	AllMovement.bDrainOnlyWhileEscaping = false;
	Stamina.Update(1.0f, true, false, AllMovement);
	TestEqual(TEXT("逃走限定でなければ通常移動でも消費"), Stamina.GetCurrent(), 80.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStaminaRecoveryTest, "REBoarGetch.Spec.BoarStamina.Recovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStaminaRecoveryTest::RunTest(const FString& Parameters)
{
	constexpr FBoarStaminaSettings Settings{100.0f, 20.0f, 20.0f, 0.4f, true, false};
	FBoarStamina Stamina;
	Stamina.Reset(Settings.MaxStamina);

	TestEqual(TEXT("残量0へ達したTickだけ枯渇を通知"),
		Stamina.Update(6.0f, true, false, Settings), EBoarStaminaUpdate::Exhausted);
	TestEqual(TEXT("残量は0未満にならない"), Stamina.GetCurrent(), 0.0f);
	TestTrue(TEXT("枯渇後は回復状態"), Stamina.IsRecovering());
	TestEqual(TEXT("残量0のままでも枯渇を再通知しない"),
		Stamina.Update(0.0f, true, false, Settings), EBoarStaminaUpdate::Unchanged);

	TestEqual(TEXT("回復中は移動していてもしきい値までは回復を継続"),
		Stamina.Update(1.5f, true, true, Settings), EBoarStaminaUpdate::Unchanged);
	TestEqual(TEXT("しきい値の手前の残量"), Stamina.GetCurrent(), 30.0f);
	TestTrue(TEXT("しきい値未満で回復状態を維持"), Stamina.IsRecovering());
	TestEqual(TEXT("しきい値ちょうどで回復完了を通知"),
		Stamina.Update(0.5f, true, true, Settings), EBoarStaminaUpdate::Recovered);
	TestEqual(TEXT("完了直後の残量"), Stamina.GetCurrent(), 40.0f);
	TestFalse(TEXT("復帰しきい値で回復状態を解除"), Stamina.IsRecovering());
	TestEqual(TEXT("復帰後の移動で消費を再開し、回復完了を再通知しない"),
		Stamina.Update(1.0f, true, true, Settings), EBoarStaminaUpdate::Unchanged);
	TestEqual(TEXT("復帰後の消費量"), Stamina.GetCurrent(), 20.0f);

	Stamina.Update(2.0f, true, true, Settings);
	Stamina.Reset(60.0f);
	TestEqual(TEXT("種別切替・解放で新しい最大値へ戻る"), Stamina.GetCurrent(), 60.0f);
	TestFalse(TEXT("Resetで疲労を解除"), Stamina.IsRecovering());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStaminaBoundaryTest, "REBoarGetch.Spec.BoarStamina.Boundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStaminaBoundaryTest::RunTest(const FString& Parameters)
{
	FBoarStaminaSettings Settings{100.0f, 20.0f, 20.0f, 0.4f, false, false};
	FBoarStamina Stamina;
	Stamina.InitializeForStage(Settings.MaxStamina, Settings.bUseStamina);
	TestEqual(TEXT("非対応種別の更新には副作用を要求しない"),
		Stamina.Update(1.0f, true, true, Settings), EBoarStaminaUpdate::NoSideEffects);
	TestEqual(TEXT("非対応種別の残量は初期値を維持"), Stamina.GetCurrent(), Settings.MaxStamina);
	TestFalse(TEXT("非対応種別は初期化で回復状態を解除"), Stamina.IsRecovering());
	TestEqual(TEXT("非対応種別の残量比は1"), Stamina.GetNormalized(Settings.MaxStamina, false), 1.0f);

	Settings.bUseStamina = true;
	Settings.MaxStamina = 0.0f;
	TestEqual(TEXT("最大値0は回復状態へ移すが通常の枯渇通知を要求しない"),
		Stamina.Update(1.0f, true, false, Settings), EBoarStaminaUpdate::NoSideEffects);
	TestEqual(TEXT("無効な最大値での残量"), Stamina.GetCurrent(), 0.0f);
	TestTrue(TEXT("無効な最大値で既存の回復フラグを維持"), Stamina.IsRecovering());
	TestEqual(TEXT("無効な最大値での残量比は1"), Stamina.GetNormalized(0.0f, true), 1.0f);

	Settings.MaxStamina = 80.0f;
	Stamina.InitializeForStage(Settings.MaxStamina, true);
	TestTrue(TEXT("対応種別のステージ初期化のみでは回復フラグを保持"), Stamina.IsRecovering());
	TestEqual(TEXT("0秒でも残量がしきい値以上なら回復を完了"),
		Stamina.Update(0.0f, false, false, Settings), EBoarStaminaUpdate::Recovered);
	TestEqual(TEXT("0秒では回復量・消費量が増減しない"), Stamina.GetCurrent(), Settings.MaxStamina);

	Settings.RecoverExitRatio = 0.0f;
	Stamina.Update(5.0f, true, false, Settings);
	TestEqual(TEXT("復帰しきい値が0でも、残量0の枯渇判定を優先"),
		Stamina.Update(0.0f, false, false, Settings), EBoarStaminaUpdate::Unchanged);
	TestTrue(TEXT("復帰しきい値0かつ残量0で回復を継続"), Stamina.IsRecovering());
	Stamina.InitializeForStage(Settings.MaxStamina, false);
	TestFalse(TEXT("非対応設定の適用で回復状態を解除"), Stamina.IsRecovering());
	return true;
}
#endif
