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

	// 空ID・重複ID・文言なし・時間の無い時間経過型を、それぞれ1件ずつ報告する。
	FBoarTutorialDefinition NoMessage = MakeDefinition(TEXT("Tutorial.Test.NoMessage"));
	NoMessage.Message = FText::GetEmpty();
	FBoarTutorialDefinition NoDuration = MakeDefinition(TEXT("Tutorial.Test.NoDuration"), 0, EBoarTutorialCompletion::Timed);
	Catalog->Definitions = {MakeDefinition(NAME_None), MakeDefinition(Id), MakeDefinition(Id), MakeDefinition(Id), NoMessage, NoDuration};
	Errors.Reset();
	UBoarTutorialCatalog::CollectDefinitionErrors(Catalog->Definitions, Errors);
	TestEqual(TEXT("空ID・重複（同じIDは1回）・文言なし・時間なしの4件"), Errors.Num(), 4);
	TestNull(TEXT("重複したIDは、どちらを使うか決められないので引かない"), Catalog->FindDefinition(Id));
	TestFalse(TEXT("文言の無い定義は使わない"), NoMessage.IsUsable());
	TestFalse(TEXT("時間の無い時間経過型は使わない"), NoDuration.IsUsable());
	NoDuration.DisplayDuration = 2.f;
	TestTrue(TEXT("時間を設定した時間経過型は使える"), NoDuration.IsUsable());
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

#endif
