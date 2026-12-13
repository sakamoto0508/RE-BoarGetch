#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Title/BoarTitleFlow.h"

namespace BoarTitleOptionsFlowTests
{
	/** イントロを終え、PRESS STARTで開始入力を待っている状態にする。 */
	void EnterWaitingForInput(FBoarTitleFlow& Flow)
	{
		Flow.BeginIntro();
		Flow.RequestLogo();
		Flow.NotifyLogoEntranceFinished();
		Flow.RequestBackgroundLoop();
		Flow.TryEnterWaitingForInput();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleOptionsOpenTest, "REBoarGetch.Spec.TitleOptions.OpenAndClose",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleOptionsOpenTest::RunTest(const FString& Parameters)
{
	FBoarTitleFlow Flow;
	TestFalse(TEXT("読み込み中は開けない"), Flow.OpenOptions());
	Flow.BeginIntro();
	TestFalse(TEXT("イントロ中は開けない"), Flow.OpenOptions());

	FBoarTitleFlow Waiting;
	BoarTitleOptionsFlowTests::EnterWaitingForInput(Waiting);
	TestFalse(TEXT("開いていないパネルは閉じられない"), Waiting.CloseOptions());
	TestTrue(TEXT("入力待ちで開く"), Waiting.OpenOptions());
	TestFalse(TEXT("連打しても開くのは1回だけ"), Waiting.OpenOptions());
	TestTrue(TEXT("表示中"), Waiting.IsOptionsActive());
	TestTrue(TEXT("表示中の決定ではゲームを開始しない"), Waiting.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestTrue(TEXT("決定を無視しても表示中のまま"), Waiting.GetState() == EBoarTitleState::Options);

	TestTrue(TEXT("閉じると入力待ちへ戻る"), Waiting.CloseOptions());
	TestFalse(TEXT("閉じるのは1回だけ"), Waiting.CloseOptions());
	TestTrue(TEXT("閉じた後はゲームを開始できる"), Waiting.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
	TestFalse(TEXT("遷移開始後は開けない"), Waiting.OpenOptions());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleOptionsResetFlowTest, "REBoarGetch.Spec.TitleOptions.ResetConfirmation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleOptionsResetFlowTest::RunTest(const FString& Parameters)
{
	FBoarTitleFlow Flow;
	BoarTitleOptionsFlowTests::EnterWaitingForInput(Flow);
	TestFalse(TEXT("パネルを開かずに確認へは進めない"), Flow.OpenResetConfirm());
	Flow.OpenOptions();
	TestFalse(TEXT("確認せずに初期化は始められない"), Flow.BeginReset());

	// キャンセルではパネルへ戻り、もう一度確認から始める必要がある。
	TestTrue(TEXT("確認を開く"), Flow.OpenResetConfirm());
	TestFalse(TEXT("確認中はパネルを閉じられない"), Flow.CloseOptions());
	TestTrue(TEXT("確認中の決定ではゲームを開始しない"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestTrue(TEXT("キャンセルでパネルへ戻る"), Flow.CancelResetConfirm());
	TestTrue(TEXT("パネルの表示中"), Flow.GetState() == EBoarTitleState::Options);
	TestFalse(TEXT("キャンセル後は初期化を始められない"), Flow.BeginReset());

	Flow.OpenResetConfirm();
	TestTrue(TEXT("確認後に初期化を始める"), Flow.BeginReset());
	TestFalse(TEXT("連打しても初期化は1回だけ"), Flow.BeginReset());
	TestFalse(TEXT("実行中はキャンセルできない"), Flow.CancelResetConfirm());
	TestTrue(TEXT("実行中の決定ではゲームを開始しない"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestTrue(TEXT("結果へ進む"), Flow.FinishReset());
	TestFalse(TEXT("結果の表示中は初期化を始められない"), Flow.BeginReset());
	TestTrue(TEXT("結果の表示中の決定ではゲームを開始しない"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestTrue(TEXT("結果を閉じるとパネルへ戻る"), Flow.CloseResetResult());
	TestFalse(TEXT("結果を閉じるのは1回だけ"), Flow.CloseResetResult());
	TestTrue(TEXT("パネルを閉じて入力待ちへ戻る"), Flow.CloseOptions());
	TestFalse(TEXT("オプションは表示していない"), Flow.IsOptionsActive());
	return true;
}

#endif
