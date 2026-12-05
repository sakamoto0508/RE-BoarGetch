#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarEscapeMotion.h"
#include "Boar/BoarDataAsset.h"

// FBoarEscapeMotionはWorldもActorも使わないため、時刻と位置を引数で渡して判定だけを確かめる。
// 状態は公開されている関数（BeginSession・SetPhaseなど）だけで作る。

namespace BoarEscapeMotionTests
{
	constexpr float Tolerance = 1.0e-3f;

	FBoarEscapeTurnSettings MakeSettings()
	{
		FBoarEscapeTurnSettings Settings;
		Settings.bEnabled = true; // 初期値はfalse
		Settings.EscapeMinDuration = 3.0f;
		Settings.EscapeLoseDuration = 2.0f;
		Settings.MinPivotInterval = 1.2f;
		Settings.DirectionCommitDuration = 1.2f;
		return Settings;
	}
}

// 逃げ切り判定：見失い始め・再認識・最低逃走時間・見失い猶予・無効時の後始末。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionThreatHoldTest, "REBoarGetch.Spec.EscapeMotion.ThreatHold",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionThreatHoldTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	const FBoarEscapeTurnSettings Settings = MakeSettings();

	// 1) 見失う → 再認識 → また見失う → 逃げ切る、の一連の流れ。
	{
		FBoarEscapeMotion Motion;
		Motion.BeginSession(0.0);
		auto Hold = [&](double Now, bool bThreatPerceived, bool bOtherPerceived = false)
		{
			return Motion.UpdateThreatHold(Now, true, bThreatPerceived, bOtherPerceived, Settings);
		};

		FBoarEscapeThreatHoldResult Result = Hold(0.5, true);
		TestTrue(TEXT("認識中はPerceived"), Result.Outcome == EBoarEscapeThreatHold::Perceived);
		TestFalse(TEXT("見失っていなければ再認識ではない"), Result.bReacquired);

		Result = Hold(1.0, false);
		TestTrue(TEXT("見失った最初のフレームはbJustLost"), Result.bJustLost);
		TestTrue(TEXT("見失った最初のフレームも同時にHolding"), Result.Outcome == EBoarEscapeThreatHold::Holding);
		TestEqual(TEXT("見失った時刻を記録する"), Motion.GetState().ThreatLostTime, 1.0);
		TestEqual(TEXT("見失い始めの逃走秒数"), Result.SessionSeconds, 1.0f, Tolerance);

		Result = Hold(1.5, false, true);
		TestTrue(TEXT("別の相手を認識中はOther"), Result.Outcome == EBoarEscapeThreatHold::Other);
		TestEqual(TEXT("別の相手を認識中は見失った時刻を変えない"), Motion.GetState().ThreatLostTime, 1.0);

		Result = Hold(2.0, true);
		TestTrue(TEXT("猶予内に見つかればPerceived"), Result.Outcome == EBoarEscapeThreatHold::Perceived);
		TestTrue(TEXT("見失っていた相手の再認識"), Result.bReacquired);
		TestEqual(TEXT("再認識までの見失い秒数"), Result.LostSeconds, 1.0f, Tolerance);
		TestTrue(TEXT("再認識で見失った時刻を消す"), Motion.GetState().ThreatLostTime < 0.0);

		Result = Hold(2.5, false);
		TestTrue(TEXT("再び見失うと見失い始めからやり直す"), Result.bJustLost);

		Result = Hold(4.0, false);
		TestTrue(TEXT("最低逃走時間を過ぎても見失い猶予内ならHolding"), Result.Outcome == EBoarEscapeThreatHold::Holding);
		TestFalse(TEXT("見失い続けている間はbJustLostではない"), Result.bJustLost);

		Result = Hold(4.6, false);
		TestTrue(TEXT("最低逃走時間と見失い猶予の両方を過ぎたらEscaped"), Result.Outcome == EBoarEscapeThreatHold::Escaped);
		TestEqual(TEXT("逃げ切りの見失い秒数は消す前の値"), Result.LostSeconds, 2.1f, Tolerance);
		TestEqual(TEXT("逃げ切りの逃走秒数は消す前の値"), Result.SessionSeconds, 4.6f, Tolerance);
		TestTrue(TEXT("逃げ切りで逃走の開始時刻を消す"), Motion.GetState().SessionStartTime < 0.0);
		TestTrue(TEXT("逃げ切りで見失った時刻を消す"), Motion.GetState().ThreatLostTime < 0.0);

		Result = Hold(5.0, false);
		TestTrue(TEXT("逃げ切った後はInactive"), Result.Outcome == EBoarEscapeThreatHold::Inactive);
	}

	// 2) 見失い猶予を過ぎても、最低逃走時間内は逃げ続ける。
	{
		FBoarEscapeMotion Motion;
		Motion.BeginSession(0.0);
		Motion.UpdateThreatHold(0.1, true, false, false, Settings);
		FBoarEscapeThreatHoldResult Result = Motion.UpdateThreatHold(2.5, true, false, false, Settings);
		TestTrue(TEXT("見失い猶予を過ぎても最低逃走時間内はHolding"), Result.Outcome == EBoarEscapeThreatHold::Holding);
		Result = Motion.UpdateThreatHold(3.1, true, false, false, Settings);
		TestTrue(TEXT("最低逃走時間を過ぎたらEscaped"), Result.Outcome == EBoarEscapeThreatHold::Escaped);
	}

	// 3) 見失い猶予0・最低逃走時間経過済みなら、見失った最初のフレームで逃げ切る（bJustLostとEscapedが同時）。
	{
		FBoarEscapeTurnSettings Instant = Settings;
		Instant.EscapeLoseDuration = 0.0f;
		FBoarEscapeMotion Motion;
		Motion.BeginSession(0.0);
		const FBoarEscapeThreatHoldResult Result = Motion.UpdateThreatHold(5.0, true, false, false, Instant);
		TestTrue(TEXT("同じフレームで見失い始めた"), Result.bJustLost);
		TestTrue(TEXT("同じフレームで逃げ切った"), Result.Outcome == EBoarEscapeThreatHold::Escaped);
		TestEqual(TEXT("同じフレームの逃走秒数は消す前の値"), Result.SessionSeconds, 5.0f, Tolerance);
	}

	// 4) 無効なとき（逃走していない・設定オフ・逃走が始まっていない）はInactiveで、見失った時刻を消す。
	{
		FBoarEscapeMotion Motion;
		Motion.BeginSession(0.0);
		Motion.UpdateThreatHold(1.0, true, false, false, Settings);
		TestTrue(TEXT("準備：見失った時刻がある"), Motion.GetState().ThreatLostTime >= 0.0);
		FBoarEscapeThreatHoldResult Result = Motion.UpdateThreatHold(1.5, false, false, false, Settings);
		TestTrue(TEXT("逃走していなければInactive"), Result.Outcome == EBoarEscapeThreatHold::Inactive);
		TestTrue(TEXT("逃走していなければ見失った時刻を消す"), Motion.GetState().ThreatLostTime < 0.0);

		Motion.UpdateThreatHold(2.0, true, false, false, Settings);
		FBoarEscapeTurnSettings Disabled = Settings;
		Disabled.bEnabled = false;
		Result = Motion.UpdateThreatHold(2.5, true, false, false, Disabled);
		TestTrue(TEXT("設定オフならInactive"), Result.Outcome == EBoarEscapeThreatHold::Inactive);
		TestTrue(TEXT("設定オフなら見失った時刻を消す"), Motion.GetState().ThreatLostTime < 0.0);

		FBoarEscapeMotion NotStarted;
		Result = NotStarted.UpdateThreatHold(1.0, true, false, false, Settings);
		TestTrue(TEXT("逃走が始まっていなければInactive"), Result.Outcome == EBoarEscapeThreatHold::Inactive);
	}

	return true;
}

