#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Title/BoarTitleFlow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleFlowNormalTest, "REBoarGetch.Spec.TitleFlow.NormalPlayback",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleFlowNormalTest::RunTest(const FString& Parameters)
{
	FBoarTitleFlow Flow;
	TestTrue(TEXT("読み込み中は決定を無視する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestFalse(TEXT("読み込み中はロゴを出さない"), Flow.RequestLogo());
	TestFalse(TEXT("読み込み中は背景ループを始めない"), Flow.RequestBackgroundLoop());

	TestTrue(TEXT("イントロを開始する"), Flow.BeginIntro());
	TestFalse(TEXT("イントロの開始は1回だけ"), Flow.BeginIntro());

	// 自然な再生：Marked Frameでロゴ → ロゴ登場完了 → イントロ終了で背景ループ → 入力待ち。
	TestTrue(TEXT("Marked Frameでロゴを出す"), Flow.RequestLogo());
	Flow.NotifyLogoEntranceFinished();
	TestFalse(TEXT("背景ループ開始前は入力待ちへ進まない"), Flow.TryEnterWaitingForInput());
	TestTrue(TEXT("イントロ中のまま"), Flow.GetState() == EBoarTitleState::Intro);

	TestTrue(TEXT("イントロ終了で背景ループを始める"), Flow.RequestBackgroundLoop());
	TestFalse(TEXT("ロゴは2回出さない"), Flow.RequestLogo());
	TestTrue(TEXT("入力待ちへ進む"), Flow.TryEnterWaitingForInput());
	TestFalse(TEXT("入力待ちへの切り替え（PRESS START表示）は1回だけ"), Flow.TryEnterWaitingForInput());
	TestTrue(TEXT("入力待ち"), Flow.GetState() == EBoarTitleState::WaitingForInput);

	TestTrue(TEXT("入力待ちの決定で遷移する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
	TestTrue(TEXT("遷移中"), Flow.GetState() == EBoarTitleState::Transitioning);
	TestTrue(TEXT("遷移中の連打は無視する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestFalse(TEXT("遷移中は背景ループを始めない"), Flow.RequestBackgroundLoop());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleFlowSkipTest, "REBoarGetch.Spec.TitleFlow.Skip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleFlowSkipTest::RunTest(const FString& Parameters)
{
	FBoarTitleFlow Flow;
	Flow.BeginIntro();

	// スキップの決定と、そのロゴ登場中の連打ではLobbyへ進まない。
	TestTrue(TEXT("イントロ中の決定はスキップ"), Flow.HandleConfirm() == EBoarTitleConfirmResult::SkipIntro);
	TestTrue(TEXT("2回目の決定は無視する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestTrue(TEXT("スキップで背景ループを始める"), Flow.RequestBackgroundLoop());
	TestTrue(TEXT("スキップでロゴを出す"), Flow.RequestLogo());

	// スキップと同じフレームにイントロの終了通知が来ても、背景ループ・ロゴは重複しない。
	TestFalse(TEXT("イントロ終了が重なっても背景ループは1回だけ"), Flow.RequestBackgroundLoop());
	TestFalse(TEXT("イントロ終了が重なってもロゴは1回だけ"), Flow.RequestLogo());

	TestTrue(TEXT("ロゴ登場中の決定は無視する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestFalse(TEXT("ロゴ登場前は入力待ちへ進まない"), Flow.TryEnterWaitingForInput());

	Flow.NotifyLogoEntranceFinished();
	TestTrue(TEXT("ロゴ登場後に入力待ちへ進む"), Flow.TryEnterWaitingForInput());
	TestTrue(TEXT("入力待ちで初めて遷移する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleFlowEdgeTest, "REBoarGetch.Spec.TitleFlow.EdgeCases",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleFlowEdgeTest::RunTest(const FString& Parameters)
{
	{
		// イントロが自然に終わった後、ロゴ登場の途中で押しても、スキップ・遷移のどちらにもしない。
		FBoarTitleFlow Flow;
		Flow.BeginIntro();
		Flow.RequestLogo();
		TestTrue(TEXT("イントロ終了"), Flow.RequestBackgroundLoop());
		TestTrue(TEXT("打ち切る対象が無いので無視する"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	}

	{
		// 遷移先が無効で遷移を取り消したら、入力待ちへ戻って再び押せる（操作不能にしない）。
		FBoarTitleFlow Flow;
		Flow.BeginIntro();
		Flow.RequestBackgroundLoop();
		Flow.RequestLogo();
		Flow.NotifyLogoEntranceFinished();
		Flow.TryEnterWaitingForInput();
		TestTrue(TEXT("遷移を始める"), Flow.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
		Flow.CancelTransition();
		TestTrue(TEXT("入力待ちへ戻る"), Flow.GetState() == EBoarTitleState::WaitingForInput);
		TestTrue(TEXT("再び遷移を始められる"), Flow.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
	}

	{
		// 入力待ち以外での取り消しは状態を変えない。
		FBoarTitleFlow Flow;
		Flow.CancelTransition();
		TestTrue(TEXT("読み込み中のまま"), Flow.GetState() == EBoarTitleState::Loading);
	}

	return true;
}
#endif
