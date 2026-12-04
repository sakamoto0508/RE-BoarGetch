#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarEscapeMotion.h"
#include "Boar/BoarDataAsset.h"

// FBoarEscapeMotionはWorldもActorも使わないため、時刻と位置を引数で渡して判定だけを確かめる。
// 逃走の開始（SessionStartTime・段階の設定）はまだABoarBase側にあるので、準備ではGetMutableStateで状態を直接作る。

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
		Motion.GetMutableState().SessionStartTime = 0.0;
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
		Motion.GetMutableState().SessionStartTime = 0.0;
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
		Motion.GetMutableState().SessionStartTime = 0.0;
		const FBoarEscapeThreatHoldResult Result = Motion.UpdateThreatHold(5.0, true, false, false, Instant);
		TestTrue(TEXT("同じフレームで見失い始めた"), Result.bJustLost);
		TestTrue(TEXT("同じフレームで逃げ切った"), Result.Outcome == EBoarEscapeThreatHold::Escaped);
		TestEqual(TEXT("同じフレームの逃走秒数は消す前の値"), Result.SessionSeconds, 5.0f, Tolerance);
	}

	// 4) 無効なとき（逃走していない・設定オフ・逃走が始まっていない）はInactiveで、見失った時刻を消す。
	{
		FBoarEscapeMotion Motion;
		Motion.GetMutableState().SessionStartTime = 0.0;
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
	FBoarEscapeMotion Motion;
	FBoarEscapeMotionState& Setup = Motion.GetMutableState();
	Setup.Phase = EBoarEscapeTurnPhase::Brace;
	Setup.PhaseElapsed = 0.3f;
	Setup.TurnSign = 1.0f;
	Setup.PivotTurnRate = 90.0f;
	Setup.PivotStartTime = 2.0;
	Setup.Suspended.bValid = true;
	Setup.LastExitTime = 5.0;
	Setup.LastPivotEndTime = 4.0;
	Setup.SessionStartTime = 1.0;
	Motion.SetHeading(FVector(0.0, 1.0, 0.0));
	Motion.StartCommit(3.0, FVector::ZeroVector, false);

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
#endif