// リセット：段階・方向・方向維持・控えは戻し、前回の時刻・逃走の開始時刻は残す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionResetTest, "REBoarGetch.Spec.EscapeMotion.Reset",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionResetTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	const FBoarEscapeTurnSettings Settings = MakeSettings();

	// 逃走中に切り返して踏ん張っている状態を作る。
	FBoarEscapeMotion Motion;
	Motion.BeginSession(1.0);
	Motion.SetHeading(FVector(0.0, 1.0, 0.0));
	Motion.StartCommit(4.0, FVector::ZeroVector, true); // 前回の旋回終了：4.0
	Motion.BeginPivot(4.5, 90.0f, 90.0f, EBoarEscapePivotReason::Reevaluate, 300.0f);
	Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 4.6, 0.0f, Settings);
	Motion.AdvancePhase(0.3f);
	FBoarSuspendedEscape Snapshot;
	Snapshot.bValid = true;
	Motion.SetSuspended(Snapshot);
	Motion.MarkExit(5.0);
	TestTrue(TEXT("準備：切り返しの旋回速度が決まっている"), Motion.GetState().PivotTurnRate > 0.0f);

	TestTrue(TEXT("段階が動いていたらtrue"), Motion.Reset());

	const FBoarEscapeMotionState& State = Motion.GetState();
	TestTrue(TEXT("段階はNoneへ"), State.Phase == EBoarEscapeTurnPhase::None);
	TestTrue(TEXT("直前の段階を残す"), State.PreviousPhase == EBoarEscapeTurnPhase::Brace);
	TestEqual(TEXT("段階の経過秒数を戻す"), State.PhaseElapsed, 0.0f);
	TestEqual(TEXT("旋回方向を戻す"), State.TurnSign, 0.0f);
	TestEqual(TEXT("切り返しの旋回速度を戻す"), State.PivotTurnRate, 0.0f);
	TestFalse(TEXT("維持方向を消す"), State.bHasHeading);
	TestTrue(TEXT("方向維持を止める"), State.CommitStartTime < 0.0);
	TestTrue(TEXT("切り返しの計測を止める"), State.PivotStartTime < 0.0);
	TestFalse(TEXT("再開の控えを消す"), State.Suspended.bValid);

	// 再入・再開・連続切り返しの判定に使う値は残す。
	TestEqual(TEXT("前回の逃走終了時刻は残す"), State.LastExitTime, 5.0);
	TestEqual(TEXT("前回の旋回終了時刻は残す"), State.LastPivotEndTime, 4.0);
	TestEqual(TEXT("逃走の開始時刻は残す"), State.SessionStartTime, 1.0);

	TestFalse(TEXT("段階が止まっていればfalse"), Motion.Reset());
	TestTrue(TEXT("2回目は直前の段階もNone"), Motion.GetState().PreviousPhase == EBoarEscapeTurnPhase::None);
	return true;
}

