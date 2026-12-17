#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Core/BoarGameInstance.h"
#include "Engine/Engine.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Save/BoarSaveGame.h"

namespace ProgressResetTests
{
	const FName ClearedStage(TEXT("ResetTest_Stage"));
	const FName CapturedBoar(TEXT("ResetTest_Boar"));
	const FName CollectedCoin(TEXT("ResetTest_Coin"));
	const FName PurchasedGadget(TEXT("ResetTest_Gadget"));
	const FName AcknowledgedTutorial(TEXT("Tutorial.ResetTest.Explained"));
	const FName CompletedTutorial(TEXT("Tutorial.ResetTest.Practiced"));
	const FName UnsavedTutorial(TEXT("Tutorial.ResetTest.Unsaved"));
	constexpr int32 UserIndex = 0;

	/** 全項目が初期状態と異なる進行を書き込む。 */
	void FillProgress(UBoarSaveGame& Progress, FName InitialGadget)
	{
		Progress.CapturedBoarHistory = {CapturedBoar};
		Progress.CapturedBoarUniqueIds = {CapturedBoar};
		Progress.ArchiveDisplayBoarIds = {CapturedBoar, NAME_None, NAME_None};
		Progress.bHasSavedArchiveDisplays = true;
		Progress.SpecialCoinIds = {CollectedCoin};
		Progress.ClearedStageIds = {ClearedStage};
		Progress.UnlockedGadgetIds = {InitialGadget, PurchasedGadget};
		Progress.GadgetLoadout = {NAME_None, InitialGadget, NAME_None, NAME_None};
		Progress.bHasSavedLoadout = true;
		Progress.LastAttemptedStageId = ClearedStage;
		Progress.AcknowledgedTutorialIds = {AcknowledgedTutorial};
		Progress.CompletedTutorialIds = {CompletedTutorial};
	}

	/** 初回起動時の進行（初期解放のガジェットだけを持つ）と同じか。 */
	bool IsInitial(const UBoarSaveGame* Progress, FName InitialGadget)
	{
		return Progress && Progress->CapturedBoarHistory.IsEmpty() && Progress->CapturedBoarUniqueIds.IsEmpty()
			&& Progress->ArchiveDisplayBoarIds.IsEmpty() && !Progress->bHasSavedArchiveDisplays
			&& Progress->SpecialCoinIds.IsEmpty() && Progress->ClearedStageIds.IsEmpty()
			&& Progress->UnlockedGadgetIds.Num() == 1 && Progress->UnlockedGadgetIds.Contains(InitialGadget)
			&& Progress->GadgetLoadout.IsEmpty() && !Progress->bHasSavedLoadout
			&& Progress->LastAttemptedStageId.IsNone()
			&& Progress->AcknowledgedTutorialIds.IsEmpty() && Progress->CompletedTutorialIds.IsEmpty();
	}

