#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/Engine.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Item/HealPickup.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"
#include "Stage/StageRunData.h"
#include "TimerManager.h"
#include "Tutorial/BoarStage01TutorialComponent.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "Tutorial/BoarTutorialSettingsStore.h"
#include "InputMappingContext.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Tutorial/BoarTutorialWidget.h"

namespace Stage01TutorialTests
{
	const TCHAR* const CatalogPath = TEXT("/Game/Tutorial/DA_TutorialCatalog.DA_TutorialCatalog");
	const TCHAR* const DevCatalogPath = TEXT("/Game/Tutorial/Dev/DA_TutorialCatalog_DevCheck.DA_TutorialCatalog_DevCheck");
	const TCHAR* const Stage01ConfigPath = TEXT("/Game/DataAssets/StageConfig/DA_Stage01Config.DA_Stage01Config");
	const TCHAR* const Stage02ConfigPath = TEXT("/Game/DataAssets/StageConfig/DA_Stage02StageConfig.DA_Stage02StageConfig");
	const TCHAR* const NetClassPath = TEXT("/Game/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
	const TCHAR* const PlayerClassPath = TEXT("/Game/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C");

	TArray<FName> AllIds()
	{
		using namespace BoarStage01Tutorial;
		return {EquipNet, LoadoutFocus, LoadoutFocusNet, LoadoutFocusSlot, UseNet, Controls, ApproachBoar, FirstCapture, CageDamage, HealPickup, CoinReward};
	}

	/**
	 * 専用スロット・一時設定ファイルを使うGameInstance。本番のガジェット一覧とStage一覧を持たせてから初期化する
	 * （アミの解放・装備の保存・Clear報酬のIDを本番データで判定するため）。ユーザーのセーブ・設定には触れず、抜けるときに消す。
	 */
	struct FStage01Instance
	{
		UBoarGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		FString Slot = TEXT("REBoarGetch_Stage01Tutorial_") + FGuid::NewGuid().ToString();
		FString ConfigPath = FPaths::ConvertRelativePathToFull(
			FPaths::AutomationTransientDir() / TEXT("Stage01Tutorial_") + FGuid::NewGuid().ToString() + TEXT(".ini"));
		const FConfigFile EmptyConfig;

		FStage01Instance()
		{
			GConfig->SetFile(ConfigPath, &EmptyConfig);
			Instance = NewObject<UBoarGameInstance>(GEngine);
			Instance->SaveSlotName = Slot;
			if (UClass* Net = LoadClass<AGadgetBase>(nullptr, NetClassPath))
				Instance->GadgetCatalog.Add(Net);
			if (auto* Config = LoadObject<UStageConfig>(nullptr, Stage01ConfigPath))
				Instance->StageCatalog.Add(Config);
			Instance->InitializeStandalone();
			Instance->TutorialSettingsConfigFile = ConfigPath;
			Instance->bAutoTutorialEnabled = BoarTutorialSettingsStore::LoadAutoTutorialEnabled(ConfigPath);
			World = Instance->GetWorld();
		}

		~FStage01Instance()
		{
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			GConfig->UnloadFile(ConfigPath);
			IFileManager::Get().Delete(*ConfigPath, false, true, true);
			if (World->HasBegunPlay())
				World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	};

	/** タイマーの「次のTick」を進める。同じフレーム番号のままだと次Tickの予約が実行されない。 */
	void TickTimers(UWorld* World)
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(0.01f);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStage01TutorialCatalogTest, "REBoarGetch.Spec.Tutorial.Stage01.Catalog",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStage01TutorialCatalogTest::RunTest(const FString& Parameters)
{
	using namespace Stage01TutorialTests;
	using namespace BoarStage01Tutorial;
	const UBoarTutorialCatalog* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, CatalogPath);
	if (!TestNotNull(TEXT("本番のCatalog"), Catalog))
		return false;

	TArray<FText> Errors;
	UBoarTutorialCatalog::CollectDefinitionErrors(Catalog->Definitions, Errors);
	TestEqual(TEXT("定義の誤り（重複・空文言・強調対象など）が無い"), Errors.Num(), 0);

	for (const FName Id : AllIds())
	{
		const FBoarTutorialDefinition* Definition = Catalog->FindDefinition(Id);
		if (!TestNotNull(*FString::Printf(TEXT("%s が1行だけある"), *Id.ToString()), Definition))
			continue;
		TestTrue(*FString::Printf(TEXT("%s は使える定義"), *Id.ToString()), Definition->IsUsable());
		if (Id != CoinReward)
			TestTrue(*FString::Printf(TEXT("%s はStage 1だけ"), *Id.ToString()),
				Definition->Scope == EBoarTutorialScope::Stage && Definition->ScopeId == FName(TEXT("Stage01")));
	}

	const auto* Equip = Catalog->FindDefinition(EquipNet);
	const auto* Focus = Catalog->FindDefinition(LoadoutFocus);
	const auto* FocusNet = Catalog->FindDefinition(LoadoutFocusNet);
	const auto* FocusSlot = Catalog->FindDefinition(LoadoutFocusSlot);
	const auto* Use = Catalog->FindDefinition(UseNet);
	const auto* Ctrl = Catalog->FindDefinition(Controls);
	const auto* Approach = Catalog->FindDefinition(ApproachBoar);
	const auto* Capture = Catalog->FindDefinition(FirstCapture);
	const auto* Cage = Catalog->FindDefinition(CageDamage);
	const auto* Heal = Catalog->FindDefinition(HealPickup);
	const auto* Coin = Catalog->FindDefinition(CoinReward);
	if (!Equip || !Focus || !FocusNet || !FocusSlot || !Use || !Ctrl || !Approach || !Capture || !Cage || !Heal || !Coin)
		return false;

	TestTrue(TEXT("装備の案内：研究所の通信・停止・確認で閉じる"), Equip->Presentation == EBoarTutorialPresentation::Communication
		&& Equip->bPausesGameplay && Equip->Completion == EBoarTutorialCompletion::Confirm);
	TestEqual(TEXT("装備の案内：閉じたらPause Menuへ引き継ぐ"), Equip->AfterConfirm, EBoarTutorialConfirmAction::OpenPauseMenu);
	TestTrue(TEXT("Pauseの「装備」強調：Menu強調・保存成功まで（実践型）"), Focus->Presentation == EBoarTutorialPresentation::MenuFocus
		&& Focus->Completion == EBoarTutorialCompletion::Practice && Focus->FocusTargetId == BoarTutorialFocusTarget::PauseLoadout);
	TestTrue(TEXT("装備画面のアミ強調：アミの項目だけを指す"), FocusNet->Presentation == EBoarTutorialPresentation::MenuFocus
		&& FocusNet->Completion == EBoarTutorialCompletion::Practice
		&& FocusNet->FocusTargetId == BoarTutorialFocusTarget::LoadoutGadget(TEXT("Net")));
	TestTrue(TEXT("アミを選んだ後のスロット強調：装備先待ちのスロット一覧を指す（スロットは固定しない）"),
		FocusSlot->Presentation == EBoarTutorialPresentation::MenuFocus && FocusSlot->Completion == EBoarTutorialCompletion::Practice
		&& FocusSlot->FocusTargetId == BoarTutorialFocusTarget::LoadoutSlotsFor(TEXT("Net")));
	TestTrue(TEXT("Menu強調は自分では止めない"), !Focus->bPausesGameplay && !FocusNet->bPausesGameplay && !FocusSlot->bPausesGameplay);
	TestTrue(TEXT("初捕獲の文言は目標捕獲数をStageConfigから受け取る"), Capture->Message.ToString().Contains(TEXT("{TargetCaptureCount}")));
	TestTrue(TEXT("アミの使い方：操作ガイド・入力表記つき・停止・確認"), Use->Presentation == EBoarTutorialPresentation::ControlGuide
		&& Use->InputAction != nullptr && Use->bPausesGameplay && Use->Completion == EBoarTutorialCompletion::Confirm);
	TestTrue(TEXT("操作一覧の案内：止めない・時間で閉じる（4〜5秒）"), !Ctrl->bPausesGameplay && Ctrl->Completion == EBoarTutorialCompletion::Timed
		&& Ctrl->DisplayDuration >= 4.f && Ctrl->DisplayDuration <= 5.f);
	TestTrue(TEXT("接近：操作ガイド・停止・確認"), Approach->Presentation == EBoarTutorialPresentation::ControlGuide
		&& Approach->bPausesGameplay && Approach->Completion == EBoarTutorialCompletion::Confirm);
	for (const FBoarTutorialDefinition* Event : {Capture, Cage, Heal})
		TestTrue(*FString::Printf(TEXT("%s：研究所の通信・停止・確認"), *Event->TutorialId.ToString()),
			Event->Presentation == EBoarTutorialPresentation::Communication && Event->bPausesGameplay
			&& Event->Completion == EBoarTutorialCompletion::Confirm && Event->AfterConfirm == EBoarTutorialConfirmAction::None);
	TestTrue(TEXT("コインの説明：Lobbyで止めない・時間で閉じる"), !Coin->bPausesGameplay && Coin->Completion == EBoarTutorialCompletion::Timed
		&& Coin->Scope == EBoarTutorialScope::Anywhere);
	TestFalse(TEXT("コインの説明はレーダーに触れない"), Coin->Message.ToString().Contains(TEXT("レーダー")));

	// 緊急（檻の被弾）＞捕獲の結果＞装備＞アミの使い方＞接近＞回復＞補足。
	TestTrue(TEXT("優先度の順"), Cage->Priority > Capture->Priority && Capture->Priority > Equip->Priority
		&& Equip->Priority > Use->Priority && Use->Priority > Approach->Priority && Approach->Priority > Heal->Priority
		&& Heal->Priority > Ctrl->Priority);
	TestTrue(TEXT("装備画面の強調はPauseの強調より先"), FocusSlot->Priority > FocusNet->Priority && FocusNet->Priority > Focus->Priority);

	// アミの入力表記は、本番の割り当て（IMC_Default）から解決する（ゲームパッドR2・マウス左クリック）。
	if (const UInputMappingContext* Default = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
	{
		const TArray<const UInputMappingContext*> Contexts{Default};
		for (const FBoarTutorialDefinition* Guide : {Use, Approach})
		{
			TestEqual(*FString::Printf(TEXT("%s：ゲームパッドはR2"), *Guide->TutorialId.ToString()),
				UBoarInputDisplayLibrary::JoinLabels(UBoarInputDisplayLibrary::ResolveActionKeys(Guide->InputAction, Contexts, true)).ToString(),
				UBoarInputDisplayLibrary::GetKeyLabel(EKeys::Gamepad_RightTrigger).ToString());
			TestEqual(*FString::Printf(TEXT("%s：キーボード・マウスは左クリック"), *Guide->TutorialId.ToString()),
				UBoarInputDisplayLibrary::JoinLabels(UBoarInputDisplayLibrary::ResolveActionKeys(Guide->InputAction, Contexts, false)).ToString(),
				UBoarInputDisplayLibrary::GetKeyLabel(EKeys::LeftMouseButton).ToString());
		}
	}
	else
	{
		AddError(TEXT("IMC_Defaultを読み込めない"));
	}

	// 開発用のCatalogと混ぜない。
	if (const UBoarTutorialCatalog* Dev = LoadObject<UBoarTutorialCatalog>(nullptr, DevCatalogPath))
		for (const FBoarTutorialDefinition& Definition : Dev->Definitions)
			TestFalse(TEXT("開発用CatalogにStage 1の定義が無い"), Definition.TutorialId.ToString().StartsWith(TEXT("Tutorial.Stage01.")));

	// 閉じた後の画面への引継ぎは、確認で閉じる停止型だけに設定できる。
	FBoarTutorialDefinition Wrong;
	Wrong.TutorialId = TEXT("Tutorial.Test.WrongAfterConfirm");
	Wrong.Message = FText::FromString(TEXT("テスト"));
	Wrong.Completion = EBoarTutorialCompletion::Timed;
	Wrong.AfterConfirm = EBoarTutorialConfirmAction::OpenPauseMenu;
	TArray<FText> WrongErrors;
	UBoarTutorialCatalog::CollectDefinitionErrors({Wrong}, WrongErrors);
	TestTrue(TEXT("非停止型の引継ぎは誤りとして報告"), WrongErrors.Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStage01TutorialTest, "REBoarGetch.Spec.Tutorial.Stage01.Flow",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStage01TutorialTest::RunTest(const FString& Parameters)
{
	using namespace Stage01TutorialTests;
	using namespace BoarStage01Tutorial;

	// このWorldはActorを初期化しないため、動的Delegate（装備・収容数・檻HPの通知）がゲーム中と同じく届くようにする。
	FEditorScriptExecutionGuard ScriptGuard;
	const FStage01Instance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;
	UWorld* World = Fixture.World;
	auto* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, CatalogPath);
	auto* Stage01Config = LoadObject<UStageConfig>(nullptr, Stage01ConfigPath);
	const TSubclassOf<AGadgetBase> NetClass = LoadClass<AGadgetBase>(nullptr, NetClassPath);
	const TSubclassOf<ABoarPlayerCharacter> PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, PlayerClassPath);
	if (!TestNotNull(TEXT("本番のCatalog"), Catalog) || !TestNotNull(TEXT("Stage 1の設定"), Stage01Config)
		|| !TestNotNull(TEXT("アミ"), NetClass.Get()) || !TestNotNull(TEXT("Player BP"), PlayerClass.Get()))
		return false;

	const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGameMode"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	ABoarGameMode* Mode = World->GetAuthGameMode<ABoarGameMode>();
	if (!TestNotNull(TEXT("ステージ"), Mode))
		return false;
	Mode->StageConfig = Stage01Config;
	Mode->StageState = EBoarStageState::Playing;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Controller"), PC) || !TestNotNull(TEXT("Player"), Player))
		return false;
	PC->InitPlayerState();
	PC->SetAsLocalPlayerController();
	PC->SetPawn(Player);
	UGadgetComponent* Gadgets = Player->GetGadgetComponent();
	UBoarTutorialComponent* Tutorial = PC->Tutorial;
	UBoarTutorialPresenterComponent* Presenter = PC->TutorialPresenter;
	UBoarStage01TutorialComponent* Stage01 = PC->Stage01Tutorial;
	UBoarUIFlowComponent* Flow = PC->GetUIFlow();
	if (!TestTrue(TEXT("接続役・表示側・ガジェット"), Gadgets && Tutorial && Presenter && Stage01 && Flow && PC->PlayerState))
		return false;
	auto IsPaused = [PC] { return UGameplayStatics::IsGamePaused(PC); };
	auto IsQueued = [Tutorial](FName Id) { return Tutorial->GetQueuedTutorialIds().Contains(Id); };

	// 新しいセーブ：装備枠は空。保存の窓口を渡さない＝装備の保存に失敗する状況（後で保存の成功を別に起こす）。
	TArray<TSubclassOf<AGadgetBase>> EmptySlots;
	EmptySlots.SetNum(UGadgetComponent::GetGadgetSlotCount());
	TestTrue(TEXT("空の装備で初期化"), Gadgets->InitializeResolvedLoadout(EmptySlots, nullptr, false));

	Tutorial->Catalog = Catalog;
	Tutorial->BeginPlay();
	Presenter->WidgetClass = UBoarTutorialWidget::StaticClass();
	Presenter->bCreateWidgetWithoutViewport = true;
	Presenter->ConfirmAcceptDelay = 0.3f;
	Presenter->BeginPlay();
	ON_SCOPE_EXIT
	{
		Stage01->EndPlay(EEndPlayReason::RemovedFromWorld);
		Presenter->Shutdown();
		if (UGameplayStatics::IsGamePaused(PC))
			PC->SetPause(false);
	};

	// 開始：未装備なので「アミを装備しよう」を停止型で出す。Menu強調はMenuが開くまで表示待ち。
	Stage01->BeginPlay();
	TestTrue(TEXT("Stage 1を扱う"), Stage01->IsStageActive() && !Stage01->IsLobbyActive());
	TestEqual(TEXT("最初は装備の案内"), Tutorial->GetActiveTutorialId(), EquipNet);
	TestTrue(TEXT("停止型で止める"), IsPaused() && Flow->IsTutorialPausing());
	TestTrue(TEXT("Menu強調は表示待ち"), IsQueued(LoadoutFocus) && IsQueued(LoadoutFocusNet) && IsQueued(LoadoutFocusSlot));
	TestFalse(TEXT("未装備ではアミの使い方を出さない"), IsQueued(UseNet));
	TestFalse(TEXT("操作一覧の案内はまだ"), IsQueued(Controls));

	// Pause Menuを開けない（画面Class未設定）ときは、通常どおり閉じてGameplayへ戻る（止めたままにしない）。
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("確認で確認済み"), Instance->IsTutorialAcknowledged(EquipNet));
	TestFalse(TEXT("引継ぎに失敗しても止めたままにしない"), IsPaused() || Flow->IsTutorialPausing() || Flow->IsPauseMenuOpen());
	TestFalse(TEXT("Gameplayの入力を止めたままにしない"), Flow->BlocksGameplayInput());
	TestTrue(TEXT("Menu強調は残る（未装備でも進行不能にしない）"), IsQueued(LoadoutFocus) && IsQueued(LoadoutFocusNet));

	// Menu強調はユーザーの進み具合に追従する：Pauseの「装備」→装備画面のアミの項目。
	auto* PauseLoadout = NewObject<UBoarTutorialWidget>(PC);
	auto* NetEntry = NewObject<UBoarTutorialWidget>(PC);
	Presenter->RegisterFocusTarget(BoarTutorialFocusTarget::PauseLoadout, PauseLoadout);
	TestEqual(TEXT("Pauseでは「装備」を強調"), Tutorial->GetActiveTutorialId(), LoadoutFocus);
	Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::PauseLoadout, PauseLoadout);
	Presenter->RegisterFocusTarget(BoarTutorialFocusTarget::LoadoutGadget(TEXT("Net")), NetEntry);
	TestEqual(TEXT("装備画面ではアミの項目を強調"), Tutorial->GetActiveTutorialId(), LoadoutFocusNet);

	// アミを選んで装備先を待つ間は、スロットの一覧を強調する（UIFlowと同じく、新しい対象を登録してから古い対象を外す）。
	auto* SlotList = NewObject<UBoarTutorialWidget>(PC);
	Presenter->RegisterFocusTarget(BoarTutorialFocusTarget::LoadoutSlotsFor(TEXT("Net")), SlotList);
	TestEqual(TEXT("表示中の強調には割り込まない"), Tutorial->GetActiveTutorialId(), LoadoutFocusNet);
	Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::LoadoutGadget(TEXT("Net")), NetEntry);
	Presenter->HandleMenuStateChanged();
	TestEqual(TEXT("アミを選んだらスロットを強調"), Tutorial->GetActiveTutorialId(), LoadoutFocusSlot);
	TestFalse(TEXT("選んだだけでは完了にしない"), Instance->IsTutorialAcknowledged(LoadoutFocusSlot));