// 中断・再開の控え：作成→リセット→保存→取り出し→方向維持の引き継ぎ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionSuspendResumeTest, "REBoarGetch.Spec.EscapeMotion.SuspendResume",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionSuspendResumeTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	const FBoarEscapeTurnSettings Settings = MakeSettings();
	const FVector Right(0.0, 1.0, 0.0);

	FBoarEscapeMotion Motion;
	Motion.SetHeading(Right * 5.0);
	Motion.StartCommit(10.0, FVector::ZeroVector, true);

	const FBoarSuspendedEscape Snapshot = Motion.MakeSuspended(10.4, Settings);
	TestTrue(TEXT("方向があれば控えは有効"), Snapshot.bValid);
	TestTrue(TEXT("控えの方向は水平の単位ベクトル"), Snapshot.Heading.Equals(Right));
	TestEqual(TEXT("控えの方向維持の経過秒数"), Snapshot.CommitElapsed, 0.4f, Tolerance);
	TestTrue(TEXT("控えの段階"), Snapshot.Phase == EBoarEscapeTurnPhase::None);

	// SuspendEscapeと同じ順番：控える → リセット（控えも消える）→ 保存。
	Motion.Reset();
	Motion.SetSuspended(Snapshot);

	const FBoarSuspendedEscape Consumed = Motion.ConsumeSuspended();
	TestTrue(TEXT("取り出した控えは有効"), Consumed.bValid);
	TestTrue(TEXT("取り出した控えの方向"), Consumed.Heading.Equals(Right));
	TestFalse(TEXT("2回目の取り出しは無効"), Motion.ConsumeSuspended().bValid);

	const FVector ResumeLocation(100.0, 0.0, 0.0);
	Motion.ResumeCommit(20.0, ResumeLocation, Consumed.CommitElapsed);
	TestEqual(TEXT("再開後の方向維持は控えた経過秒数から続く"), Motion.GetCommitElapsed(20.0), 0.4f, Tolerance);
	TestEqual(TEXT("再開位置から距離を測り直す"), Motion.GetCommitDistance(ResumeLocation), 0.0f, Tolerance);
	TestEqual(TEXT("再開では連続切り返し抑制の基準を動かさない"), Motion.GetState().LastPivotEndTime, 10.0);

	Motion.ResumeCommit(30.0, ResumeLocation, -1.0f);
	TestEqual(TEXT("旋回中に控えた（負の経過秒数）なら0から"), Motion.GetCommitElapsed(30.0), 0.0f, Tolerance);

	// リセットは保存済みの控えも消す。
	Motion.SetSuspended(Snapshot);
	Motion.Reset();
	TestFalse(TEXT("リセット後は控えを取り出せない"), Motion.ConsumeSuspended().bValid);

	// 再開できない控え。
	FBoarEscapeMotion NoHeading;
	TestFalse(TEXT("方向がなければ控えは無効"), NoHeading.MakeSuspended(1.0, Settings).bValid);
	FBoarEscapeTurnSettings Disabled = Settings;
	Disabled.bEnabled = false;
	TestFalse(TEXT("設定オフなら控えは無効"), Motion.MakeSuspended(1.0, Disabled).bValid);
	return true;
}

