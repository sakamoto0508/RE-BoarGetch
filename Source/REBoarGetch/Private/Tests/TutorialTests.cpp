#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialSettingsStore.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Player/BoarPlayerController.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Tutorial/BoarTutorialWidget.h"

namespace TutorialTests
{
	constexpr int32 UserIndex = 0;

	/** 専用スロット・一時設定ファイルを使うGameInstance。ユーザーのセーブ・設定には触れず、抜けるときに消す。 */
	struct FTutorialInstance
	{
		UBoarGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		FString Slot = TEXT("REBoarGetch_Tutorial_") + FGuid::NewGuid().ToString();
		FString ConfigPath = FPaths::ConvertRelativePathToFull(
			FPaths::AutomationTransientDir() / TEXT("Tutorial_") + FGuid::NewGuid().ToString() + TEXT(".ini"));
		const FConfigFile EmptyConfig;

		FTutorialInstance()
		{
			// GConfigは読み込み済みでないファイルへの書き込みを無視するため、実際の設定ファイルと同じく先に登録する。
			GConfig->SetFile(ConfigPath, &EmptyConfig);
			Instance = NewObject<UBoarGameInstance>(GEngine);
			Instance->SaveSlotName = Slot;
			Instance->InitializeStandalone();
			// Init はユーザーの設定ファイルを読むだけ。テスト中の書き込み先は一時ファイルへ差し替える。
			Instance->TutorialSettingsConfigFile = ConfigPath;
			Instance->bAutoTutorialEnabled = BoarTutorialSettingsStore::LoadAutoTutorialEnabled(ConfigPath);
			World = Instance->GetWorld();
		}

		~FTutorialInstance()
		{
			UGameplayStatics::DeleteGameInSlot(Slot, UserIndex);
			GConfig->UnloadFile(ConfigPath);
			IFileManager::Get().Delete(*ConfigPath, false, true, true);
			if (World->HasBegunPlay())
				World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		UBoarSaveGame* LoadSlot() const
		{
			return Cast<UBoarSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, UserIndex));
		}