	// 装備できたが保存に失敗：強調は終わらない。装備の関数の成功は保存の証明にしない。
	AddExpectedError(TEXT("装備構成は変更されましたが保存されていません"), EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("装備の変更自体はできる"), Gadgets->SetGadgetSlot(0, NetClass));
	TestFalse(TEXT("保存には失敗"), Gadgets->WasLastLoadoutSaveSuccessful());
	TestTrue(TEXT("手元には装備"), Stage01->IsNetEquipped());
	TestFalse(TEXT("保存済みではない"), Stage01->IsNetEquippedAndSaved());
	TestEqual(TEXT("保存の失敗ではスロットの強調を終えない"), Tutorial->GetActiveTutorialId(), LoadoutFocusSlot);

	// 装備の操作が終わると画面は候補一覧へ戻る。再試行のためアミの項目を再び強調する。
	Presenter->RegisterFocusTarget(BoarTutorialFocusTarget::LoadoutGadget(TEXT("Net")), NetEntry);
	Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::LoadoutSlotsFor(TEXT("Net")), SlotList);
	Presenter->HandleMenuStateChanged();
	TestEqual(TEXT("保存の失敗では強調を終えない"), Tutorial->GetActiveTutorialId(), LoadoutFocusNet);

	// 保存の再試行が成功：強調は役目を終え、別の完了印は保存しない（装備構成が正本）。
	TArray<FName> SavedLoadout;
	SavedLoadout.Init(NAME_None, UGadgetComponent::GetGadgetSlotCount());
	SavedLoadout[0] = Stage01->NetGadgetId;
	TestTrue(TEXT("装備の保存に成功"), Instance->SaveGadgetLoadout(SavedLoadout));
	TestTrue(TEXT("保存済みの装備"), Stage01->IsNetEquippedAndSaved());
	TestFalse(TEXT("装備の強調を下げる"), Tutorial->GetActiveTutorialId() == LoadoutFocusNet || IsQueued(LoadoutFocus) || IsQueued(LoadoutFocusNet)
		|| IsQueued(LoadoutFocusSlot));
	TestFalse(TEXT("強調の完了印を重複して保存しない"), Instance->IsTutorialCompleted(LoadoutFocus) || Instance->IsTutorialCompleted(LoadoutFocusNet)
		|| Instance->IsTutorialCompleted(LoadoutFocusSlot));
	Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::LoadoutGadget(TEXT("Net")), NetEntry);

	// 装備の後はアミの使い方（Menuが無ければすぐ出る）。閉じたら操作一覧の案内（止めない・時間で閉じる）。
	TestEqual(TEXT("装備の後はアミの使い方"), Tutorial->GetActiveTutorialId(), UseNet);
	TestTrue(TEXT("アミの使い方は止める"), IsPaused());
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("アミの使い方を確認済み"), Instance->IsTutorialAcknowledged(UseNet));
	TestEqual(TEXT("続けて操作一覧の案内"), Tutorial->GetActiveTutorialId(), Controls);
	TestFalse(TEXT("操作一覧の案内は止めない"), IsPaused() || Flow->BlocksGameplayInput());
	TestFalse(TEXT("操作一覧の画面を自動では開かない"), Flow->HasOpenMenu());
	Presenter->TickPresentation(5.1f);
	TestTrue(TEXT("時間で閉じて確認済み"), Instance->IsTutorialAcknowledged(Controls) && !Presenter->IsPresenting());

	// 接近：捕獲できるイノシシの近くで1回だけ。何体いても1件。
	auto* BoarA = World->SpawnActor<ABoarBase>(FVector(300, 0, 0), FRotator::ZeroRotator, Spawn);
	auto* BoarB = World->SpawnActor<ABoarBase>(FVector(400, 0, 0), FRotator::ZeroRotator, Spawn);
	auto* FarBoar = World->SpawnActor<ABoarBase>(FVector(100000, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestTrue(TEXT("イノシシ"), BoarA && BoarB && FarBoar))
		return false;
	TestTrue(TEXT("接近の確認が動いている"), World->GetTimerManager().IsTimerActive(Stage01->ApproachTimer));
	TestTrue(TEXT("近い個体は対象"), Stage01->IsApproachTarget(BoarA, Stage01->ApproachDistance));
	TestFalse(TEXT("遠い個体は対象外"), Stage01->IsApproachTarget(FarBoar, Stage01->ApproachDistance));
	Stage01->CheckApproach();
	Stage01->CheckApproach();
	TestEqual(TEXT("接近の説明は1件だけ"), Tutorial->GetActiveTutorialId(), ApproachBoar);
	TestFalse(TEXT("重ねて積まない"), IsQueued(ApproachBoar));
	TestTrue(TEXT("接近の説明は止める"), IsPaused());
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("接近を確認済み"), Instance->IsTutorialAcknowledged(ApproachBoar));
	Stage01->CheckApproach();
	TestFalse(TEXT("確認済みなら接近の確認を止める"), World->GetTimerManager().IsTimerActive(Stage01->ApproachTimer) || IsQueued(ApproachBoar));

	// 捕獲：収容の確定（収容数の増加）の後に1回だけ。複数同時の捕獲でも1件。減少（檻の破壊）では出さない。
	Mode->OnCapturedBoarCountChanged.Broadcast(2, 3);
	Mode->OnCapturedBoarCountChanged.Broadcast(3, 3);
	TestFalse(TEXT("収容の通知の途中では出さない（次のTick）"), Presenter->IsPresenting());
	TickTimers(World);
	TestEqual(TEXT("捕獲の説明"), Tutorial->GetActiveTutorialId(), FirstCapture);
	TestFalse(TEXT("複数同時でも1件"), IsQueued(FirstCapture));
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("捕獲を確認済み"), Instance->IsTutorialAcknowledged(FirstCapture));
	Mode->OnCapturedBoarCountChanged.Broadcast(1, 3);
	Mode->OnCapturedBoarCountChanged.Broadcast(2, 3);
	TickTimers(World);
	TestFalse(TEXT("確認済みの捕獲は再表示しない"), Presenter->IsPresenting() || IsQueued(FirstCapture));

	// 檻：初期化・回復（増加）では出さず、実際にHPが減った最初の1回で出す。
	auto* Cage = World->SpawnActor<ACage>(FVector(2000, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("檻"), Cage))
		return false;
	Cage->InitializeForStage();
	TickTimers(World);
	TestFalse(TEXT("初期化（満タン）では出さない"), Presenter->IsPresenting() || IsQueued(CageDamage));

	// OFF：出来事が起きても出さず、止めない（Gameplayはそのまま）。ONへ戻しても過ぎた出来事は再生しない。
	Instance->SetAutoTutorialEnabled(false);
	Cage->ApplyDamage(10.f);
	TickTimers(World);
	TestFalse(TEXT("OFF中は被弾でも出さない"), Presenter->IsPresenting() || Tutorial->HasQueuedRequests());
	TestFalse(TEXT("OFFで止めない"), IsPaused() || Flow->BlocksGameplayInput());
	TestFalse(TEXT("OFFでも確認済みにしない"), Instance->IsTutorialAcknowledged(CageDamage));
	Instance->SetAutoTutorialEnabled(true);
	TestFalse(TEXT("ONへ戻しても過ぎた被弾は再生しない"), Presenter->IsPresenting() || IsQueued(CageDamage));
	Cage->ApplyDamage(10.f);
	TestTrue(TEXT("HPが減った"), Cage->GetHP() < Cage->GetMaxHP());
	TestFalse(TEXT("命中音・演出の途中では止めない（次のTick）"), IsPaused());
	TickTimers(World);
	TestEqual(TEXT("檻の被弾の説明"), Tutorial->GetActiveTutorialId(), CageDamage);
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	Cage->ApplyDamage(10.f);
	TickTimers(World);
	TestFalse(TEXT("確認済みの被弾は再表示しない"), Presenter->IsPresenting() || IsQueued(CageDamage));

	// 回復アイテム：出現に成功したものだけ。説明を出す前に消えた（拾われた・期限切れ）ものは説明しない。
	auto* Gone = World->SpawnActor<AHealPickup>(FVector(0, 500, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("回復アイテム"), Gone))
		return false;
	Gone->Destroy();
	TickTimers(World);
	TestFalse(TEXT("消えた回復アイテムの説明は出さない"), Presenter->IsPresenting() || IsQueued(HealPickup));
	TestFalse(TEXT("出していない説明を確認済みにしない"), Instance->IsTutorialAcknowledged(HealPickup));
	auto* Pickup = World->SpawnActor<AHealPickup>(FVector(0, 500, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("回復アイテム"), Pickup))
		return false;
	TickTimers(World);
	TestEqual(TEXT("出現した回復アイテムの説明"), Tutorial->GetActiveTutorialId(), HealPickup);
	Presenter->TickPresentation(0.31f);
	Presenter->ConfirmActive();
	TestTrue(TEXT("回復の説明を確認済み"), Instance->IsTutorialAcknowledged(HealPickup));
	auto* Second = World->SpawnActor<AHealPickup>(FVector(0, 600, 0), FRotator::ZeroRotator, Spawn);
	TickTimers(World);
	TestFalse(TEXT("2個目では出さない"), Presenter->IsPresenting() || IsQueued(HealPickup));
	if (Second)
		Second->Destroy();
	Pickup->Destroy();

	// Clear：Stageの説明は残さない。
	Mode->StageState = EBoarStageState::Cleared;
	Tutorial->RevalidateRequests();
	TestFalse(TEXT("Clear後にStage 1の説明を残さない"), Tutorial->HasQueuedRequests() || Presenter->IsPresenting());
	TestFalse(TEXT("Clear後に止めたままにしない"), IsPaused());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStage01TutorialScopeTest, "REBoarGetch.Spec.Tutorial.Stage01.Scope",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStage01TutorialScopeTest::RunTest(const FString& Parameters)
{
	using namespace Stage01TutorialTests;
	using namespace BoarStage01Tutorial;
	FEditorScriptExecutionGuard ScriptGuard;
	const FStage01Instance Fixture;
	UBoarGameInstance* Instance = Fixture.Instance;
	UWorld* World = Fixture.World;
	auto* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, CatalogPath);
	auto* Stage02Config = LoadObject<UStageConfig>(nullptr, Stage02ConfigPath);
	if (!TestNotNull(TEXT("本番のCatalog"), Catalog) || !TestNotNull(TEXT("Stage 2の設定"), Stage02Config))
		return false;

	// 古いセーブ：確認済みは何も無い・Clear済みでも、Clearを理由に確認済みへまとめて変えない（起動時の一括保存もしない）。
	const UBoarSaveGame* Before = Instance->GetProgress();
	TestTrue(TEXT("新しいセーブは確認済みが空"), Before && Before->AcknowledgedTutorialIds.IsEmpty());

	// Stage 2：Stage 1の説明は一切要求しない。
	const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGameMode"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	ABoarGameMode* Mode = World->GetAuthGameMode<ABoarGameMode>();
	if (!TestNotNull(TEXT("ステージ"), Mode))
		return false;
	Mode->StageConfig = Stage02Config;
	Mode->StageState = EBoarStageState::Playing;
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	if (!TestNotNull(TEXT("Controller"), PC))
		return false;
	PC->InitPlayerState();
	PC->SetAsLocalPlayerController();
	PC->Tutorial->Catalog = Catalog;
	PC->Tutorial->BeginPlay();
	UBoarStage01TutorialComponent* Stage01 = PC->Stage01Tutorial;
	Stage01->BeginPlay();
	ON_SCOPE_EXIT { Stage01->EndPlay(EEndPlayReason::RemovedFromWorld); };
	TestFalse(TEXT("Stage 2では扱わない"), Stage01->IsStageActive() || Stage01->IsLobbyActive());
	Stage01->EvaluateStandingRequests();
	TestFalse(TEXT("Stage 2でStage 1の説明を要求しない"), PC->Tutorial->HasQueuedRequests());
	TestFalse(TEXT("Stage 1の説明はScopeでも拒否"), PC->Tutorial->RequestTutorial(EquipNet));

	// コインの説明：Clearの確定と報酬コインの保存がそろうまで出さない。そろったら（Lobbyで）出せる。
	TestFalse(TEXT("Clear前は条件を満たさない"), Stage01->HasSavedClearReward());
	const UStageConfig* Stage01Config = Instance->StageCatalog.IsEmpty() ? nullptr : Instance->StageCatalog[0].Get();
	if (!TestTrue(TEXT("Stage 1の報酬ID"), Stage01Config && !Stage01Config->FirstClearRewardSpecialCoinId.IsNone()))
		return false;
	{
		FStageRunData ClearOnly;
		ClearOnly.StageId = Stage01Config->StageId;
		TestTrue(TEXT("報酬なしのClearを保存"), Instance->CommitClearedRun(ClearOnly));
		TestFalse(TEXT("報酬コインが保存されるまでは出さない"), Stage01->HasSavedClearReward());
		TestTrue(TEXT("Clearを理由に確認済みをまとめて追加しない"), Instance->GetProgress()->AcknowledgedTutorialIds.IsEmpty());
	}
	{
		FStageRunData WithReward;
		WithReward.StageId = Stage01Config->StageId;
		WithReward.SpecialCoinIds.Add(Stage01Config->FirstClearRewardSpecialCoinId);
		TestTrue(TEXT("報酬コインつきのClearを保存"), Instance->CommitClearedRun(WithReward));
		TestTrue(TEXT("保存済みの報酬で条件を満たす"), Stage01->HasSavedClearReward());
	}

	// Lobbyとして扱う場合：コインの説明だけを要求する（装備などStageの説明は出さない）。
	Stage01->bStageActive = false;
	Stage01->bLobbyActive = true;
	Stage01->EvaluateStandingRequests();
	TestTrue(TEXT("Lobbyではコインの説明を受け付ける"),
		PC->Tutorial->GetQueuedTutorialIds().Contains(CoinReward) || PC->Tutorial->GetActiveTutorialId() == CoinReward);
	TestFalse(TEXT("LobbyではStageの説明を要求しない"), PC->Tutorial->GetQueuedTutorialIds().Contains(EquipNet));
	return true;
}
#endif