// 方向維持と連続切り返しの抑制。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionCommitTest, "REBoarGetch.Spec.EscapeMotion.Commit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionCommitTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	const FBoarEscapeTurnSettings Settings = MakeSettings();

	FBoarEscapeMotion Motion;
	TestTrue(TEXT("始まる前の経過秒数は負"), Motion.GetCommitElapsed(100.0) < 0.0f);
	TestTrue(TEXT("始まる前の残り秒数は負"), Motion.GetCommitRemaining(100.0, Settings) < 0.0f);
	TestTrue(TEXT("始まる前の移動距離は負"), Motion.GetCommitDistance(FVector::ZeroVector) < 0.0f);
	TestFalse(TEXT("始まる前は再評価の時期ではない"), Motion.IsCommitExpired(100.0, Settings));
	TestFalse(TEXT("一度も旋回していなければ抑制しない"), Motion.IsPivotCoolingDown(100.0, Settings));

	// 止まらずに方向だけ確定し直す（障害物復帰・再評価）：抑制の基準は動かさない。
	Motion.StartCommit(100.0, FVector::ZeroVector, false);
	TestFalse(TEXT("旋回を終えていない方向維持では抑制しない"), Motion.IsPivotCoolingDown(100.5, Settings));
	TestEqual(TEXT("方向維持の残り秒数"), Motion.GetCommitRemaining(100.5, Settings), 0.7f, Tolerance);
	TestEqual(TEXT("水平の移動距離（高さは数えない）"), Motion.GetCommitDistance(FVector(300.0, 400.0, 50.0)), 500.0f,
	          Tolerance);
	TestFalse(TEXT("方向維持時間内は再評価しない"), Motion.IsCommitExpired(101.0, Settings));
	TestTrue(TEXT("方向維持時間を過ぎたら再評価"), Motion.IsCommitExpired(101.3, Settings));
	TestEqual(TEXT("過ぎた後の残り秒数は0"), Motion.GetCommitRemaining(102.0, Settings), 0.0f);

	// 旋回を終えて走り出す：ここから連続切り返しを抑制する。
	Motion.StartCommit(200.0, FVector::ZeroVector, true);
	TestEqual(TEXT("旋回の終了時刻を記録する"), Motion.GetState().LastPivotEndTime, 200.0);
	TestTrue(TEXT("旋回の直後は抑制する"), Motion.IsPivotCoolingDown(201.0, Settings));
	TestFalse(TEXT("MinPivotIntervalを過ぎたら抑制しない"), Motion.IsPivotCoolingDown(201.3, Settings));
	return true;
}
// 段階の進行：切り返しの開始・踏ん張りでの旋回速度・計測・Noneでの旋回方向の解除。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionPhaseTest, "REBoarGetch.Spec.EscapeMotion.Phase",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionPhaseTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	FBoarEscapeTurnSettings Settings = MakeSettings();
	Settings.PivotStopDuration = 0.6f;
	Settings.BraceDuration = 0.2f;
	Settings.bHoldHeadingDuringBrace = true;

	// 1) 切り返しの開始：旋回先・方向・計測値を記録し、方向維持を止める。
	FBoarEscapeMotion Motion;
	Motion.SetHeading(FVector(1.0, 0.0, 0.0));
	Motion.StartCommit(10.0, FVector::ZeroVector, false);
	Motion.BeginPivot(10.0, 90.0f, 90.0f, EBoarEscapePivotReason::NaturalObstacle, 400.0f);
	const FBoarEscapeMotionState& State = Motion.GetState();
	TestEqual(TEXT("旋回先"), State.TurnTargetYaw, 90.0f);
	TestEqual(TEXT("右回り"), State.TurnSign, 1.0f);
	TestTrue(TEXT("切り返しの理由"), State.LastPivotReason == EBoarEscapePivotReason::NaturalObstacle);
	TestEqual(TEXT("切り返しの回数"), State.PivotCount, 1);
	TestEqual(TEXT("旋回速度は踏ん張りで決めるので0"), State.PivotTurnRate, 0.0f);
	TestTrue(TEXT("切り返し中は方向維持を止める"), State.CommitStartTime < 0.0);
	TestEqual(TEXT("開始時の相手との距離"), State.PivotStartThreatDistance, 400.0f);

	// 2) 減速 → 踏ん張り：残り角度を、踏ん張りの後の停止時間（0.6-0.2=0.4秒）で回り切る速度にする。
	TestTrue(TEXT("段階が変わったらtrue"), Motion.SetPhase(EBoarEscapeTurnPhase::Decelerate, 10.0, 0.0f, Settings));
	Motion.AdvancePhase(0.25f);
	TestEqual(TEXT("経過秒数を進める"), State.PhaseElapsed, 0.25f, Tolerance);
	Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 10.3, 0.0f, Settings);
	TestEqual(TEXT("段階を変えたら経過秒数は0"), State.PhaseElapsed, 0.0f);
	TestTrue(TEXT("直前の段階"), State.PreviousPhase == EBoarEscapeTurnPhase::Decelerate);
	TestEqual(TEXT("踏ん張り中は向きを変えない設定：90度を0.4秒で"), State.PivotTurnRate, 225.0f, Tolerance);
	TestEqual(TEXT("止まった時刻を記録する"), State.PivotHeldStartTime, 10.3);
	TestEqual(TEXT("踏ん張り中は向きを変えない"), Motion.GetTurnRate(Settings), 0.0f);
	TestFalse(TEXT("同じ段階ならfalse"), Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 10.4, 45.0f, Settings));
	TestEqual(TEXT("踏ん張りからやり直しても止まった時刻は最初の値"), State.PivotHeldStartTime, 10.3);
	TestEqual(TEXT("やり直しでは残り角度（45度）から決め直す"), State.PivotTurnRate, 112.5f, Tolerance);

	FBoarEscapeTurnSettings TurnWhileBracing = Settings;
	TurnWhileBracing.bHoldHeadingDuringBrace = false;
	Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 10.5, 0.0f, TurnWhileBracing);
	TestEqual(TEXT("踏ん張り中も向きを変える設定：停止時間全体（0.6秒）で"), State.PivotTurnRate, 150.0f, Tolerance);

	// 3) 左回りで逆側を向いているときは、決めた回転方向のまま遠回りする（旋回方向は引き直さない）。
	Motion.BeginPivot(11.0, 90.0f, -90.0f, EBoarEscapePivotReason::Reevaluate, 300.0f);
	Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 11.0, 0.0f, TurnWhileBracing);
	TestEqual(TEXT("左回りで90度先へは270度回る"), State.PivotTurnRate, 270.0f / 0.6f, Tolerance);
	Motion.SetTurnDirection(30.0f);
	TestEqual(TEXT("再開時は残りの角度から旋回方向を決め直す"), State.TurnSign, 1.0f);

	// 4) 計測：切り返し中だけ最短距離を更新し、加速を終えたら計測を止める。
	Motion.TrackPivotThreatDistance(-1.0f);
	TestEqual(TEXT("相手がいない（負の距離）は無視"), State.PivotMinThreatDistance, 300.0f);
	Motion.TrackPivotThreatDistance(150.0f);
	Motion.TrackPivotThreatDistance(200.0f);
	TestEqual(TEXT("最短距離だけ残す"), State.PivotMinThreatDistance, 150.0f);
	Motion.EndPivotTiming();
	Motion.TrackPivotThreatDistance(50.0f);
	TestEqual(TEXT("計測を止めたら更新しない"), State.PivotMinThreatDistance, 150.0f);

	// 5) 加速 → None：旋回方向を0に戻す。
	Motion.SetAcceleration(0.4f, 0.8f);
	TestEqual(TEXT("加速の開始割合"), State.AccelerationStartRatio, 0.4f);
	TestEqual(TEXT("加速時間"), State.AccelerationDuration, 0.8f);
	Motion.SetPhase(EBoarEscapeTurnPhase::Accelerate, 12.0, 90.0f, Settings);
	Motion.SetPhase(EBoarEscapeTurnPhase::None, 12.8, 90.0f, Settings);
	TestEqual(TEXT("Noneでは旋回方向を0にする"), State.TurnSign, 0.0f);
	TestEqual(TEXT("旋回していなければ旋回方向は0"), Motion.GetTurnDirection(), 0.0f);

	// 6) 逃走開始の旋回・逃走の開始と終了・相手。
	FBoarEscapeMotion Start;
	Start.BeginStartTurn(-120.0f, -120.0f);
	TestEqual(TEXT("逃走開始の旋回は左回り"), Start.GetState().TurnSign, -1.0f);
	TestEqual(TEXT("逃走開始の旋回の回数"), Start.GetState().StartTurnCount, 1);
	Start.BeginSession(3.0);
	TestEqual(TEXT("逃走の開始時刻"), Start.GetState().SessionStartTime, 3.0);
	Start.MarkExit(7.0);
	TestEqual(TEXT("逃走Stateを抜けた時刻"), Start.GetState().LastExitTime, 7.0);
	Start.SetThreat(nullptr);
	TestFalse(TEXT("相手がnullptrなら設定しない"), Start.GetState().Threat.IsValid());
	return true;
}