		/** 設定をディスクから読み直す（再起動の代わり）。 */
		void ReloadConfig() const
		{
			GConfig->UnloadFile(ConfigPath);
			GConfig->LoadFile(ConfigPath);
		}
	};

	FBoarTutorialDefinition MakeDefinition(FName Id, int32 Priority = 0,
		EBoarTutorialCompletion Completion = EBoarTutorialCompletion::Confirm, EBoarTutorialScope Scope = EBoarTutorialScope::Anywhere)
	{
		FBoarTutorialDefinition Definition;
		Definition.TutorialId = Id;
		Definition.Message = FText::FromString(TEXT("テスト用の説明"));
		Definition.Priority = Priority;
		Definition.Completion = Completion;
		Definition.Scope = Scope;
		return Definition;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialDefinitionTest, "REBoarGetch.Spec.Tutorial.Definition",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialDefinitionTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FName Id(TEXT("Tutorial.Test.Definition"));

	auto* Catalog = NewObject<UBoarTutorialCatalog>();
	Catalog->Definitions = {MakeDefinition(Id, 3), MakeDefinition(TEXT("Tutorial.Test.Other"))};
	TArray<FText> Errors;
	UBoarTutorialCatalog::CollectDefinitionErrors(Catalog->Definitions, Errors);
	TestTrue(TEXT("正しい定義には誤りが無い"), Errors.IsEmpty());
	const FBoarTutorialDefinition* Found = Catalog->FindDefinition(Id);
	TestTrue(TEXT("IDで定義を引ける"), Found && Found->Priority == 3);
	TestNull(TEXT("空IDは引かない"), Catalog->FindDefinition(NAME_None));
	TestNull(TEXT("無いIDは引かない"), Catalog->FindDefinition(TEXT("Tutorial.Test.Missing")));

	// 空ID・重複ID・文言なしを、それぞれ1件ずつ報告する。時間0の時間経過型は、表示側が本文の長さから時間を決めるので誤りではない。
	FBoarTutorialDefinition NoMessage = MakeDefinition(TEXT("Tutorial.Test.NoMessage"));
	NoMessage.Message = FText::GetEmpty();
	FBoarTutorialDefinition AutoDuration = MakeDefinition(TEXT("Tutorial.Test.AutoDuration"), 0, EBoarTutorialCompletion::Timed);
	Catalog->Definitions = {MakeDefinition(NAME_None), MakeDefinition(Id), MakeDefinition(Id), MakeDefinition(Id), NoMessage, AutoDuration};
	Errors.Reset();
	UBoarTutorialCatalog::CollectDefinitionErrors(Catalog->Definitions, Errors);
	TestEqual(TEXT("空ID・重複（同じIDは1回）・文言なしの3件"), Errors.Num(), 3);
	TestNull(TEXT("重複したIDは、どちらを使うか決められないので引かない"), Catalog->FindDefinition(Id));
	TestFalse(TEXT("文言の無い定義は使わない"), NoMessage.IsUsable());
	TestTrue(TEXT("時間0の時間経過型は本文の長さから時間を決めて使える"), AutoDuration.IsUsable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialSaveTest, "REBoarGetch.Spec.Tutorial.Save",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialSaveTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FName Explained(TEXT("Tutorial.Test.Explained"));
	const FName Practiced(TEXT("Tutorial.Test.Practiced"));
	const FTutorialInstance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;

	int32 Saves = 0;
	Instance->OnProgressChanged.AddLambda([&Saves] { ++Saves; });

	TestFalse(TEXT("空IDは確認済みにしない"), Instance->SaveTutorialAcknowledged(NAME_None));
	TestFalse(TEXT("空IDは完了にしない"), Instance->SaveTutorialCompleted(NAME_None));
	TestEqual(TEXT("空IDでは保存しない"), Saves, 0);

	TestTrue(TEXT("新しい確認済みを保存する"), Instance->SaveTutorialAcknowledged(Explained));
	TestTrue(TEXT("実践完了を保存する"), Instance->SaveTutorialCompleted(Practiced));
	TestEqual(TEXT("それぞれ1回だけ書く"), Saves, 2);
	TestTrue(TEXT("確認済み"), Instance->IsTutorialAcknowledged(Explained));
	TestFalse(TEXT("確認しただけでは実践完了にしない"), Instance->IsTutorialCompleted(Explained));
	TestTrue(TEXT("実践完了"), Instance->IsTutorialCompleted(Practiced));
	TestFalse(TEXT("実践完了しただけでは確認済みにしない"), Instance->IsTutorialAcknowledged(Practiced));

	TestTrue(TEXT("保存済みのIDは成功扱い"), Instance->SaveTutorialAcknowledged(Explained));
	TestTrue(TEXT("保存済みの完了も成功扱い"), Instance->SaveTutorialCompleted(Practiced));
	TestEqual(TEXT("同じIDの重複要求ではディスクへ書かない"), Saves, 2);

	const UBoarSaveGame* Reloaded = Fixture.LoadSlot();
	if (TestNotNull(TEXT("再起動相当：保存済みSlotを読み直す"), Reloaded))
	{
		TestTrue(TEXT("確認済みを復元"), Reloaded->AcknowledgedTutorialIds.Contains(Explained));
		TestTrue(TEXT("実践完了を復元"), Reloaded->CompletedTutorialIds.Contains(Practiced));
		TestFalse(TEXT("確認済みと完了済みを混同しない"), Reloaded->AcknowledgedTutorialIds.Contains(Practiced) || Reloaded->CompletedTutorialIds.Contains(Explained));
	}

	// Stage中のTutorial保存は、挑戦中の未確定の捕獲・コイン・Clearを保存しない（Clear保存だけが確定させる）。
	{
		const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGameMode"), TRAVEL_Absolute);
		Fixture.World->SetGameMode(URL);
		Fixture.World->InitializeActorsForPlay(URL);
		ABoarGameMode* Mode = Fixture.World->GetAuthGameMode<ABoarGameMode>();
		if (!TestNotNull(TEXT("ステージ"), Mode))
			return false;

		const FName StageId(TEXT("TutorialTestStage"));
		const FName UnconfirmedCoin(TEXT("TutorialTestStage_Coin"));
		Mode->StageRunData.StageId = StageId;
		Mode->StageState = EBoarStageState::Playing;
		TestTrue(TEXT("挑戦中にコインを記録"), Mode->RecordSpecialCoin(UnconfirmedCoin));

		const FName DuringStage(TEXT("Tutorial.Test.DuringStage"));
		TestTrue(TEXT("挑戦中でも説明の確認は保存できる"), Instance->SaveTutorialAcknowledged(DuringStage));
		const UBoarSaveGame* Saved = Fixture.LoadSlot();
		TestTrue(TEXT("確認済みは保存される"), Saved && Saved->AcknowledgedTutorialIds.Contains(DuringStage));
		TestTrue(TEXT("未確定のコインは保存されない"), Saved && !Saved->SpecialCoinIds.Contains(UnconfirmedCoin));
		TestTrue(TEXT("未確定のClearは保存されない"), Saved && !Saved->ClearedStageIds.Contains(StageId));
		TestTrue(TEXT("Runの記録は残る（Clear保存の対象のまま）"), Mode->GetStageRunData().SpecialCoinIds.Contains(UnconfirmedCoin));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialSaveFailureTest, "REBoarGetch.Spec.Tutorial.SaveFailure",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialSaveFailureTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	IConsoleVariable* SimulateFailure = IConsoleManager::Get().FindConsoleVariable(TEXT("Boar.Save.SimulateFailure"));
	if (!TestNotNull(TEXT("保存失敗の模擬"), SimulateFailure))
		return false;

	const FTutorialInstance Fixture;
	ON_SCOPE_EXIT { SimulateFailure->Set(0, ECVF_SetByCode); };
	UBoarGameInstance* Instance = Fixture.Instance;
	const FName Explained(TEXT("Tutorial.Test.FailedExplained"));
	const FName Practiced(TEXT("Tutorial.Test.FailedPracticed"));
	const FName StageId(TEXT("TutorialTestStage"));

	AddExpectedError(TEXT("Progress could not be saved"), EAutomationExpectedErrorFlags::Contains, 2);
	AddExpectedMessage(TEXT("[Tutorial]"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2, false);

	SimulateFailure->Set(1, ECVF_SetByCode);
	const UBoarSaveGame* Before = Instance->GetProgress();
	TestFalse(TEXT("保存できなければ失敗を返す"), Instance->SaveTutorialAcknowledged(Explained));
	TestTrue(TEXT("失敗した候補を正本にしない"), Instance->GetProgress() == Before && !Before->AcknowledgedTutorialIds.Contains(Explained));
	TestNull(TEXT("ディスクにも書かない"), Fixture.LoadSlot());
	TestTrue(TEXT("今回のセッションでは確認済みとして扱う（同じ説明を繰り返し出さない）"), Instance->IsTutorialAcknowledged(Explained));
	TestTrue(TEXT("保存待ちとして区別する"), Instance->HasUnsavedTutorialProgress());
	TestFalse(TEXT("保存待ちのIDの再要求は失敗のまま"), Instance->SaveTutorialAcknowledged(Explained));

	// 別の変更（最後に挑戦したStage）の保存が成功したら、保存待ちの確認も一緒に書かれる。
	SimulateFailure->Set(0, ECVF_SetByCode);
	TestTrue(TEXT("別の保存は成功する"), Instance->SaveLastAttemptedStage(StageId));
	TestFalse(TEXT("保存待ちは空になる"), Instance->HasUnsavedTutorialProgress());
	const UBoarSaveGame* Saved = Fixture.LoadSlot();
	TestTrue(TEXT("別の変更と保存待ちの確認がどちらもディスクにある"),
		Saved && Saved->LastAttemptedStageId == StageId && Saved->AcknowledgedTutorialIds.Contains(Explained));

	// 保存待ちの完了を明示的に再試行しても、最新の保存済み進行（別の変更）を上書きしない。
	SimulateFailure->Set(1, ECVF_SetByCode);
	TestFalse(TEXT("完了の保存も失敗を返す"), Instance->SaveTutorialCompleted(Practiced));
	SimulateFailure->Set(0, ECVF_SetByCode);
	TestTrue(TEXT("再試行で保存できる"), Instance->SaveUnsavedTutorialProgress());
	TestTrue(TEXT("保存待ちが無ければ書かずに成功"), Instance->SaveUnsavedTutorialProgress());
	Saved = Fixture.LoadSlot();
	TestTrue(TEXT("再試行は最新の進行を基準にする"), Saved && Saved->LastAttemptedStageId == StageId
		&& Saved->AcknowledgedTutorialIds.Contains(Explained) && Saved->CompletedTutorialIds.Contains(Practiced));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialSettingsTest, "REBoarGetch.Spec.Tutorial.Settings",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialSettingsTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FTutorialInstance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;
	TestTrue(TEXT("初期設定はON"), Instance->IsAutoTutorialEnabled());

	const FName Explained(TEXT("Tutorial.Test.SettingsExplained"));
	TestTrue(TEXT("確認済みを1件保存しておく"), Instance->SaveTutorialAcknowledged(Explained));

	TArray<bool> Notified;
	Instance->OnAutoTutorialEnabledChanged.AddLambda([&Notified](bool bEnabled) { Notified.Add(bEnabled); });
	Instance->SetAutoTutorialEnabled(false);
	Instance->SetAutoTutorialEnabled(false);
	TestEqual(TEXT("変わったときだけ通知する"), Notified, TArray<bool>{false});
	TestFalse(TEXT("OFF"), Instance->IsAutoTutorialEnabled());
	TestEqual(TEXT("OFFにしても確認済みを追加しない"), Instance->GetProgress()->AcknowledgedTutorialIds.Num(), 1);

	Fixture.ReloadConfig();
	TestFalse(TEXT("OFFを設定ファイルから復元する"), BoarTutorialSettingsStore::LoadAutoTutorialEnabled(Fixture.ConfigPath));

	// 進行の初期化は確認済みを消すが、ON/OFFは音量と同じくユーザー設定として残す。
	TestTrue(TEXT("進行の初期化に成功する"), Instance->ResetProgress());
	TestFalse(TEXT("初期化で確認済みを消す"), Instance->IsTutorialAcknowledged(Explained));
	TestFalse(TEXT("初期化でON/OFFは変えない"), Instance->IsAutoTutorialEnabled());
	Fixture.ReloadConfig();
	TestFalse(TEXT("設定ファイルのOFFも残る"), BoarTutorialSettingsStore::LoadAutoTutorialEnabled(Fixture.ConfigPath));

	Instance->SetAutoTutorialEnabled(true);
	TestEqual(TEXT("ONへ戻した通知"), Notified, TArray<bool>{false, true});

	// 手で編集されて読めない値は、説明が出ないまま気付けない事態を避けるためONに戻す。
	FFileHelper::SaveStringToFile(TEXT("[REBoarGetch.Tutorial]\r\nAutoTutorialEnabled=abc\r\n"), *Fixture.ConfigPath);
	Fixture.ReloadConfig();
	TestTrue(TEXT("読めない値はON"), BoarTutorialSettingsStore::LoadAutoTutorialEnabled(Fixture.ConfigPath));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialQueueTest, "REBoarGetch.Spec.Tutorial.Queue",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialQueueTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FName Low(TEXT("Tutorial.Test.Low"));
	const FName High(TEXT("Tutorial.Test.High"));
	const FName LowLater(TEXT("Tutorial.Test.LowLater"));
	const FName Conditional(TEXT("Tutorial.Test.Conditional"));
	const FName Practice(TEXT("Tutorial.Test.Practice"));
	const FName StageOnly(TEXT("Tutorial.Test.StageOnly"));
	const FName FacilityOnly(TEXT("Tutorial.Test.FacilityOnly"));
	const FName Unknown(TEXT("Tutorial.Test.Unknown"));
	constexpr int32 HighPriority = 10;

	const FTutorialInstance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;
	auto* Catalog = NewObject<UBoarTutorialCatalog>();
	Catalog->Definitions = {
		MakeDefinition(Low), MakeDefinition(High, HighPriority), MakeDefinition(LowLater), MakeDefinition(Conditional),
		MakeDefinition(Practice, 0, EBoarTutorialCompletion::Practice),
		MakeDefinition(StageOnly, 0, EBoarTutorialCompletion::Confirm, EBoarTutorialScope::Stage),
		MakeDefinition(FacilityOnly, 0, EBoarTutorialCompletion::Confirm, EBoarTutorialScope::Facility)};

	AActor* Owner = Fixture.World->SpawnActor<AActor>();
	auto* Tutorial = NewObject<UBoarTutorialComponent>(Owner);
	Tutorial->Catalog = Catalog;
	Tutorial->RegisterComponent();
	Tutorial->BeginPlay();

	TArray<FName> Shown;
	int32 ShownHandle = 0;
	TArray<TPair<FName, EBoarTutorialEndReason>> Ended;
	Tutorial->OnPresentationEnded.AddLambda([&Ended](FName Id, int32, EBoarTutorialEndReason Reason) { Ended.Add({Id, Reason}); });

	// 表示側が未接続：受け付けて表示待ちに残すだけで、表示も確認済みもしない（何も止めない）。
	TestTrue(TEXT("未確認の有効な要求を受け付ける"), Tutorial->RequestTutorial(Low));
	TestTrue(TEXT("表示側が無ければ表示を始めない"), Tutorial->GetActiveTutorialId().IsNone());
	TestFalse(TEXT("同じIDの多重要求は受け付けない"), Tutorial->RequestTutorial(Low));
	TestFalse(TEXT("定義の無いIDは受け付けない"), Tutorial->RequestTutorial(Unknown));
	TestFalse(TEXT("空IDは受け付けない"), Tutorial->RequestTutorial(NAME_None));
	TestFalse(TEXT("Stage進行の無いWorldではStageの説明を受け付けない"), Tutorial->RequestTutorial(StageOnly));
	TestTrue(TEXT("施設の説明は受け付ける"), Tutorial->RequestTutorial(FacilityOnly));
	TestTrue(TEXT("後から来た低優先"), Tutorial->RequestTutorial(LowLater));
	TestTrue(TEXT("高優先"), Tutorial->RequestTutorial(High));
	TestEqual(TEXT("優先度順、同じ優先度は受付順"), Tutorial->GetQueuedTutorialIds(), TArray<FName>{High, Low, FacilityOnly, LowLater});
	TestFalse(TEXT("表示しただけでは確認済みにしない（未表示）"), Instance->IsTutorialAcknowledged(Low));

	// 表示側を接続：主要な説明は1件だけ表示する。
	Tutorial->OnPresentationRequested.AddLambda([&Shown, &ShownHandle](const FBoarTutorialDefinition& Definition, int32 Handle)
	{
		Shown.Add(Definition.TutorialId);
		ShownHandle = Handle;
	});
	Tutorial->PresentNext();
	TestEqual(TEXT("高優先から表示"), Tutorial->GetActiveTutorialId(), High);
	TestEqual(TEXT("同時に表示するのは1件"), Shown.Num(), 1);
	TestFalse(TEXT("表示中と同じIDは受け付けない"), Tutorial->RequestTutorial(High));
	TestFalse(TEXT("表示を要求しただけでは確認済みにしない"), Instance->IsTutorialAcknowledged(High));

	const int32 HighHandle = ShownHandle;
	TestFalse(TEXT("違うHandleの終了は受け付けない"), Tutorial->NotifyPresentationFinished(HighHandle + 1));
	TestTrue(TEXT("正常終了"), Tutorial->NotifyPresentationFinished(HighHandle));
	TestTrue(TEXT("正常終了で確認済み"), Instance->IsTutorialAcknowledged(High));
	TestFalse(TEXT("同じ終了の重複通知は受け付けない"), Tutorial->NotifyPresentationFinished(HighHandle));
	TestEqual(TEXT("次の同優先の先着を表示"), Tutorial->GetActiveTutorialId(), Low);
	TestFalse(TEXT("確認済みの要求は受け付けない"), Tutorial->RequestTutorial(High));

	// 中断は確認済みにしない。戻さなければ表示待ちにも残らない。
	TestTrue(TEXT("表示側の中断"), Tutorial->NotifyPresentationInterrupted(ShownHandle, false));
	TestFalse(TEXT("中断は確認済みにしない"), Instance->IsTutorialAcknowledged(Low));
	TestTrue(TEXT("中断の理由を通知"), Ended.Num() == 2 && Ended[1].Key == Low && Ended[1].Value == EBoarTutorialEndReason::Interrupted);
	TestTrue(TEXT("中断後は表示側の再開まで次を出さない"), Tutorial->GetActiveTutorialId().IsNone());
	TestTrue(TEXT("中断した説明は改めて要求できる"), Tutorial->RequestTutorial(Low));
	TestEqual(TEXT("受付順は新しい要求として最後"), Tutorial->GetActiveTutorialId(), FacilityOnly);

	// 戻す中断では、元の受付順のまま表示待ちへ戻る。
	TestTrue(TEXT("戻す中断"), Tutorial->NotifyPresentationInterrupted(ShownHandle, true));
	TestEqual(TEXT("元の受付順で表示待ちへ戻る"), Tutorial->GetQueuedTutorialIds(), TArray<FName>{FacilityOnly, LowLater, Low});
	Tutorial->PresentNext();
	TestEqual(TEXT("再開で戻した説明から表示"), Tutorial->GetActiveTutorialId(), FacilityOnly);

	// 表示待ちの間に条件を失った要求は、表示の直前に破棄する。
	bool bStillValid = true;
	TestTrue(TEXT("条件付きの要求"), Tutorial->RequestTutorial(Conditional, FBoarTutorialCondition::CreateLambda([&bStillValid] { return bStillValid; })));
	bStillValid = false;
	Tutorial->CancelTutorial(LowLater);
	Tutorial->CancelTutorial(Low);
	TestTrue(TEXT("表示中の説明を閉じる"), Tutorial->NotifyPresentationFinished(ShownHandle));
	TestTrue(TEXT("条件を失った要求は表示しない"), Tutorial->GetActiveTutorialId().IsNone() && !Shown.Contains(Conditional));
	TestTrue(TEXT("表示待ちに残さない"), Tutorial->GetQueuedTutorialIds().IsEmpty());

	// 実践項目：閉じただけでは完了にせず、成功通知で完了する。
	TestTrue(TEXT("実践の説明"), Tutorial->RequestTutorial(Practice));
	TestTrue(TEXT("実践の説明を閉じる"), Tutorial->NotifyPresentationFinished(ShownHandle));
	TestFalse(TEXT("閉じただけでは実践完了にしない"), Instance->IsTutorialCompleted(Practice));
	TestFalse(TEXT("実践型は確認済みも記録しない"), Instance->IsTutorialAcknowledged(Practice));
	TestTrue(TEXT("未完了なので改めて要求できる"), Tutorial->RequestTutorial(Practice));
	TestTrue(TEXT("成功通知で完了を保存"), Tutorial->ReportPracticeCompleted(Practice));
	TestTrue(TEXT("実践完了"), Instance->IsTutorialCompleted(Practice));
	TestTrue(TEXT("表示中の実践説明は完了で閉じる"), Tutorial->GetActiveTutorialId().IsNone()
		&& Ended.Last().Key == Practice && Ended.Last().Value == EBoarTutorialEndReason::PracticeCompleted);
	TestFalse(TEXT("完了した実践の説明は受け付けない"), Tutorial->RequestTutorial(Practice));

	// OFF：表示中・表示待ちを解除し、確認済みにしない。ONへ戻しても過去の表示待ちは再生しない。
	TestTrue(TEXT("OFF前の表示"), Tutorial->RequestTutorial(LowLater));
	TestTrue(TEXT("OFF前の表示待ち"), Tutorial->RequestTutorial(Low));
	Instance->SetAutoTutorialEnabled(false);
	TestTrue(TEXT("OFFで表示中を解除"), Tutorial->GetActiveTutorialId().IsNone()
		&& Ended.Last().Key == LowLater && Ended.Last().Value == EBoarTutorialEndReason::Disabled);
	TestTrue(TEXT("OFFで表示待ちを解除"), Tutorial->GetQueuedTutorialIds().IsEmpty());
	TestFalse(TEXT("OFFで確認済みにしない"), Instance->IsTutorialAcknowledged(LowLater) || Instance->IsTutorialAcknowledged(Low));
	TestFalse(TEXT("OFF中は要求を受け付けない"), Tutorial->RequestTutorial(Low));
	const FName OffPractice(TEXT("Tutorial.Test.OffPractice"));
	TestTrue(TEXT("OFFでも実践の成功は記録する"), Tutorial->ReportPracticeCompleted(OffPractice) && Instance->IsTutorialCompleted(OffPractice));
	const int32 ShownBeforeOn = Shown.Num();
	Instance->SetAutoTutorialEnabled(true);
	TestEqual(TEXT("ONへ戻しても過去の表示待ちを再生しない"), Shown.Num(), ShownBeforeOn);
	TestTrue(TEXT("ONへ戻すと未確認の説明を受け付ける"), Tutorial->RequestTutorial(Low));
	TestFalse(TEXT("確認済みはONへ戻しても受け付けない"), Tutorial->RequestTutorial(High));

	// Level遷移（Componentの終了）：表示待ち・表示中を残さず、確認済みにしない。購読も外す。
	TestTrue(TEXT("遷移前の表示待ち"), Tutorial->RequestTutorial(LowLater));
	Tutorial->EndPlay(EEndPlayReason::RemovedFromWorld);
	TestTrue(TEXT("Level遷移で表示中を解除"), Tutorial->GetActiveTutorialId().IsNone()
		&& Ended.Last().Key == Low && Ended.Last().Value == EBoarTutorialEndReason::LevelEnding);
	TestTrue(TEXT("Level遷移で表示待ちを破棄"), Tutorial->GetQueuedTutorialIds().IsEmpty());
	TestFalse(TEXT("Level遷移で確認済みにしない"), Instance->IsTutorialAcknowledged(Low) || Instance->IsTutorialAcknowledged(LowLater));
	const int32 EndedBeforeOff = Ended.Num();
	Instance->SetAutoTutorialEnabled(false);
	TestEqual(TEXT("終了したComponentへ設定の通知を届けない"), Ended.Num(), EndedBeforeOff);
	Instance->SetAutoTutorialEnabled(true);

	// Stageの説明はStage進行中だけ。Clear・GameOverの確定後は受け付けず、表示待ちからも外す。
	{
		const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGameMode"), TRAVEL_Absolute);
		Fixture.World->SetGameMode(URL);
		Fixture.World->InitializeActorsForPlay(URL);
		ABoarGameMode* Mode = Fixture.World->GetAuthGameMode<ABoarGameMode>();
		if (!TestNotNull(TEXT("ステージ"), Mode))
			return false;

		auto* StageTutorial = NewObject<UBoarTutorialComponent>(Owner);
		StageTutorial->Catalog = Catalog;
		StageTutorial->RegisterComponent();
		StageTutorial->BeginPlay();
		Mode->StageState = EBoarStageState::Playing;
		TestFalse(TEXT("Stageでは施設の説明を受け付けない"), StageTutorial->RequestTutorial(FacilityOnly));
		TestTrue(TEXT("Stage進行中はStageの説明を受け付ける"), StageTutorial->RequestTutorial(StageOnly));
		Mode->StageState = EBoarStageState::Cleared;
		StageTutorial->RevalidateRequests();
		TestTrue(TEXT("Clear確定後は表示待ちに残さない"), StageTutorial->GetQueuedTutorialIds().IsEmpty());
		TestFalse(TEXT("Clear確定後は受け付けない"), StageTutorial->RequestTutorial(StageOnly));
		StageTutorial->EndPlay(EEndPlayReason::RemovedFromWorld);
	}

	return true;
}


namespace TutorialTests
{
	/** Tutorial表示の検証用の世界：Stage進行の無いGameModeと、Pawnを持つローカルのPlayerController。 */
	struct FPresenterWorld
	{
		ABoarPlayerController* PC = nullptr;
		UBoarUIFlowComponent* Flow = nullptr;
		UBoarTutorialComponent* Tutorial = nullptr;
		UBoarTutorialPresenterComponent* Presenter = nullptr;

		explicit FPresenterWorld(UWorld* World)
		{
			const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			PC = World->SpawnActor<ABoarPlayerController>();
			ACharacter* Pawn = World->SpawnActor<ACharacter>();
			if (!PC || !Pawn)
				return;
			// 停止はPlayerStateを停止者として記録するため、通常のログインと同じく用意する。
			PC->InitPlayerState();
			PC->SetAsLocalPlayerController();
			PC->SetPawn(Pawn);
			Flow = PC->GetUIFlow();
			Tutorial = PC->Tutorial;
			Presenter = PC->TutorialPresenter;
		}

		bool IsValid() const { return PC && Flow && Tutorial && Presenter && PC->PlayerState; }
		bool IsPaused() const { return UGameplayStatics::IsGamePaused(PC); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialPauseTest, "REBoarGetch.Spec.Tutorial.Pause",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialPauseTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FTutorialInstance Fixture;
	const FPresenterWorld Scene(Fixture.World);
	if (!TestTrue(TEXT("検証用のController"), Scene.IsValid()))
		return false;
	UBoarUIFlowComponent* Flow = Scene.Flow;
	ABoarPlayerController* PC = Scene.PC;
	ON_SCOPE_EXIT { if (UGameplayStatics::IsGamePaused(PC)) PC->SetPause(false); };

	// Tutorial → 通常Pause の順に重ね、Tutorialを先に外しても止まったまま（引継ぎで再開の隙間が無い）。
	TestTrue(TEXT("Tutorialの停止を取得"), Flow->AcquirePause(EBoarPauseReason::Tutorial));
	TestTrue(TEXT("Worldが止まる"), Scene.IsPaused());
	TestTrue(TEXT("Pause Menuの停止を重ねて取得"), Flow->AcquirePause(EBoarPauseReason::PauseMenu));
	TestTrue(TEXT("Tutorialの停止だけを解放"), Flow->ReleasePause(EBoarPauseReason::Tutorial, false));
	TestTrue(TEXT("Pause Menuの理由が残る間は止まったまま"), Scene.IsPaused());
	TestFalse(TEXT("解放した理由は持たない"), Flow->HoldsPause(EBoarPauseReason::Tutorial));
	TestTrue(TEXT("最後の理由を解放"), Flow->ReleasePause(EBoarPauseReason::PauseMenu, true));
	TestFalse(TEXT("理由が無くなって再開"), Scene.IsPaused());

	// 逆の順序（通常Pause → Tutorial）でも、相手の理由を外さない。
	Flow->AcquirePause(EBoarPauseReason::PauseMenu);
	Flow->AcquirePause(EBoarPauseReason::Tutorial);
	Flow->ReleasePause(EBoarPauseReason::PauseMenu, true);
	TestTrue(TEXT("Tutorialが残る間は止まったまま"), Scene.IsPaused());
	Flow->ReleasePause(EBoarPauseReason::Tutorial, false);
	TestFalse(TEXT("両方解放して再開"), Scene.IsPaused());

	TestTrue(TEXT("持っていない理由の解放は何もしない"), Flow->ReleasePause(EBoarPauseReason::Tutorial, false));
	TestFalse(TEXT("止めていないWorldを動かさない（止まらない）"), Scene.IsPaused());

	// UIFlowの外で止められている（Editorの一時停止など）間は取得せず、その停止も解除しない。
	if (!TestTrue(TEXT("外部の停止"), PC->SetPause(true)))
		return false;
	TestFalse(TEXT("外部の停止の上には重ねない"), Flow->AcquirePause(EBoarPauseReason::Tutorial));
	Flow->ReleasePause(EBoarPauseReason::Tutorial, false);
	TestTrue(TEXT("取得していない停止は解除しない"), Scene.IsPaused());
	TestFalse(TEXT("外部停止中は停止型の説明を始めない"),
		Flow->BeginTutorialPresentation(NewObject<UBoarTutorialWidget>(PC), true, nullptr));
	TestFalse(TEXT("始めなかった説明は保持しない"), Flow->TutorialWidget != nullptr);
	PC->SetPause(false);

	// 停止型の説明：Gameplay入力を止め、閉じたら自分の理由だけを戻す。
	auto* Widget = NewObject<UBoarTutorialWidget>(PC);
	auto* Other = NewObject<UBoarTutorialWidget>(PC);
	TestTrue(TEXT("停止型の説明を開始"), Flow->BeginTutorialPresentation(Widget, true, nullptr));
	TestTrue(TEXT("停止中"), Scene.IsPaused() && Flow->IsTutorialPausing());
	TestTrue(TEXT("Gameplay入力を止める"), Flow->BlocksGameplayInput());
	TestFalse(TEXT("主要な説明は同時に1件"), Flow->BeginTutorialPresentation(Other, false, nullptr));
	Flow->EndTutorialPresentation(Other);
	TestTrue(TEXT("別の説明の終了では解放しない"), Scene.IsPaused());
	Flow->EndTutorialPresentation(Widget);
	TestFalse(TEXT("閉じたら再開"), Scene.IsPaused() || Flow->IsTutorialPausing());
	TestFalse(TEXT("入力の停止も戻す"), Flow->BlocksGameplayInput());
	Flow->EndTutorialPresentation(Widget);
	TestFalse(TEXT("二重の終了は何もしない"), Scene.IsPaused());

	// 非停止型：Worldも入力も止めない。
	TestTrue(TEXT("非停止型の説明を開始"), Flow->BeginTutorialPresentation(Widget, false, nullptr));
	TestFalse(TEXT("止めない"), Scene.IsPaused() || Flow->BlocksGameplayInput());
	Flow->EndTutorialPresentation(Widget);

	// 通常Pauseを取得中の停止型の説明：説明を閉じてもPauseは続く。
	Flow->AcquirePause(EBoarPauseReason::PauseMenu);
	TestTrue(TEXT("Pause中にも停止理由を重ねられる"), Flow->BeginTutorialPresentation(Widget, true, nullptr));
	Flow->EndTutorialPresentation(Widget);
	TestTrue(TEXT("説明を閉じても通常Pauseは解除しない"), Scene.IsPaused() && Flow->HoldsPause(EBoarPauseReason::PauseMenu));
	Flow->ReleasePause(EBoarPauseReason::PauseMenu, true);

	// Level終了：表示側が片付ける前でも停止理由を残さない。
	Flow->BeginTutorialPresentation(Widget, true, nullptr);
	Flow->Shutdown();
	TestFalse(TEXT("Shutdownで停止型の説明を解放"), Scene.IsPaused() || Flow->IsTutorialPausing());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialPresenterTest, "REBoarGetch.Spec.Tutorial.Presenter",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialPresenterTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FTutorialInstance Fixture;
	const FPresenterWorld Scene(Fixture.World);
	if (!TestTrue(TEXT("検証用のController"), Scene.IsValid()))
		return false;
	UBoarGameInstance* Instance = Fixture.Instance;
	UBoarTutorialComponent* Tutorial = Scene.Tutorial;
	UBoarTutorialPresenterComponent* Presenter = Scene.Presenter;
	UBoarUIFlowComponent* Flow = Scene.Flow;
	ON_SCOPE_EXIT { Presenter->Shutdown(); if (Scene.IsPaused()) Scene.PC->SetPause(false); };

	const FName Stop(TEXT("Tutorial.Test.Stop"));
	const FName Continue(TEXT("Tutorial.Test.Continue"));
	const FName Timed(TEXT("Tutorial.Test.Timed"));
	const FName Focus(TEXT("Tutorial.Test.Focus"));
	const FName Target(TEXT("Test.Target"));
	FBoarTutorialDefinition StopDef = MakeDefinition(Stop, 5);
	StopDef.bPausesGameplay = true;
	// 非停止型は閉じる入力を持たない：時間経過（時間0＝本文の長さから）で閉じる。
	FBoarTutorialDefinition ContinueDef = MakeDefinition(Continue, 0, EBoarTutorialCompletion::Timed);
	const FName Practice(TEXT("Tutorial.Test.Practice"));
	FBoarTutorialDefinition PracticeDef = MakeDefinition(Practice, 0, EBoarTutorialCompletion::Practice);
	PracticeDef.Presentation = EBoarTutorialPresentation::ControlGuide;
	PracticeDef.DisplayDuration = 2.f;
	const FName Label(TEXT("Tutorial.Test.Label"));
	FBoarTutorialDefinition LabelDef = MakeDefinition(Label);
	LabelDef.bPausesGameplay = true;
	FBoarTutorialDefinition TimedDef = MakeDefinition(Timed, 0, EBoarTutorialCompletion::Timed);
	TimedDef.bPausesGameplay = true;
	TimedDef.DisplayDuration = 1.f;
	FBoarTutorialDefinition FocusDef = MakeDefinition(Focus, 0, EBoarTutorialCompletion::Practice);
	FocusDef.Presentation = EBoarTutorialPresentation::MenuFocus;
	FocusDef.FocusTargetId = Target;

	auto* Catalog = NewObject<UBoarTutorialCatalog>();
	Catalog->Definitions = {StopDef, ContinueDef, TimedDef, FocusDef, PracticeDef, LabelDef};
	Tutorial->Catalog = Catalog;
	Tutorial->BeginPlay();
	Presenter->bCreateWidgetWithoutViewport = true;
	Presenter->ConfirmAcceptDelay = 0.3f;

	// 表示Widgetが無い間は出さず、止めず、要求は表示待ちに残す（作れないWidgetで止めたままにしない）。
	Presenter->WidgetClass = nullptr;
	Presenter->BeginPlay();
	TestTrue(TEXT("受付"), Tutorial->RequestTutorial(Stop));
	TestFalse(TEXT("Widgetが無ければ表示しない"), Presenter->IsPresenting());
	TestFalse(TEXT("止めない"), Scene.IsPaused());
	TestEqual(TEXT("表示待ちに残る"), Tutorial->GetQueuedTutorialIds(), TArray<FName>{Stop});

	// 停止型の確認入力：表示直後と連打は受け付けず、1回だけ確認済みにする。
	Presenter->WidgetClass = UBoarTutorialWidget::StaticClass();
	Tutorial->PresentNext();
	if (!TestTrue(TEXT("停止型を表示"), Presenter->IsPresenting() && Presenter->GetActiveWidget()))
		return false;
	TestTrue(TEXT("停止型は止める"), Scene.IsPaused() && Flow->IsTutorialPausing());
	TestTrue(TEXT("停止型は画面のどこを左クリックしても閉じられる"), Presenter->GetActiveWidget()->GetVisibility() == ESlateVisibility::Visible);
	Presenter->ConfirmActive();
	TestTrue(TEXT("表示直後の確認（前の画面の押しっぱなし）は受け付けない"), Presenter->IsPresenting());
	Presenter->TickPresentation(0.31f);
	TestTrue(TEXT("停止中でも実時間で経過する"), Presenter->ShownElapsed >= 0.3f);

	// 終了通知の中で次の要求を出しても、新しい表示を閉じない。
	bool bRequestedInEnd = false;
	const FDelegateHandle EndHandle = Tutorial->OnPresentationEnded.AddLambda([&](FName Id, int32, EBoarTutorialEndReason)
	{
		if (Id == Stop && !bRequestedInEnd)
			bRequestedInEnd = Tutorial->RequestTutorial(Continue);
	});
	Presenter->ConfirmActive();
	Presenter->ConfirmActive();
	Tutorial->OnPresentationEnded.Remove(EndHandle);
	TestTrue(TEXT("確認で確認済み"), Instance->IsTutorialAcknowledged(Stop));
	TestTrue(TEXT("終了通知の中の要求を受け付けた"), bRequestedInEnd);
	TestEqual(TEXT("次の説明を表示（古い終了で閉じない）"), Tutorial->GetActiveTutorialId(), Continue);
	TestTrue(TEXT("次の説明のWidgetがある"), Presenter->GetActiveWidget() != nullptr);
	TestFalse(TEXT("非停止型なので再開している（自分の停止理由を解放）"), Scene.IsPaused() || Flow->HoldsPause(EBoarPauseReason::Tutorial));
	TestFalse(TEXT("非停止型はGameplay入力を止めない"), Flow->BlocksGameplayInput());
	TestTrue(TEXT("非停止型はクリックをGameplayへ通す（左クリックはガジェット使用のまま）"), Presenter->GetActiveWidget()->GetVisibility() == ESlateVisibility::SelfHitTestInvisible);
	TestFalse(TEXT("非停止型は閉じる入力を持たない（確認入力のMapping Contextを追加しない）"), UBoarTutorialPresenterComponent::IsConfirmable(ContinueDef));
	TestTrue(TEXT("非停止型には閉じる操作を表示しない"), Presenter->GetActiveWidget()->GetConfirmLabel().IsEmpty());
	Presenter->TickPresentation(0.5f);
	Presenter->ConfirmActive();
	TestEqual(TEXT("非停止型は確認入力では閉じない"), Tutorial->GetActiveTutorialId(), Continue);
	TestEqual(TEXT("時間0の時間経過型は本文の長さから時間を決める"), Presenter->GetAutoCloseSeconds(ContinueDef), Presenter->GetReadingSeconds(ContinueDef.Message));

	// 通常Pauseが開いたら非停止型の説明は中断し、確認済みにせず表示待ちへ戻す。
	Flow->AcquirePause(EBoarPauseReason::PauseMenu);
	Presenter->HandleMenuStateChanged();
	TestFalse(TEXT("Pause中は非停止型を続けない"), Presenter->IsPresenting());
	TestFalse(TEXT("中断は確認済みにしない"), Instance->IsTutorialAcknowledged(Continue));
	TestEqual(TEXT("表示待ちへ戻る"), Tutorial->GetQueuedTutorialIds(), TArray<FName>{Continue});
	Flow->ReleasePause(EBoarPauseReason::PauseMenu, true);
	Presenter->HandleMenuStateChanged();
	TestEqual(TEXT("Pauseを閉じたら再表示"), Tutorial->GetActiveTutorialId(), Continue);

	// OFF：表示中を中断し、表示待ちを捨て、確認済みを増やさない。
	Instance->SetAutoTutorialEnabled(false);
	TestFalse(TEXT("OFFで表示を閉じる"), Presenter->IsPresenting() || Presenter->GetActiveWidget());
	TestFalse(TEXT("OFFは確認済みにしない"), Instance->IsTutorialAcknowledged(Continue));
	TestTrue(TEXT("表示待ちを捨てる"), Tutorial->GetQueuedTutorialIds().IsEmpty());
	TestFalse(TEXT("OFFでも止めたままにしない"), Scene.IsPaused());
	Instance->SetAutoTutorialEnabled(true);
	TestFalse(TEXT("ONで古い表示待ちを戻さない"), Presenter->IsPresenting());

	// 非停止型の時間経過型：本文の長さから決めた時間を表示し終えたら確認済み。
	TestTrue(TEXT("非停止型の時間経過型を受付"), Tutorial->RequestTutorial(Continue));
	Presenter->TickPresentation(Presenter->GetReadingSeconds(ContinueDef.Message) + 0.1f);
	TestTrue(TEXT("表示し終えて確認済み"), Instance->IsTutorialAcknowledged(Continue));
	TestFalse(TEXT("閉じる"), Presenter->IsPresenting());

	// 非停止型の実践型：実践の成功までは閉じず、設定した時間で下げても実践完了にしない（表示待ちにも戻さない）。
	TestTrue(TEXT("実践型を受付"), Tutorial->RequestTutorial(Practice));
	TestFalse(TEXT("実践型は止めない"), Scene.IsPaused());
	Presenter->ConfirmActive();
	Presenter->TickPresentation(1.f);
	TestEqual(TEXT("確認入力・時間不足では下げない"), Tutorial->GetActiveTutorialId(), Practice);
	Presenter->TickPresentation(1.1f);
	TestFalse(TEXT("時間で下げる"), Presenter->IsPresenting());
	TestFalse(TEXT("時間で下げても実践完了にしない"), Instance->IsTutorialCompleted(Practice));
	TestFalse(TEXT("時間で下げても確認済みにしない"), Instance->IsTutorialAcknowledged(Practice));
	TestTrue(TEXT("表示待ちへ戻さない"), Tutorial->GetQueuedTutorialIds().IsEmpty());
	TestTrue(TEXT("実践型を再び受付"), Tutorial->RequestTutorial(Practice));
	TestTrue(TEXT("実践の成功で完了"), Tutorial->ReportPracticeCompleted(Practice));
	TestTrue(TEXT("実践完了を保存"), Instance->IsTutorialCompleted(Practice));

	// 停止型の確認型：入力機器の切替で、表示中の閉じる操作の表記を差し替える（ゲームパッドは○、キーボード・マウス操作は左クリック）。
	TestTrue(TEXT("停止型を受付"), Tutorial->RequestTutorial(Label));
	TestTrue(TEXT("停止型は閉じる入力を持つ"), UBoarTutorialPresenterComponent::IsConfirmable(LabelDef));
	Scene.PC->NotifyInputDevice(true);
	const FString PadLabel = Presenter->GetActiveWidget()->GetConfirmLabel().ToString();
	Scene.PC->NotifyInputDevice(false);
	const FString KeyLabel = Presenter->GetActiveWidget()->GetConfirmLabel().ToString();
	TestEqual(TEXT("ゲームパッドは○"), PadLabel, FString(TEXT("○")));
	TestEqual(TEXT("キーボード・マウス操作は左クリック"), KeyLabel, FString(TEXT("左クリック")));
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("停止型は確認入力で確認済み"), Instance->IsTutorialAcknowledged(Label));
	TestFalse(TEXT("閉じたら再開"), Scene.IsPaused() || Flow->HoldsPause(EBoarPauseReason::Tutorial));

	// 本文の長さから決める表示時間は、Editorの最短・最長の間に収まる。
	TestEqual(TEXT("短い文は最短"), Presenter->GetReadingSeconds(FText::FromString(TEXT("短い"))), Presenter->ReadingMinSeconds);
	TestEqual(TEXT("長い文は最長"), Presenter->GetReadingSeconds(FText::FromString(FString::ChrN(400, TEXT('あ')))), Presenter->ReadingMaxSeconds);

	// 時間経過型（停止型）：Worldが止まっていても実時間で表示し終え、途中の中断は確認済みにしない。
	TestTrue(TEXT("時間経過型を受付"), Tutorial->RequestTutorial(Timed));
	TestTrue(TEXT("時間経過型は止める"), Scene.IsPaused());
	Presenter->ConfirmActive();
	Presenter->TickPresentation(0.5f);
	TestTrue(TEXT("確認入力・時間不足では閉じない"), Presenter->IsPresenting());
	Presenter->TickPresentation(0.6f);
	TestTrue(TEXT("表示し終えて確認済み"), Instance->IsTutorialAcknowledged(Timed));
	TestFalse(TEXT("閉じたら再開"), Scene.IsPaused());

	// Menu強調：対象が無い間は表示待ち、閉じても完了にせず、実践成功の通知で完了。
	TestTrue(TEXT("Menu強調を受付"), Tutorial->RequestTutorial(Focus));
	TestFalse(TEXT("対象が無ければ出さない"), Presenter->IsPresenting());
	auto* TargetWidget = NewObject<UBoarTutorialWidget>(Scene.PC);
	Presenter->RegisterFocusTarget(Target, TargetWidget);
	TestEqual(TEXT("対象が登録されたら表示"), Tutorial->GetActiveTutorialId(), Focus);
	TestFalse(TEXT("Menu強調は自分では止めない"), Scene.IsPaused());
	Presenter->TickPresentation(0.5f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("確認入力では閉じない"), Presenter->IsPresenting());
	Presenter->UnregisterFocusTarget(Target, TargetWidget);
	TestFalse(TEXT("対象が消えたら中断"), Presenter->IsPresenting());
	TestFalse(TEXT("中断は完了にしない"), Instance->IsTutorialCompleted(Focus));
	Presenter->RegisterFocusTarget(Target, TargetWidget);
	TestEqual(TEXT("対象が戻れば再表示"), Tutorial->GetActiveTutorialId(), Focus);
	TestTrue(TEXT("実践成功の通知"), Tutorial->ReportPracticeCompleted(Focus));
	TestTrue(TEXT("実践完了を保存"), Instance->IsTutorialCompleted(Focus));
	TestFalse(TEXT("強調を閉じる"), Presenter->IsPresenting());

	// 十分に見せた時間経過型は、中断の時点では確認済みにせず、Levelを出るときに確認済みにする。一瞬だけの表示は含めない。
	const FName Seen(TEXT("Tutorial.Test.Seen"));
	const FName Glimpse(TEXT("Tutorial.Test.Glimpse"));
	Catalog->Definitions.Add(MakeDefinition(Seen, 0, EBoarTutorialCompletion::Timed));
	Catalog->Definitions.Add(MakeDefinition(Glimpse, 0, EBoarTutorialCompletion::Timed));
	for (const TPair<FName, float>& Shown : {TPair<FName, float>(Seen, Presenter->LeaveAcknowledgeSeconds + 0.1f), TPair<FName, float>(Glimpse, 0.5f)})
	{
		TestTrue(TEXT("途中で中断する説明を受付"), Tutorial->RequestTutorial(Shown.Key));
		Presenter->TickPresentation(Shown.Value);
		TestEqual(TEXT("まだ表示中"), Tutorial->GetActiveTutorialId(), Shown.Key);
		Flow->AcquirePause(EBoarPauseReason::PauseMenu);
		Presenter->HandleMenuStateChanged();
		TestFalse(TEXT("中断した時点では確認済みにしない"), Instance->IsTutorialAcknowledged(Shown.Key));
		Tutorial->CancelAll(EBoarTutorialEndReason::Interrupted);
		Flow->ReleasePause(EBoarPauseReason::PauseMenu, true);
		Presenter->HandleMenuStateChanged();
	}

	// Level終了：表示中の停止型を中断として返し、停止を残さない。
	const FName Late(TEXT("Tutorial.Test.Late"));
	FBoarTutorialDefinition LateDef = MakeDefinition(Late);
	LateDef.bPausesGameplay = true;
	Catalog->Definitions.Add(LateDef);
	TestTrue(TEXT("停止型を受付"), Tutorial->RequestTutorial(Late));
	TestTrue(TEXT("停止中"), Scene.IsPaused());
	Presenter->Shutdown();
	TestFalse(TEXT("Shutdownで再開"), Scene.IsPaused() || Flow->IsTutorialPausing());
	TestFalse(TEXT("Shutdownは確認済みにしない"), Instance->IsTutorialAcknowledged(Late));
	TestTrue(TEXT("十分に見せた説明は、Levelを出るときに確認済み"), Instance->IsTutorialAcknowledged(Seen));
	TestFalse(TEXT("一瞬だけの表示は確認済みにしない"), Instance->IsTutorialAcknowledged(Glimpse));
	TestFalse(TEXT("Shutdown後は表示しない"), Presenter->IsPresenting() || Presenter->TickerHandle.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarInputDisplayTest, "REBoarGetch.Spec.Tutorial.InputDisplay",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarInputDisplayTest::RunTest(const FString& Parameters)
{
	auto* Gadget = NewObject<UInputAction>();
	auto* Modifier = NewObject<UInputAction>();
	auto* Unmapped = NewObject<UInputAction>();
	auto* High = NewObject<UInputMappingContext>();
	auto* Low = NewObject<UInputMappingContext>();

	// 同時押し：L1（Modifier）を押しながら□。キーボードはShift＋左クリック。
	Low->MapKey(Modifier, EKeys::Gamepad_LeftShoulder);
	Low->MapKey(Modifier, EKeys::LeftShift);
	auto MapChord = [&](UInputMappingContext* Context, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Gadget, Key);
		auto* Chord = NewObject<UInputTriggerChordAction>(Context);
		Chord->ChordAction = Modifier;
		Mapping.Triggers.Add(Chord);
	};
	MapChord(Low, EKeys::Gamepad_FaceButton_Left);
	MapChord(Low, EKeys::LeftMouseButton);
	// 優先するContextの割り当てを先に出し、同じキーは1回だけ。
	High->MapKey(Gadget, EKeys::Gamepad_RightTrigger);
	High->MapKey(Gadget, EKeys::Gamepad_RightTrigger);

	const TArray<const UInputMappingContext*> Contexts{High, Low};
	const TArray<FBoarInputKeyDisplay> Pad = UBoarInputDisplayLibrary::ResolveActionKeys(Gadget, Contexts, true);
	if (!TestEqual(TEXT("ゲームパッドの割り当て（重複なし）"), Pad.Num(), 2))
		return false;
	TestEqual(TEXT("優先するContextが先"), Pad[0].Label.ToString(), FString(TEXT("R2")));
	TestEqual(TEXT("同時押しの表記"), Pad[1].Label.ToString(), FString(TEXT("L1 + □")));
	TestEqual(TEXT("同時押しの相手のキー"), Pad[1].ChordKey, EKeys::Gamepad_LeftShoulder);

	const TArray<FBoarInputKeyDisplay> Keyboard = UBoarInputDisplayLibrary::ResolveActionKeys(Gadget, Contexts, false);
	TestEqual(TEXT("キーボード・マウスはゲームパッドと分ける"), Keyboard.Num(), 1);
	TestEqual(TEXT("マウスの表記"), UBoarInputDisplayLibrary::JoinLabels(Keyboard).ToString(), FString(TEXT("Shift + 左クリック")));

	TestEqual(TEXT("割り当てが無ければ未設定"),
		UBoarInputDisplayLibrary::JoinLabels(UBoarInputDisplayLibrary::ResolveActionKeys(Unmapped, Contexts, true)).ToString(),
		UBoarInputDisplayLibrary::GetUnassignedLabel().ToString());
	TestTrue(TEXT("Actionが無ければ空"), UBoarInputDisplayLibrary::ResolveActionKeys(nullptr, Contexts, true).IsEmpty());
	TestEqual(TEXT("UIの決定は○"), UBoarInputDisplayLibrary::GetKeyLabel(EKeys::Gamepad_FaceButton_Right).ToString(), FString(TEXT("○")));
	TestFalse(TEXT("未対応のキーも空欄にしない"), UBoarInputDisplayLibrary::GetKeyLabel(EKeys::F7).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTutorialReentrancyTest, "REBoarGetch.Spec.Tutorial.Reentrancy",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTutorialReentrancyTest::RunTest(const FString& Parameters)
{
	using namespace TutorialTests;
	const FTutorialInstance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;
	const FName Old(TEXT("Tutorial.Test.BeforeReset"));
	const FName New(TEXT("Tutorial.Test.DuringReset"));

	// 初期化の通知の中で別の確認を保存しても、初期化前のIDを新しい進行へ載せ直さない。
	TestTrue(TEXT("初期化前の確認"), Instance->SaveTutorialAcknowledged(Old));
	bool bSavedInNotify = false;
	const FDelegateHandle Handle = Instance->OnProgressChanged.AddLambda([&]
	{
		if (!bSavedInNotify)
		{
			bSavedInNotify = true;
			Instance->SaveTutorialAcknowledged(New);
		}
	});
	TestTrue(TEXT("初期化"), Instance->ResetProgress());
	Instance->OnProgressChanged.Remove(Handle);
	TestTrue(TEXT("通知の中で保存した"), bSavedInNotify);
	TestFalse(TEXT("初期化前のIDは戻らない"), Instance->IsTutorialAcknowledged(Old));
	TestTrue(TEXT("通知の中の確認は残る"), Instance->IsTutorialAcknowledged(New));
	const UBoarSaveGame* Saved = Fixture.LoadSlot();
	TestTrue(TEXT("ディスクにも初期化前のIDは無い"), Saved && !Saved->AcknowledgedTutorialIds.Contains(Old));

	// 開発時の表示確認は、終えても確認済み・保存にしない。
	const FPresenterWorld Scene(Fixture.World);
	if (!TestTrue(TEXT("検証用のController"), Scene.IsValid()))
		return false;
	int32 Saves = 0;
	Instance->OnProgressChanged.AddLambda([&Saves] { ++Saves; });
	const FName Preview(TEXT("Tutorial.Dev.Preview"));
	int32 PreviewHandle = 0;
	Scene.Tutorial->OnPresentationRequested.AddLambda([&PreviewHandle](const FBoarTutorialDefinition&, int32 InHandle) { PreviewHandle = InHandle; });
	TestTrue(TEXT("表示確認を受付"), Scene.Tutorial->RequestPreview(MakeDefinition(Preview)));
	TestTrue(TEXT("表示確認を正常終了"), PreviewHandle != 0 && Scene.Tutorial->NotifyPresentationFinished(PreviewHandle));
	TestFalse(TEXT("表示確認は確認済みにしない"), Instance->IsTutorialAcknowledged(Preview));
	TestEqual(TEXT("表示確認では保存しない"), Saves, 0);
	return true;
}

#endif