	UBoarSaveGame* LoadSlot(const FString& Slot)
	{
		return Cast<UBoarSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, UserIndex));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarProgressResetTest, "REBoarGetch.Spec.ProgressReset.Success",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarProgressResetTest::RunTest(const FString& Parameters)
{
	using namespace ProgressResetTests;
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));
	if (!TestNotNull(TEXT("初期解放のガジェット"), NetClass))
		return false;

	// テストごとの専用スロットだけを使い、ユーザーの実際のセーブには触れない。
	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	const FString Slot = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	const FString BackupSlot = Slot + TEXT("_Unreadable");
	Instance->SaveSlotName = Slot;
	Instance->GadgetCatalog = {NetClass};
	Instance->InitializeStandalone();
	const FName NetId = NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition()->GadgetId;

	FillProgress(*Instance->Progress, NetId);
	UBoarSaveGame* OldProgress = Instance->Progress;
	TestTrue(TEXT("進行を保存しておく"), Instance->SaveCandidate(OldProgress));
	TestTrue(TEXT("退避ファイルの代わりを置く"), UGameplayStatics::SaveGameToSlot(OldProgress, BackupSlot, UserIndex));
	// 前の進行で確認し、保存に失敗して保存待ちになっている説明。初期化後の進行へ持ち込まない。
	Instance->UnsavedAcknowledgedTutorialIds.Add(UnsavedTutorial);

	int32 Notified = 0;
	Instance->OnProgressChanged.AddLambda([&Notified] { ++Notified; });
	TestTrue(TEXT("初期化に成功する"), Instance->ResetProgress());
	TestEqual(TEXT("進行の変更を1回通知する"), Notified, 1);
	TestTrue(TEXT("メモリ上の進行が初期状態"), IsInitial(Instance->GetProgress(), NetId));
	TestTrue(TEXT("ディスク上の進行も初期状態"), IsInitial(LoadSlot(Slot), NetId));
	TestTrue(TEXT("初期解放のガジェットは使える"), Instance->IsGadgetUnlocked(NetId));
	TestFalse(TEXT("購入したガジェットは未解放へ戻る"), Instance->IsGadgetUnlocked(PurchasedGadget));
	TestEqual(TEXT("コイン枚数は0"), Instance->GetSpecialCoinCount(), 0);
	TestFalse(TEXT("確認済み・完了済みのTutorialも初期化する"),
		Instance->IsTutorialAcknowledged(AcknowledgedTutorial) || Instance->IsTutorialCompleted(CompletedTutorial));
	TestFalse(TEXT("保存待ちだった前の進行の確認も持ち込まない"),
		Instance->IsTutorialAcknowledged(UnsavedTutorial) || Instance->HasUnsavedTutorialProgress());

	// 初期化後の保存に古い進行が混ざらず、同じIDのコインをもう一度記録できる。
	TestTrue(TEXT("次の保存に成功する"), Instance->SaveLastAttemptedStage(ClearedStage));
	const UBoarSaveGame* Reloaded = LoadSlot(Slot);
	TestTrue(TEXT("次の保存で古い進行は復活しない"), Reloaded && Reloaded->SpecialCoinIds.IsEmpty() && Reloaded->ClearedStageIds.IsEmpty()
		&& Reloaded->CapturedBoarUniqueIds.IsEmpty() && Reloaded->LastAttemptedStageId == ClearedStage);
	FStageRunData Run;
	Run.StageId = ClearedStage;
	Run.SpecialCoinIds = {CollectedCoin};
	TestTrue(TEXT("初期化後のクリアを保存できる"), Instance->CommitClearedRun(Run));
	TestTrue(TEXT("同じコインを取り直せる"), Instance->GetProgress()->SpecialCoinIds.Contains(CollectedCoin));

	const UBoarSaveGame* Backup = LoadSlot(BackupSlot);
	TestTrue(TEXT("退避ファイルは変わらない"), Backup && Backup->SpecialCoinIds.Contains(CollectedCoin));

	UGameplayStatics::DeleteGameInSlot(Slot, UserIndex);
	UGameplayStatics::DeleteGameInSlot(BackupSlot, UserIndex);
	UWorld* World = Instance->GetWorld();
	Instance->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarProgressResetFailureTest, "REBoarGetch.Spec.ProgressReset.Failure",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarProgressResetFailureTest::RunTest(const FString& Parameters)
{
	using namespace ProgressResetTests;
	IConsoleVariable* SimulateFailure = IConsoleManager::Get().FindConsoleVariable(TEXT("Boar.Save.SimulateFailure"));
	if (!TestNotNull(TEXT("保存失敗の模擬"), SimulateFailure))
		return false;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	const FString Slot = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->SaveSlotName = Slot;
	Instance->InitializeStandalone();
	FillProgress(*Instance->Progress, PurchasedGadget);
	UBoarSaveGame* OldProgress = Instance->Progress;
	TestTrue(TEXT("進行を保存しておく"), Instance->SaveCandidate(OldProgress));

	Instance->UnsavedAcknowledgedTutorialIds.Add(UnsavedTutorial);
	int32 Notified = 0;
	Instance->OnProgressChanged.AddLambda([&Notified] { ++Notified; });
	AddExpectedError(TEXT("Progress could not be saved"), EAutomationExpectedErrorFlags::Contains, 2);

	SimulateFailure->Set(1, ECVF_SetByCode);
	TestFalse(TEXT("保存できなければ失敗を返す"), Instance->ResetProgress());
	SimulateFailure->Set(0, ECVF_SetByCode);
	TestTrue(TEXT("失敗時はメモリ上の進行を差し替えない"), Instance->GetProgress() == OldProgress && OldProgress->SpecialCoinIds.Contains(CollectedCoin));
	const UBoarSaveGame* Saved = LoadSlot(Slot);
	TestTrue(TEXT("失敗時はディスク上の進行も変わらない"), Saved && Saved->SpecialCoinIds.Contains(CollectedCoin) && Saved->ClearedStageIds.Contains(ClearedStage));
	TestTrue(TEXT("失敗時は確認済み・完了済みのTutorialを維持する"), Saved && Saved->AcknowledgedTutorialIds.Contains(AcknowledgedTutorial)
		&& Saved->CompletedTutorialIds.Contains(CompletedTutorial));
	TestTrue(TEXT("失敗時は保存待ちの確認も維持する"), Instance->IsTutorialAcknowledged(UnsavedTutorial) && Instance->HasUnsavedTutorialProgress());

	// 読めず退避もできなかったセーブを守っている間は、初期化でも上書きしない。
	Instance->bSaveLoadFailed = true;
	TestFalse(TEXT("上書き保存の禁止中は初期化も失敗する"), Instance->ResetProgress());
	TestEqual(TEXT("失敗を成功として通知しない"), Notified, 0);

	UGameplayStatics::DeleteGameInSlot(Slot, UserIndex);
	UWorld* World = Instance->GetWorld();
	Instance->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