// 旋回の計算：決めた回転方向に沿って進め、旋回先の手前0.5度で到達とする。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionRotationTest, "REBoarGetch.Spec.EscapeMotion.Rotation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionRotationTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;

	FBoarEscapeMotion Right;
	Right.BeginStartTurn(90.0f, 90.0f);
	TestEqual(TEXT("残りの角度"), Right.GetRemainingTurnYaw(30.0f), 60.0f, Tolerance);

	FBoarEscapeRotationStep Step = Right.StepRotation(0.0f, 360.0f, 0.1f);
	TestEqual(TEXT("旋回速度の分だけ右へ回る"), Step.Yaw, 36.0f, Tolerance);
	TestFalse(TEXT("まだ到達していない"), Step.bReached);

	Step = Right.StepRotation(80.0f, 360.0f, 0.1f);
	TestEqual(TEXT("旋回先を越えて回らない"), Step.Yaw, 90.0f, Tolerance);
	TestTrue(TEXT("回り切ったら到達"), Step.bReached);

	Step = Right.StepRotation(89.7f, 0.0f, 0.1f);
	TestTrue(TEXT("残り0.5度未満は到達"), Step.bReached);
	TestEqual(TEXT("到達したら旋回先にそろえる"), Step.Yaw, 90.0f, Tolerance);

	Step = Right.StepRotation(89.0f, 6.0f, 0.1f);
	TestTrue(TEXT("このフレームで残り0.5度以下まで回れば到達"), Step.bReached);
	TestEqual(TEXT("到達しても進めた分だけ回る"), Step.Yaw, 89.6f, Tolerance);

	// 左回りに決めたら、右の方が近くても遠回りする（旋回方向を引き直さない）。
	FBoarEscapeMotion Left;
	Left.BeginStartTurn(90.0f, -270.0f);
	Step = Left.StepRotation(0.0f, 90.0f, 1.0f);
	TestEqual(TEXT("左回りは決めた方向のまま"), Step.Yaw, -90.0f, Tolerance);
	TestFalse(TEXT("遠回りの途中は未到達"), Step.bReached);
	return true;
}

