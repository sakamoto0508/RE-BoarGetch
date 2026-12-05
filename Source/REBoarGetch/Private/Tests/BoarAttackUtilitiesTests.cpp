#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarAttackUtilities.h"

// FBoarAttackUtilitiesのうちWorldを使わない計算（後退の打ち切り・向き直り）を確かめる。
// Boarへ適用する側（突進・後退の開始と後片付け）は、攻撃Taskを動かす既存の回帰テストで確かめている。

namespace BoarAttackUtilitiesTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// 後退：所定距離まで下がるか、打ち切り時間で終える。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarAttackUtilitiesRetreatTest, "REBoarGetch.Spec.BoarAttackUtilities.Retreat",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarAttackUtilitiesRetreatTest::RunTest(const FString& Parameters)
{
	using namespace BoarAttackUtilitiesTests;

	// 本来かかる時間（300cm ÷ 300cm/s = 1秒）の1.5倍＋0.2秒。
	TestEqual(TEXT("想定時間の1.5倍＋0.2秒で打ち切る"), FBoarAttackUtilities::GetRetreatTimeLimit(300.f, 300.f), 1.7f, Tolerance);
	TestEqual(TEXT("速度0でも割り算しない（1cm/sとして扱う）"),
	          FBoarAttackUtilities::GetRetreatTimeLimit(3.f, 0.f), 4.7f, Tolerance);

	const FVector Start(0.0, 0.0, 0.0);
	TestTrue(TEXT("距離・時間とも未達なら続ける"),
	         FBoarAttackUtilities::ShouldKeepRetreating(Start, FVector(100.0, 0.0, 0.0), 300.f, 0.5f, 1.7f));
	TestFalse(TEXT("所定距離まで下がったら終える"),
	          FBoarAttackUtilities::ShouldKeepRetreating(Start, FVector(0.0, 300.0, 0.0), 300.f, 0.5f, 1.7f));
	TestFalse(TEXT("壁などで下がれなくても打ち切り時間で終える"),
	          FBoarAttackUtilities::ShouldKeepRetreating(Start, FVector(10.0, 0.0, 0.0), 300.f, 1.7f, 1.7f));
	TestTrue(TEXT("距離は水平方向だけで測る（段差で上下しても距離に数えない）"),
	         FBoarAttackUtilities::ShouldKeepRetreating(Start, FVector(100.0, 0.0, 500.0), 300.f, 0.5f, 1.7f));
	return true;
}

// 向き直り：旋回速度の範囲でだけ回る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarAttackUtilitiesTurnTest, "REBoarGetch.Spec.BoarAttackUtilities.Turn",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarAttackUtilitiesTurnTest::RunTest(const FString& Parameters)
{
	using namespace BoarAttackUtilitiesTests;
	const FRotator Facing(0.f, 0.f, 0.f);
	const FVector Left(0.0, 1.0, 0.0); // Yaw 90度

	TestEqual(TEXT("1フレームでは旋回速度の分だけ回る"),
	          FBoarAttackUtilities::GetTurnedYaw(Facing, Left, 0.1f, 360.f), 36.f, Tolerance);
	TestEqual(TEXT("十分な時間があれば目標の向きで止まる"),
	          FBoarAttackUtilities::GetTurnedYaw(Facing, Left, 1.f, 360.f), 90.f, Tolerance);
	TestEqual(TEXT("近い側へ回る（-90度へは右回り）"),
	          FBoarAttackUtilities::GetTurnedYaw(Facing, -Left, 0.1f, 360.f), -36.f, Tolerance);
	TestEqual(TEXT("経過時間0なら回らない"),
	          FBoarAttackUtilities::GetTurnedYaw(Facing, Left, 0.f, 360.f), 0.f, Tolerance);
	return true;
}
// 移動速度の復元：攻撃が最後に書いた速度が残っているときだけ戻す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarAttackUtilitiesRestoreSpeedTest, "REBoarGetch.Spec.BoarAttackUtilities.RestoreSpeed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarAttackUtilitiesRestoreSpeedTest::RunTest(const FString& Parameters)
{
	FBoarAttackMovementSnapshot Snapshot;
	TestFalse(TEXT("控えが無ければ戻さない"), FBoarAttackUtilities::ShouldRestoreWalkSpeed(Snapshot, 0.f));

	Snapshot.bSaved = true;
	Snapshot.WalkSpeed = 300.f;
	TestFalse(TEXT("攻撃が速度を書いていなければ戻さない"), FBoarAttackUtilities::ShouldRestoreWalkSpeed(Snapshot, 300.f));

	Snapshot.AppliedWalkSpeed = 900.f;
	TestTrue(TEXT("突進の速度が残っていれば戻す"), FBoarAttackUtilities::ShouldRestoreWalkSpeed(Snapshot, 900.f));
	TestFalse(TEXT("攻撃中に別の処理が書き換えた速度は戻さない"), FBoarAttackUtilities::ShouldRestoreWalkSpeed(Snapshot, 450.f));

	Snapshot.bSaved = false;
	TestFalse(TEXT("控えを取れなかった攻撃では速度を書いていても戻さない"), FBoarAttackUtilities::ShouldRestoreWalkSpeed(Snapshot, 900.f));
	return true;
}
#endif
