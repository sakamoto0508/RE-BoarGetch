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
#endif