// 状態遷移全体：逃走開始の旋回 → 加速 → 走行、切り返しの減速 → 踏ん張り → 停止旋回 → 加速 → 走行。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionTurnStepTest, "REBoarGetch.Spec.EscapeMotion.TurnStep",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionTurnStepTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	FBoarEscapeTurnSettings Settings = MakeSettings();
	Settings.StartTurnRateDegreesPerSecond = 540.0f;
	Settings.DecelerateDuration = 0.15f;
	Settings.BraceDuration = 0.2f;
	Settings.PivotStopDuration = 0.6f;
	Settings.bHoldHeadingDuringBrace = true;

	// ABoarBase::TickEscapeTurnと同じ順番：経過秒数を進める → 向きを変える段階なら回す → 切り替えを決める。
	FBoarEscapeMotion Motion;
	float Yaw = 0.0f;
	auto Tick = [&](float Dt)
	{
		Motion.AdvancePhase(Dt);
		bool bReached = false;
		if (const TOptional<float> Rate = Motion.GetPhaseRotationRate(Settings))
		{
			const FBoarEscapeRotationStep Step = Motion.StepRotation(Yaw, *Rate, Dt);
			Yaw = Step.Yaw;
			bReached = Step.bReached;
		}
		return Motion.EvaluateTurnStep(bReached, Settings);
	};

	TestTrue(TEXT("走行中（None）は何もしない"), Tick(1.0f) == EBoarEscapeTurnStep::Continue);
	TestFalse(TEXT("走行中は旋回途中ではない"), Motion.IsTurnInProgress());

	// 1) 逃走開始の旋回：180度を540度/秒で回る（約0.33秒）。
	Motion.BeginStartTurn(180.0f, 180.0f);
	Motion.SetPhase(EBoarEscapeTurnPhase::StartTurn, 0.0, Yaw, Settings);
	TestTrue(TEXT("逃走開始の旋回は旋回途中"), Motion.IsTurnInProgress());
	TestEqual(TEXT("逃走開始の旋回の速度"), Motion.GetPhaseRotationRate(Settings).Get(0.0f), 540.0f);
	TestTrue(TEXT("回り切るまで続ける"), Tick(0.2f) == EBoarEscapeTurnStep::Continue);
	TestTrue(TEXT("回り切ったら加速へ"), Tick(0.2f) == EBoarEscapeTurnStep::StartTurnFinished);
	TestEqual(TEXT("旋回先を向いている"), Yaw, 180.0f, Tolerance);

	Motion.SetAcceleration(0.5f, 0.3f);
	Motion.SetPhase(EBoarEscapeTurnPhase::Accelerate, 0.4, Yaw, Settings);
	TestFalse(TEXT("加速中は旋回途中ではない（新しい切り返しを始められる）"), Motion.IsTurnInProgress());
	TestFalse(TEXT("加速中は向きを変えない"), Motion.GetPhaseRotationRate(Settings).IsSet());
	TestTrue(TEXT("加速時間の途中"), Tick(0.2f) == EBoarEscapeTurnStep::Continue);
	TestTrue(TEXT("加速時間を過ぎたら走行へ"), Tick(0.1f) == EBoarEscapeTurnStep::AccelerationFinished);
	Motion.SetPhase(EBoarEscapeTurnPhase::None, 0.7, Yaw, Settings);

	// 2) 切り返し：左へ90度（180 → 90）。
	Motion.BeginPivot(1.0, 90.0f, -90.0f, EBoarEscapePivotReason::Reevaluate, 500.0f);
	Motion.SetPhase(EBoarEscapeTurnPhase::Decelerate, 1.0, Yaw, Settings);
	TestFalse(TEXT("減速中は向きを変えない"), Motion.GetPhaseRotationRate(Settings).IsSet());
	TestTrue(TEXT("減速時間の途中"), Tick(0.1f) == EBoarEscapeTurnStep::Continue);
	TestTrue(TEXT("減速を終えたら踏ん張りへ"), Tick(0.06f) == EBoarEscapeTurnStep::EnterBrace);

	Motion.SetPhase(EBoarEscapeTurnPhase::Brace, 1.15, Yaw, Settings);
	TestFalse(TEXT("踏ん張り中に向きを保つ設定では回さない"), Motion.GetPhaseRotationRate(Settings).IsSet());
	TestTrue(TEXT("踏ん張りの途中"), Tick(0.1f) == EBoarEscapeTurnStep::Continue);
	TestEqual(TEXT("踏ん張り中は向きが変わらない"), Yaw, 180.0f, Tolerance);
	TestTrue(TEXT("踏ん張りを終えたら停止旋回へ"), Tick(0.1f) == EBoarEscapeTurnStep::EnterHold);

	Motion.SetPhase(EBoarEscapeTurnPhase::Hold, 1.35, Yaw, Settings);
	TestEqual(TEXT("停止旋回は踏ん張りで決めた速度（90度を0.4秒）"), Motion.GetPhaseRotationRate(Settings).Get(0.0f), 225.0f, Tolerance);
	TestTrue(TEXT("停止時間の途中"), Tick(0.2f) == EBoarEscapeTurnStep::Continue);
	TestEqual(TEXT("左へ回っている"), Yaw, 135.0f, Tolerance);
	TestTrue(TEXT("停止時間を終えたら切り返しの加速へ"), Tick(0.25f) == EBoarEscapeTurnStep::PivotTurnFinished);
	TestEqual(TEXT("切り返し先を向いている"), Yaw, 90.0f, Tolerance);

	// 3) 停止時間は回り切ったかに関係なく終わる（回り切れなかった分は呼び出し側が合わせる）。
	FBoarEscapeMotion Slow;
	Slow.BeginPivot(2.0, 90.0f, 90.0f, EBoarEscapePivotReason::NaturalObstacle, 500.0f);
	Slow.SetPhase(EBoarEscapeTurnPhase::Hold, 2.0, 0.0f, Settings);
	Slow.AdvancePhase(0.45f);
	TestTrue(TEXT("未到達でも停止時間で走り出す"), Slow.EvaluateTurnStep(false, Settings) == EBoarEscapeTurnStep::PivotTurnFinished);

	// 4) 踏ん張り中も向きを変える設定。
	FBoarEscapeTurnSettings TurnWhileBracing = Settings;
	TurnWhileBracing.bHoldHeadingDuringBrace = false;
	Slow.SetPhase(EBoarEscapeTurnPhase::Brace, 2.5, 0.0f, TurnWhileBracing);
	TestTrue(TEXT("踏ん張り中も回す"), Slow.GetPhaseRotationRate(TurnWhileBracing).IsSet());
	return true;
}

// 控えた逃走への再開：見送る理由と、再開の仕方（旋回の続き・方向維持のやり直し・引き継ぎ）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapeMotionResumeDecisionTest, "REBoarGetch.Spec.EscapeMotion.ResumeDecision",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapeMotionResumeDecisionTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapeMotionTests;
	FBoarEscapeTurnSettings Settings = MakeSettings();
	Settings.ContinueEscapeGraceDuration = 0.5f;

	const AActor* Player = NewObject<AActor>(GetTransientPackage());
	const AActor* Other = NewObject<AActor>(GetTransientPackage());
	const FVector Forward(1.0, 0.0, 0.0);

	// 逃走中（相手あり）に別Stateへ移って控えた状態を作る（ABoarBase::SuspendEscapeと同じ順番）。
	auto MakeSuspendedMotion = [&](EBoarEscapeTurnPhase Phase, float TargetYaw)
	{
		FBoarEscapeMotion Motion;
		Motion.SetThreat(Player);
		Motion.BeginSession(0.0);
		Motion.SetHeading(Forward);
		if (Phase == EBoarEscapeTurnPhase::StartTurn)
			Motion.BeginStartTurn(TargetYaw, TargetYaw);
		else if (Phase != EBoarEscapeTurnPhase::None)
			Motion.BeginPivot(5.0, TargetYaw, TargetYaw, EBoarEscapePivotReason::Reevaluate, 300.0f);
		else
			Motion.StartCommit(5.0, FVector::ZeroVector, true);
		Motion.SetPhase(Phase, 5.0, 0.0f, Settings);
		const FBoarSuspendedEscape Snapshot = Motion.MakeSuspended(5.4, Settings);
		Motion.MarkExit(5.4);
		Motion.Reset();
		Motion.SetSuspended(Snapshot);
		return Motion;
	};
	auto Resume = [&](FBoarEscapeMotion& Motion, double Now, const AActor* Threat, bool bCaptured = false,
	                  float Yaw = 0.0f, const FBoarEscapeTurnSettings* Override = nullptr)
	{
		return Motion.BeginResume(Now, Threat, bCaptured, Yaw, FVector(100.0, 0.0, 0.0), Override ? *Override : Settings);
	};

	// 1) 見送り。
	{
		FBoarEscapeMotion Motion;
		TestTrue(TEXT("控えが無ければUnavailable"), Resume(Motion, 6.0, Player).Result == EBoarEscapeResumeResult::Unavailable);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		TestTrue(TEXT("Worldが無ければUnavailable"), Resume(Motion, -1.0, Player).Result == EBoarEscapeResumeResult::Unavailable);
		TestFalse(TEXT("見送っても控えは取り出される"), Motion.ConsumeSuspended().bValid);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		FBoarEscapeTurnSettings Disabled = Settings;
		Disabled.bEnabled = false;
		TestTrue(TEXT("無効ならDisabled"), Resume(Motion, 5.6, Player, false, 0.0f, &Disabled).Result == EBoarEscapeResumeResult::Disabled);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		TestTrue(TEXT("捕獲済みならCaptured"), Resume(Motion, 5.6, Player, true).Result == EBoarEscapeResumeResult::Captured);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		TestTrue(TEXT("別の相手ならDifferentThreat"), Resume(Motion, 5.6, Other).Result == EBoarEscapeResumeResult::DifferentThreat);
		TestTrue(TEXT("相手は新しい相手へ更新する"), Motion.GetThreat() == Other);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		TestTrue(TEXT("相手がいなければDifferentThreat"), Resume(Motion, 5.6, nullptr).Result == EBoarEscapeResumeResult::DifferentThreat);
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		const FBoarEscapeResumeDecision Late = Resume(Motion, 6.0, Player);
		TestTrue(TEXT("猶予を過ぎたらGapTooLong"), Late.Result == EBoarEscapeResumeResult::GapTooLong);
		TestEqual(TEXT("抜けてからの秒数"), static_cast<float>(Late.Gap), 0.6f, Tolerance);
		TestFalse(TEXT("見送りは再開ではない"), Late.IsResumed());
	}
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		// 逃げ切って終えた（逃走の開始時刻が消えた）。
		Motion.UpdateThreatHold(5.0, true, false, false, Settings);
		Motion.UpdateThreatHold(100.0, true, false, false, Settings);
		Motion.MarkExit(100.0);
		TestTrue(TEXT("逃げ切った逃走はAlreadyEscaped"), Resume(Motion, 100.2, Player).Result == EBoarEscapeResumeResult::AlreadyEscaped);
	}

	// 2) 走行中に抜けた：方向維持の経過秒数を引き継ぐ。
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::None, 0.0f);
		const FBoarEscapeResumeDecision Decision = Resume(Motion, 5.6, Player);
		TestTrue(TEXT("走行中ならResumedCommit"), Decision.Result == EBoarEscapeResumeResult::ResumedCommit);
		TestTrue(TEXT("再開した"), Decision.IsResumed());
		TestTrue(TEXT("維持方向を戻す"), Motion.HasHeading() && Motion.GetHeading().Equals(Forward));
		TestEqual(TEXT("方向維持は控えた0.4秒から続く"), Motion.GetCommitElapsed(5.6), 0.4f, Tolerance);
		TestEqual(TEXT("再開位置から距離を測り直す"), Motion.GetCommitDistance(FVector(100.0, 0.0, 0.0)), 0.0f, Tolerance);
	}

	// 3) 切り返しの途中で抜けた：踏ん張りからやり直す。
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::Hold, 90.0f);
		const FBoarEscapeResumeDecision Decision = Resume(Motion, 5.6, Player, false, 30.0f);
		TestTrue(TEXT("旋回が残っていればContinueTurn"), Decision.Result == EBoarEscapeResumeResult::ContinueTurn);
		TestTrue(TEXT("切り返しは踏ん張りから"), Decision.ResumePhase == EBoarEscapeTurnPhase::Brace);
		TestEqual(TEXT("残りの角度"), Decision.RemainingYaw, 60.0f, Tolerance);
		TestEqual(TEXT("旋回方向は右"), Motion.GetState().TurnSign, 1.0f);
	}

	// 4) 逃走開始の旋回の途中で抜けた：逃走開始の旋回を続ける。
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::StartTurn, -120.0f);
		const FBoarEscapeResumeDecision Decision = Resume(Motion, 5.6, Player, false, -10.0f);
		TestTrue(TEXT("逃走開始の旋回の続き"), Decision.Result == EBoarEscapeResumeResult::ContinueTurn);
		TestTrue(TEXT("逃走開始の旋回から"), Decision.ResumePhase == EBoarEscapeTurnPhase::StartTurn);
		TestEqual(TEXT("左回り"), Motion.GetState().TurnSign, -1.0f);
	}

	// 5) 旋回は回り切っていた：方向維持をやり直す。
	{
		FBoarEscapeMotion Motion = MakeSuspendedMotion(EBoarEscapeTurnPhase::Brace, 90.0f);
		TestTrue(TEXT("回り切っていればRestartCommit"),
		         Resume(Motion, 5.6, Player, false, 89.8f).Result == EBoarEscapeResumeResult::RestartCommit);
	}
	return true;
}
#endif
