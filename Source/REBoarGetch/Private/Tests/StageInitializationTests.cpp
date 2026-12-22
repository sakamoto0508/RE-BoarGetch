#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Core/BoarGameMode.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGadgetLoadoutInitializer.h"
#include "Component/HealthComponent.h"
#include "Gadget/GadgetComponent.h"
#include "Capture/CapturePresentationComponent.h"
#include "Player/BoarPlayerController.h"
#include "TimerManager.h"
#include "Gadget/GadgetBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BoarPlayerCharacter.h"
#include "Boar/BoarBase.h"
#include "Capture/CaptureComponent.h"
#include "Cage/Cage.h"
#include "Stage/StageConfig.h"
#include "Item/SpecialCoin.h"
#include "Save/BoarSaveGame.h"
#include "Item/SpecialCoinPresentationComponent.h"
#include "Stage/BoarSpawnPoint.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Components/SphereComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "Presentation/StageFlow/StageClearPresentationDirector.h"

namespace
{
	struct FStartupWorld
	{
		UBoarGameInstance* Instance;
		UWorld* World;

		FStartupWorld()
		{
			Instance = NewObject<UBoarGameInstance>(GEngine);

			// 存在しない専用スロットを読むだけにする。開始処理はセーブを書き込んではいけない。
			FindFProperty<FStrProperty>(UBoarGameInstance::StaticClass(), TEXT("SaveSlotName"))
				->SetPropertyValue_InContainer(Instance, TEXT("REBoarGetch_Startup_") + FGuid::NewGuid().ToString());

			Instance->InitializeStandalone();
			World = Instance->GetWorld();
		}

		~FStartupWorld()
		{
			if (World->HasBegunPlay())
				World->EndPlay(EEndPlayReason::Quit);

			Instance->Shutdown();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		ABoarGameMode* CreateStage()
		{
			const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGameMode"), TRAVEL_Absolute);
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			return World->GetAuthGameMode<ABoarGameMode>();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpecialCoinGameplayTest, "REBoarGetch.Spec.SpecialCoin.Gameplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpecialCoinGameplayTest::RunTest(const FString& Parameters)
{
	FStartupWorld Fixture;
	auto* Mode = Fixture.CreateStage();
	auto* Player = Fixture.World->SpawnActor<ABoarPlayerCharacter>();
	if (!TestNotNull(TEXT("ステージ"), Mode) || !TestNotNull(TEXT("プレイヤー"), Player))
		return false;

	// 自動Overlapが発生しない場所で、開始前の拒否と開始後の再試行を同じActorで検証する。
	const FVector CoinLocation(3000, 0, 100);
	auto* Coin = Fixture.World->SpawnActor<ASpecialCoin>(CoinLocation, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("再試行するコイン"), Coin))
		return false;
	Coin->SpecialCoinId = TEXT("StartupCoin");
	TestFalse(TEXT("開始前の取得は失敗"), Coin->TryCollect(Player));
	TestFalse(TEXT("開始前は非表示にしない"), Coin->IsHidden());
	Fixture.World->BeginPlay();
	TestTrue(TEXT("開始後に進行可能"), Mode->CanAdvanceStage());
	TestFalse(TEXT("Player以外の取得は拒否"), Coin->TryCollect(Mode));
	TestTrue(TEXT("開始後は再取得可能"), Coin->TryCollect(Player));
	TestTrue(TEXT("演出なしで即時非表示"), Coin->IsHidden() && !Coin->GetActorEnableCollision());
	TestFalse(TEXT("同じActorの再取得は拒否"), Coin->TryCollect(Player));
	auto* Duplicate = Fixture.World->SpawnActor<ASpecialCoin>(CoinLocation, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("重複IDのコイン"), Duplicate))
		return false;
	Duplicate->SpecialCoinId = Coin->SpecialCoinId;
	TestFalse(TEXT("別Actorでも同じIDを拒否"), Duplicate->TryCollect(Player));
	TestFalse(TEXT("登録失敗では未取得"), Duplicate->IsCollected());
	TestEqual(TEXT("Runには一枚だけ登録"), Mode->GetStageRunData().SpecialCoinIds.Num(), 1);
	TestEqual(TEXT("クリア前の累計は不変"), Fixture.Instance->GetSpecialCoinCount(), 0);

	// 登録を拒否されたActorでも有効なIDなら再試行でき、成功通知中の再入は拒否される。
	Duplicate->SpecialCoinId = TEXT("RetryCoin");
	int32 Notifications = 0;
	bool bReentered = false;
	const FDelegateHandle Handle = Duplicate->OnCollectPresentationRequested().AddLambda([&]
	{
		if (++Notifications == 1)
			bReentered = Duplicate->TryCollect(Player);
	});
	TestTrue(TEXT("失敗後の再試行"), Duplicate->TryCollect(Player));
	Duplicate->OnCollectPresentationRequested().Remove(Handle);
	TestFalse(TEXT("通知からの再取得を拒否"), bReentered);
	TestEqual(TEXT("成功通知は一度だけ"), Notifications, 1);

	// テスト専用の進捗に取得済みIDを入れ、ComponentのBeginPlayより先に非表示になることを確かめる。
	auto* ProgressProperty = FindFProperty<FObjectProperty>(UBoarGameInstance::StaticClass(), TEXT("Progress"));
	auto* Progress = ProgressProperty ? Cast<UBoarSaveGame>(ProgressProperty->GetObjectPropertyValue_InContainer(Fixture.Instance)) : nullptr;
	if (!TestNotNull(TEXT("検証用の進捗"), Progress))
		return false;
	Progress->SpecialCoinIds.Add(Coin->SpecialCoinId);
	TestEqual(TEXT("保存済みだけ累計に含む"), Fixture.Instance->GetSpecialCoinCount(), 1);
	const auto CoinClass = LoadClass<ASpecialCoin>(nullptr, TEXT("/Game/REBoarGetch/BP/SpecialCoin/BP_SpecialCoin.BP_SpecialCoin_C"));
	if (!TestNotNull(TEXT("既存コインBP"), CoinClass))
		return false;
	const FTransform Placement(CoinLocation);
	auto* Saved = Fixture.World->SpawnActorDeferred<ASpecialCoin>(CoinClass, Placement);
	if (!TestNotNull(TEXT("保存済みコイン"), Saved))
		return false;
	Saved->SpecialCoinId = Coin->SpecialCoinId;
	Saved->FinishSpawning(Placement);
	auto* Visual = Saved->FindComponentByClass<USpecialCoinPresentationComponent>();
	TestTrue(TEXT("保存済みは非表示で判定停止"), Saved->IsCollected() && Saved->IsHidden() && !Saved->GetActorEnableCollision());
	TestTrue(TEXT("保存済みは待機演出も購読もなし"), Visual && !Visual->IsComponentTickEnabled() && !Saved->OnCollectPresentationRequested().IsBound());

	Mode->RequestGameOver();
	Fixture.World->Tick(LEVELTICK_All, 0.f);
	TestTrue(TEXT("ゲームオーバー確定"), Mode->GetStageState() == EBoarStageState::GameOver);
	auto* LateCoin = Fixture.World->SpawnActor<ASpecialCoin>(CoinLocation, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("終了後のコイン"), LateCoin))
		return false;
	LateCoin->SpecialCoinId = TEXT("LateCoin");
	TestFalse(TEXT("終了後は取得不可"), LateCoin->TryCollect(Player));
	TestTrue(TEXT("未確定のコインは破棄"), Mode->GetStageRunData().SpecialCoinIds.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStageInitializationTest, "REBoarGetch.Spec.StageInitialization",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStageInitializationTest::RunTest(const FString& Parameters)
{
	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		auto* Player = Fixture.World->SpawnActor<ABoarPlayerCharacter>();
		if (!TestNotNull(TEXT("Player before BeginPlay"), Player))
			return false;

		TestTrue(TEXT("Preparation succeeds before UE BeginPlay"), Mode->PrepareStage());
		TestFalse(TEXT("Preparation does not dispatch BeginPlay"), Player->HasActorBegunPlay());
		TestTrue(TEXT("Health and loadout already ready before BeginPlay"), Player->IsReadyForPlay());
		TestTrue(TEXT("Preparation can safely be repeated"), Mode->PrepareStage());
	}

	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		if (!TestNotNull(TEXT("Stage game mode"), Mode))
			return false;

		auto* Config = NewObject<UStageConfig>(Mode);
		Config->StageId = TEXT("StartupTest");
		Config->TargetCaptureCount = 1;
		FBoarSpawnDefinition Definition;
		Definition.BoarUniqueId = TEXT("StartupBoar");
		Definition.SpawnPointId = TEXT("StartupPoint");
		Definition.BoarClass = ABoarBase::StaticClass();
		Config->BoarSpawnDefinitions.Add(Definition);
		Mode->StageConfig = Config;
		Mode->bWaitForStageIntroduction = true;
		auto* Point = Fixture.World->SpawnActor<ABoarSpawnPoint>();
		Point->SpawnPointId = Definition.SpawnPointId;
		Point->SetActorLocation(FVector(500, 0, 100));
		Fixture.World->SpawnActor<ACage>(FVector(1000, 0, 0), FRotator::ZeroRotator);
		auto* Player = Fixture.World->SpawnActor<ABoarPlayerCharacter>();
		if (!TestNotNull(TEXT("Placed player"), Player))
			return false;

		TestFalse(TEXT("Player is not initialized by construction"), Player->IsReadyForPlay());
		TestFalse(TEXT("Health awaits startup"), Player->GetHealthComponent()->IsHealthInitialized());
		// C++のACageを直接置くため、BP_Cageで設定する見た目Asset（SM_Cage・WBP_CageHealth）は未設定になる。
		// 見た目は代替を作らずErrorで知らせる仕様なので、この2件は想定どおりのErrorとして扱う。
		AddExpectedError(TEXT("CageMesh（SM_Cage）が未設定"), EAutomationExpectedErrorFlags::Contains, 1);
		AddExpectedError(TEXT("GaugeWidgetClass（WBP_CageHealth）"), EAutomationExpectedErrorFlags::Contains, 1);
		Fixture.World->BeginPlay();
		TestTrue(TEXT("Coordinator completes startup"), Mode->bStageInitializationComplete);
		TestTrue(TEXT("Player dependencies prepared"), Player->IsReadyForPlay());
		TestTrue(TEXT("Equipment prepared before introduction"), Player->GetGadgetComponent()->IsLoadoutInitialized());
		TestTrue(TEXT("Introduction still blocks gameplay"), !Mode->CanAdvanceStage());
		TestTrue(
			TEXT("Preparing until explicit introduction completion"),
			Mode->GetStageState() == EBoarStageState::Preparing);
		TestTrue(
			TEXT("開始演出の通知欠落を監視する"), Fixture.World->GetTimerManager().IsTimerActive(Mode->IntroductionTimeoutHandle));
		int32 Count = 0;

		for (TActorIterator<ABoarBase> It(Fixture.World); It; ++It)
		{
			++Count;
			TestEqual(TEXT("Persistent identity supplied before play"), It->BoarUniqueId, Definition.BoarUniqueId);
			TestTrue(TEXT("Normal BeginPlay dispatched after preparation"), It->HasActorBegunPlay());
		}

		TestEqual(TEXT("Configured boar created once"), Count, 1);
		Mode->CompleteStageIntroduction();
		TestFalse(TEXT("通常完了で開始演出の監視を解除"), Fixture.World->GetTimerManager().IsTimerActive(
				Mode->IntroductionTimeoutHandle));
		TestTrue(TEXT("Ready stage may start"), Mode->CanAdvanceStage());
		auto* Health = Player->GetHealthComponent();
		Health->TakeDamage(1.f);
		const float DamagedHealth = Health->GetCurrentHealth();
		TestTrue(TEXT("Repeated player initialization is safe"), Player->InitializeForPlay(
				BoarGadgetLoadoutInitializer::ResolveContext(Fixture.World)));
		TestEqual(TEXT("Repeated initialization does not heal"), Health->GetCurrentHealth(), DamagedHealth);
		Mode->StartPlay();
		Count = 0;

		for (TActorIterator<ABoarBase> It(Fixture.World); It; ++It)
			++Count;

		TestEqual(TEXT("Repeated StartPlay never respawns configured actors"), Count, 1);
	}

	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* PC = Fixture.World->SpawnActor<ABoarPlayerController>(Spawn);
		auto* Player = Fixture.World->SpawnActor<ABoarPlayerCharacter>(Spawn);
		auto* ActiveBoar = Fixture.World->SpawnActor<ABoarBase>(Spawn);
		auto* CapturedBoar = Fixture.World->SpawnActor<ABoarBase>(Spawn);
		auto* Cage = Fixture.World->SpawnActor<ACage>(Spawn);
		auto* StandaloneGadget = Fixture.World->SpawnActor<AGadgetBase>(Spawn);
		Spawn.Owner = Player;
		auto* OwnedGadget = Fixture.World->SpawnActor<AGadgetBase>(Spawn);
		if (!TestTrue(TEXT("停止・再開の検証対象"), Mode && PC && Player && ActiveBoar
			&& CapturedBoar && Cage && StandaloneGadget && OwnedGadget))
			return false;

		// Playingのまま物理停止だけを呼び、StageStateの拒否に隠れず各通知先への反映を検証する。
		Mode->StageState = EBoarStageState::Playing;
		PC->SetIgnoreMoveInput(true);
		Player->StartDash();
		TestTrue(TEXT("停止前はDash中"), Player->IsDashing());
		auto* Capture = CapturedBoar->FindComponentByClass<UCaptureComponent>();
		if (!TestTrue(TEXT("再開させない捕獲済みBoar"), Capture && Capture->Capture(nullptr)))
			return false;

		FTimerManager& Timers = Fixture.World->GetTimerManager();
		++GFrameCounter;
		Timers.Tick(0.f);
		Cage->InitializeForStage();
		Cage->ApplyDamage(Cage->GetMaxHP());
		TestTrue(TEXT("檻の復旧を予約済み"), Cage->GetIsCageDestroyed() && Cage->GetRespawnRemainingSeconds() > 0.f);
		OwnedGadget->Use(Player);
		StandaloneGadget->Use(Player);
		TestTrue(TEXT("両系統のCooldownが開始済み"), !OwnedGadget->CanUse() && !StandaloneGadget->CanUse());

		Mode->SetStageActorsStopped(true);
		Mode->SetStageActorsStopped(true);
		TestTrue(TEXT("停止でControllerの視点入力を遮断"), PC->IsLookInputIgnored());
		TestFalse(TEXT("停止でDashを解除"), Player->IsDashing());
		TestFalse(TEXT("停止でActorへのダメージを無効化"), Player->CanBeDamaged());
		TestTrue(TEXT("停止で両方の移動を無効化"), Player->GetCharacterMovement()->MovementMode == MOVE_None
			&& ActiveBoar->GetCharacterMovement()->MovementMode == MOVE_None);

		// FTimerManagerは期限を「超えた」Tickで呼ぶ。檻の復旧待ちちょうどでは復旧しないため、待ち時間より長く進める。
		const float TimerAdvanceSeconds = Cage->GetRespawnDelay() + 1.f;
		++GFrameCounter;
		Timers.Tick(TimerAdvanceSeconds);
		TestTrue(TEXT("停止中は檻の復旧と両系統のCooldownが進行しない"),
			Cage->GetIsCageDestroyed() && !OwnedGadget->CanUse() && !StandaloneGadget->CanUse());

		Mode->SetStageActorsStopped(false);
		Mode->SetStageActorsStopped(false);
		TestTrue(TEXT("再開でPlayerと未捕獲BoarをWalkingへ戻す"), Player->CanBeDamaged()
			&& Player->GetCharacterMovement()->MovementMode == MOVE_Walking
			&& ActiveBoar->GetCharacterMovement()->MovementMode == MOVE_Walking);
		TestTrue(TEXT("捕獲済みBoarは再開しない"), CapturedBoar->IsCaptured()
			&& CapturedBoar->GetCharacterMovement()->MovementMode == MOVE_None);
		TestTrue(TEXT("外部の移動入力ロックは保持"), PC->IsMoveInputIgnored());
		TestFalse(TEXT("Stageの視点入力ロックは重複解除でも残らない"), PC->IsLookInputIgnored());
		++GFrameCounter;
		Timers.Tick(TimerAdvanceSeconds);
		TestTrue(TEXT("再開後は檻と両系統のCooldownが進む"),
			!Cage->GetIsCageDestroyed() && OwnedGadget->CanUse() && StandaloneGadget->CanUse());
	}

	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		Mode->StageConfig = NewObject<UStageConfig>(Mode); // Missing persistent stage ID.
		AddExpectedError(TEXT("ステージ設定が正しくありません"), EAutomationExpectedErrorFlags::Contains, 1);
		Fixture.World->BeginPlay();
		Mode->CompleteStageIntroduction();
		TestFalse(TEXT("Invalid setup cannot complete initialization"), Mode->bStageInitializationComplete);
		TestFalse(TEXT("Introduction callback cannot bypass failure"), Mode->CanAdvanceStage());
		TestFalse(TEXT("Failure reason is exposed"), Mode->GetInitializationError().IsEmpty());
	}

	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		auto* Config = NewObject<UStageConfig>(Mode);
		Config->StageId = TEXT("MissingSpawnTest");
		FBoarSpawnDefinition Definition;
		Definition.BoarClass = ABoarBase::StaticClass();
		Definition.BoarUniqueId = TEXT("Boar");
		Definition.SpawnPointId = TEXT("Missing");
		Config->BoarSpawnDefinitions.Add(Definition);
		Mode->StageConfig = Config;
		AddExpectedError(TEXT("Invalid/duplicate identity or spawn point"), EAutomationExpectedErrorFlags::Contains, 1);
		AddExpectedError(TEXT("ステージの配置を準備できませんでした"), EAutomationExpectedErrorFlags::Contains, 1);
		Fixture.World->BeginPlay();
		TestFalse(TEXT("Missing spawn dependency blocks startup"), Mode->bStageInitializationComplete);
		TestFalse(TEXT("Partial spawn does not enter gameplay"), Mode->CanAdvanceStage());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarStageEndRegressionTest, "REBoarGetch.Spec.StageEndRegression",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarStageEndRegressionTest::RunTest(const FString& Parameters)
{
	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		auto* PC = Fixture.World->SpawnActor<ABoarPlayerController>();
		if (!TestNotNull(TEXT("捕獲演出を持つController"), PC))
			return false;

		PC->CapturePresentation->Receptions.AddDefaulted();
		Mode->StageConfig = NewObject<UStageConfig>(Mode);
		Mode->StageConfig->TargetCaptureCount = 1;
		Mode->CapturedBoarCount = 1;
		Mode->StageState = EBoarStageState::Playing;
		Mode->bWaitForStageEndPresentation = true;

		// 実セーブとUI生成を避け、勝敗と演出待機の制御だけを検証する。
		Mode->bClearSaveSucceeded = true;
		Mode->bEndUIShown = true;
		Mode->RequestGameOver();
		Mode->RequestStageClear();
		TestTrue(TEXT("受信演出中でもClear要求は成立"), Mode->bStageClearRequested);
		TestFalse(TEXT("Clear要求で被弾・檻解放を即時遮断"), Mode->CanAdvanceStage());
		Mode->ResolveStageEnd();
		TestTrue(TEXT("同フレーム死亡よりClearを優先"), Mode->StageState == EBoarStageState::Cleared);
		TestFalse(TEXT("勝敗確定時に残った捕獲演出を解除"), PC->CapturePresentation->HasPendingCaptures());
		TestTrue(TEXT("独自終了演出の待機に上限がある"), Fixture.World->GetTimerManager().IsTimerActive(
				Mode->EndPresentationTimeoutHandle));
		Mode->HandleEndPresentationTimeout();
		TestTrue(TEXT("終了通知欠落時にも演出待ちを抜ける"), Mode->bEndPresentationCompleted);
		TestFalse(TEXT("終了後は監視を解除"), Fixture.World->GetTimerManager().IsTimerActive(
				Mode->EndPresentationTimeoutHandle));
		Mode->HandleEndPresentationTimeout();
		TestTrue(TEXT("重複Timeoutでも勝敗を維持"), Mode->StageState == EBoarStageState::Cleared);
	}

	{
		FStartupWorld Fixture;
		auto* Mode = Fixture.CreateStage();
		Mode->bStageInitializationComplete = true;
		Mode->HandleIntroductionTimeout();
		TestTrue(TEXT("開始通知欠落時にもPlayingへ進む"), Mode->CanAdvanceStage());
		Mode->RequestGameOver();
		Mode->bWaitForStageEndPresentation = true;
		Mode->ResolveStageEnd();
		Mode->HandleEndPresentationTimeout();
		TestTrue(TEXT("GameOverも終了通知欠落で待ち続けない"), Mode->bEndPresentationCompleted);
		Mode->CompleteStageIntroduction();
		TestTrue(TEXT("遅延した開始完了で終了状態を戻さない"), Mode->StageState == EBoarStageState::GameOver);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarLoadoutInitializationFailureTest, "REBoarGetch.Spec.LoadoutInitializationFailure",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarLoadoutInitializationFailureTest::RunTest(const FString& Parameters)
{
	FStartupWorld Fixture;
	Fixture.CreateStage();
	auto* Player = Fixture.World->SpawnActor<ABoarPlayerCharacter>();
	if (!TestNotNull(TEXT("Player"), Player))
		return false;

	auto* Gadgets = Player->GetGadgetComponent();
	const TArray<TSubclassOf<AGadgetBase>> InvalidSlots = {AGadgetBase::StaticClass(), nullptr, nullptr, nullptr};
	TestFalse(
		TEXT("Missing mesh/socket fails initial equipment"),
		Gadgets->InitializeResolvedLoadout(InvalidSlots, nullptr, false));
	TestFalse(TEXT("Failed equipment is never marked initialized"), Gadgets->IsLoadoutInitialized());
	const TArray<TSubclassOf<AGadgetBase>> EmptySlots = {nullptr, nullptr, nullptr, nullptr};
	TestTrue(
		TEXT("Corrected empty loadout can be initialized"),
		Gadgets->InitializeResolvedLoadout(EmptySlots, nullptr, true));
	TestTrue(TEXT("Successful retry marks initialized"), Gadgets->IsLoadoutInitialized());
	TestTrue(
		TEXT("Later initialization leaves policy intact"),
		Gadgets->InitializeResolvedLoadout(InvalidSlots, nullptr, false));
	TestTrue(TEXT("Temporary loadout is preserved"), Gadgets->IsTemporaryLoadout());
	TestNull(TEXT("Successful empty loadout is preserved"), Gadgets->GetCurrentGadget());
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));

	if (!TestNotNull(TEXT("Existing player Blueprint"), PlayerClass) ||
		!TestNotNull(TEXT("Existing net Blueprint"), NetClass))
		return false;

	auto* BlueprintPlayer = Fixture.World->SpawnActor<ABoarPlayerCharacter>(
		PlayerClass, FVector(500, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Existing player before BeginPlay"), BlueprintPlayer))
		return false;

	FBoarGadgetLoadoutContext TestContext;
	TestContext.bTemporary = true;
	TestContext.TestGadgetClass = NetClass;
	TestTrue(
		TEXT("Existing mesh/socket supports equipment before BeginPlay"),
		BlueprintPlayer->InitializeForPlay(TestContext));
	TestFalse(TEXT("Equipping does not dispatch player BeginPlay"), BlueprintPlayer->HasActorBegunPlay());
	TestNotNull(TEXT("Initial gadget actor is created"), BlueprintPlayer->GetGadgetComponent()->GetCurrentGadget());
	TestTrue(
		TEXT("Facility test policy reaches the component"),
		BlueprintPlayer->GetGadgetComponent()->IsTemporaryLoadout());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPendingCaptureTest, "REBoarGetch.Spec.PendingCapture",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPendingCaptureTest::RunTest(const FString& Parameters)
{
	FStartupWorld Fixture;
	auto* Mode = Fixture.CreateStage();
	if (!TestNotNull(TEXT("Stage game mode"), Mode))
		return false;

	Mode->StageState = EBoarStageState::Playing;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Cage = Fixture.World->SpawnActor<ACage>(FVector(500, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("収容先のCage"), Cage))
		return false;

	Cage->InitializeForStage();
	auto SpawnCaptured = [&](FName Id) -> ABoarBase*
	{
		auto* Boar = Fixture.World->SpawnActor<ABoarBase>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
		if (!Boar)
			return nullptr;

		Boar->BoarUniqueId = Id;
		auto* Capture = Boar->FindComponentByClass<UCaptureComponent>();
		return Capture && Capture->Capture(nullptr) ? Boar : nullptr;
	};

	// 演出完了の通知で、確定待ちの捕獲が一度だけ確定する。
	ABoarBase* First = SpawnCaptured(TEXT("PendingTest_First"));
	if (!TestNotNull(TEXT("捕獲状態のBoar"), First))
		return false;

	Mode->RegisterPendingCapture(First);
	TestTrue(TEXT("演出中は確定待ち"), Mode->IsCapturePending(First));
	TestFalse(TEXT("演出中は未確定"), Mode->HandledCapturedBoars.Contains(First));
	TArray<TWeakObjectPtr<ABoarBase>> Batch{First};
	TestEqual(TEXT("演出完了で確定"), Mode->CompletePendingCaptures(Batch).Num(), 1);
	TestFalse(TEXT("確定後は確定待ちに残らない"), Mode->IsCapturePending(First));
	TestTrue(TEXT("確定済みとして記録"), Mode->HandledCapturedBoars.Contains(First));
	TestEqual(TEXT("同じ通知が重なっても二重確定しない"), Mode->CompletePendingCaptures(Batch).Num(), 0);

	// 最近捕獲順は使用単位（アミの一振り）。同じ使用の2体目以降はbStartsNewCaptureUse=falseで届く。
	{
		const TMap<FName, int32>& Orders = Mode->StageRunData.LastCaptureOrderByBoar;
		ABoarBase* UseA = SpawnCaptured(TEXT("Order_A"));
		ABoarBase* UseB = SpawnCaptured(TEXT("Order_B"));
		ABoarBase* NextC = SpawnCaptured(TEXT("Order_C"));
		if (!TestTrue(TEXT("捕獲順テスト用のBoar"), UseA && UseB && NextC))
			return false;

		Mode->RegisterPendingCapture(UseA, true);

		// 同じ一振りの別フレーム相当（フレームに依存しない）。
		Mode->RegisterPendingCapture(UseB, false);
		TestEqual(TEXT("同じ一振りは同順位"), Orders.FindRef(TEXT("Order_B")), Orders.FindRef(TEXT("Order_A")));
		Mode->RegisterPendingCapture(NextC, true);
		TestTrue(TEXT("別の一振りは後の方が新しい"), Orders.FindRef(TEXT("Order_C")) > Orders.FindRef(TEXT("Order_A")));

		// 再捕獲（確定待ちから外れた後に再び捕獲成功）では以前の順位を最新へ更新する。
		Mode->DiscardPendingCapture(UseA);
		Mode->RegisterPendingCapture(UseA, true);
		TestTrue(TEXT("再捕獲で最新順へ更新"), Orders.FindRef(TEXT("Order_A")) > Orders.FindRef(TEXT("Order_C")));

		for (ABoarBase* Boar : {UseA, UseB, NextC})
			Mode->DiscardPendingCapture(Boar);
	}

	// 見た目だけの片付け（Level破棄・対象Destroy）は確定しない。
	ABoarBase* Discarded = SpawnCaptured(TEXT("PendingTest_Discarded"));
	if (!TestNotNull(TEXT("破棄用のBoar"), Discarded))
		return false;

	Mode->RegisterPendingCapture(Discarded);
	Mode->DiscardPendingCapture(Discarded);
	TestFalse(TEXT("破棄で確定待ちから外れる"), Mode->IsCapturePending(Discarded));
	TestEqual(TEXT("破棄後の完了通知では確定しない"),
		Mode->CompletePendingCaptures({TWeakObjectPtr<ABoarBase>(Discarded)}).Num(), 0);
	TestFalse(TEXT("破棄した捕獲は未確定のまま"), Mode->HandledCapturedBoars.Contains(Discarded));

	// Clear要求後（Stage終了処理中）は確定せず、確定待ちにも残さない。
	ABoarBase* Late = SpawnCaptured(TEXT("PendingTest_Late"));
	if (!TestNotNull(TEXT("終了直前のBoar"), Late))
		return false;

	Mode->RegisterPendingCapture(Late);
	Mode->bStageClearRequested = true;
	TestEqual(TEXT("Clear要求後は確定しない"), Mode->CompletePendingCaptures({TWeakObjectPtr<ABoarBase>(Late)}).Num(), 0);
	TestFalse(TEXT("確定できなかった捕獲も確定待ちから外す"), Mode->IsCapturePending(Late));
	TestFalse(TEXT("Clear要求後の捕獲は未確定"), Mode->HandledCapturedBoars.Contains(Late));

	// 演出から完了通知が来なくても、上限時間を過ぎたらGameModeが確定する。期限前は確定しない。
	Mode->bStageClearRequested = false;
	{
		ABoarBase* Stalled = SpawnCaptured(TEXT("PendingTest_Stalled"));
		if (!TestNotNull(TEXT("完了通知が来ないBoar"), Stalled))
			return false;

		Mode->RegisterPendingCapture(Stalled);
		const double Deadline = Mode->PendingCapturedBoars.FindRef(Stalled);
		TestTrue(TEXT("期限は登録時刻＋上限時間"), FMath::IsNearlyEqual(Deadline,
			Fixture.World->GetTimeSeconds() + Mode->PendingCaptureTimeoutSeconds, 1.e-3));

		Mode->ConfirmExpiredPendingCaptures(Deadline - 0.1);
		TestTrue(TEXT("期限前は確定待ちのまま"), Mode->IsCapturePending(Stalled));

		Mode->RegisterPendingCapture(Stalled);
		TestTrue(TEXT("二重登録で期限を延ばさない"), FMath::IsNearlyEqual(Mode->PendingCapturedBoars.FindRef(Stalled), Deadline));

		Mode->ConfirmExpiredPendingCaptures(Deadline);
		TestFalse(TEXT("期限で確定待ちから外れる"), Mode->IsCapturePending(Stalled));
		TestTrue(TEXT("期限で確定する"), Mode->HandledCapturedBoars.Contains(Stalled));
		TestEqual(TEXT("期限で確定した後の完了通知では二重確定しない"),
			Mode->CompletePendingCaptures({TWeakObjectPtr<ABoarBase>(Stalled)}).Num(), 0);
	}

	// 捕獲演出が無いWorld（PlayerControllerが無い）では、窓口から即時確定する。
	{
		ABoarBase* Immediate = SpawnCaptured(TEXT("PendingTest_Immediate"));
		if (!TestNotNull(TEXT("演出なしで捕獲するBoar"), Immediate))
			return false;

		ABoarGameMode::BeginCaptureResolution(Immediate, true);
		TestFalse(TEXT("演出なしでは確定待ちにしない"), Mode->IsCapturePending(Immediate));
		TestTrue(TEXT("演出なしでは即時確定"), Mode->HandledCapturedBoars.Contains(Immediate));
	}

	// Stage終了確定時は、残った確定待ちを確定せずに破棄する。
	Mode->bStageClearRequested = true;
	Mode->PendingCapturedBoars.Add(Late);
	Mode->bWaitForStageEndPresentation = true;
	Mode->bClearSaveSucceeded = true;
	Mode->bEndUIShown = true;
	Mode->ResolveStageEnd();
	TestFalse(TEXT("Stage終了で確定待ちを破棄"), Mode->IsCapturePending(Late));
	return true;
}

// 初回Clear報酬：Clear確定（ResolveStageEnd）で報酬IDをRunへ確定し、探索用コインと同じClear保存に含める。
// Controller・演出は生成しない（演出が無くても付与・保存が完了することも併せて確かめる）。保存は各FixtureのGUIDスロットへ書き、最後に削除する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarFirstClearRewardTest, "REBoarGetch.Spec.FirstClearReward",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarFirstClearRewardTest::RunTest(const FString& Parameters)
{
	const FName StageId(TEXT("RewardTestStage"));
	const FName RewardId(TEXT("RewardTestStage_Coin_FirstClearReward"));
	const FName FieldId(TEXT("RewardTestStage_Coin_001"));

	// Clear条件を満たしたPlaying中のStageにする。RewardがNoneなら報酬を持たないStage（Stage 2相当）。
	auto PrepareClear = [&](FStartupWorld& Fixture, FName Reward)
	{
		ABoarGameMode* Mode = Fixture.CreateStage();
		Mode->StageConfig = NewObject<UStageConfig>(Mode);
		Mode->StageConfig->StageId = StageId;
		Mode->StageConfig->TargetCaptureCount = 1;
		Mode->StageConfig->FirstClearRewardSpecialCoinId = Reward;
		Mode->StageRunData.StageId = StageId;
		Mode->StageState = EBoarStageState::Playing;
		Mode->CapturedBoarCount = 1;
		return Mode;
	};
	auto SlotOf = [](const FStartupWorld& Fixture)
	{
		return FindFProperty<FStrProperty>(UBoarGameInstance::StaticClass(), TEXT("SaveSlotName"))
			->GetPropertyValue_InContainer(Fixture.Instance);
	};
	auto MutableProgress = [](const FStartupWorld& Fixture)
	{
		return const_cast<UBoarSaveGame*>(Fixture.Instance->GetProgress());
	};

	// 初回Clear＋探索用も取得：2枚を同じClear保存で確定し、再試行・再判定でも重複しない。再起動相当の読み直しで復元する。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		TestTrue(TEXT("探索用はStage進行中に記録"), Mode->RecordSpecialCoin(FieldId));
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestTrue(TEXT("Clear確定"), Mode->GetStageState() == EBoarStageState::Cleared);
		TestEqual(TEXT("報酬IDを演出へ渡す値として確定"), Mode->GetStageRunData().FirstClearRewardCoinId, RewardId);
		TestEqual(TEXT("探索用＋報酬の2枚"), Mode->GetStageRunData().SpecialCoinIds.Num(), 2);
		TestEqual(TEXT("NEWも2枚（保存前に確定）"), Mode->GetStageRunData().NewSpecialCoinIds.Num(), 2);
		TestTrue(TEXT("演出・Controllerが無くても保存は成功"), Mode->bClearSaveSucceeded);
		const UBoarSaveGame* Saved = Fixture.Instance->GetProgress();
		TestTrue(TEXT("報酬を保存"), Saved->SpecialCoinIds.Contains(RewardId));
		TestTrue(TEXT("探索用を保存"), Saved->SpecialCoinIds.Contains(FieldId));
		TestFalse(TEXT("Clear終了後の通常取得は受け付けない"), Mode->RecordSpecialCoin(TEXT("LateCoin")));

		TestTrue(TEXT("同じClear結果の保存をもう一度行っても成功"), Mode->RetryClearSave());
		Mode->ConfirmFirstClearReward();
		TestEqual(TEXT("再試行・再判定で報酬を重複付与しない"), Mode->GetStageRunData().SpecialCoinIds.Num(), 2);
		TestEqual(TEXT("累計は2枚"), Fixture.Instance->GetSpecialCoinCount(), 2);

		const UBoarSaveGame* Reloaded = Cast<UBoarSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotOf(Fixture), 0));
		if (TestNotNull(TEXT("再起動相当：保存済みSlotを読み直す"), Reloaded))
		{
			TestTrue(TEXT("報酬を復元"), Reloaded->SpecialCoinIds.Contains(RewardId));
			TestTrue(TEXT("Clear済みを復元"), Reloaded->ClearedStageIds.Contains(StageId));
			TestFalse(TEXT("復元後の再Clearでは付与しない"), Reloaded->CanGrantFirstClearReward(RewardId));
		}

		// セーブリセット：Clear済み・報酬IDが消え、次の初回Clearで再び付与できる。
		TestTrue(TEXT("セーブリセット成功"), Fixture.Instance->ResetProgress());
		TestTrue(TEXT("リセット後は初回報酬を再取得できる"),
			Fixture.Instance->GetProgress()->CanGrantFirstClearReward(RewardId));
	}

	// 初回Clear・探索用は未取得：報酬の1枚だけ。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestEqual(TEXT("報酬の1枚"), Mode->GetStageRunData().SpecialCoinIds, TArray<FName>{RewardId});
		TestEqual(TEXT("保存後の累計1枚"), Fixture.Instance->GetSpecialCoinCount(), 1);
	}

	// 再Clear（Clear済み・報酬取得済み）：付与しない。既存進行は変更しない。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		UBoarSaveGame* Progress = MutableProgress(Fixture);
		Progress->ClearedStageIds.Add(StageId);
		Progress->SpecialCoinIds.Add(RewardId);

		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestTrue(TEXT("再Clear: 報酬IDなし（降下演出も出ない）"), Mode->GetStageRunData().FirstClearRewardCoinId.IsNone());
		TestTrue(TEXT("再Clear: 新規取得なし"), Mode->GetStageRunData().SpecialCoinIds.IsEmpty());
		TestEqual(TEXT("再Clear: 累計は1枚のまま"), Fixture.Instance->GetSpecialCoinCount(), 1);
	}

	// 旧セーブ（報酬導入前にClear済み・報酬ID無し）：起動時には書き換えず、次のClearで1回だけ付与・保存する。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		UBoarSaveGame* Progress = MutableProgress(Fixture);
		Progress->ClearedStageIds.Add(StageId);
		Progress->SpecialCoinIds.Add(FieldId);

		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		TestFalse(TEXT("旧セーブ: Clear前は報酬を持たない（起動時に移行しない）"),
			Fixture.Instance->GetProgress()->SpecialCoinIds.Contains(RewardId));
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestEqual(TEXT("旧セーブ: 報酬IDを演出へ渡す"), Mode->GetStageRunData().FirstClearRewardCoinId, RewardId);
		TestEqual(TEXT("旧セーブ: 今回の取得は報酬の1枚"), Mode->GetStageRunData().SpecialCoinIds, TArray<FName>{RewardId});
		TestEqual(TEXT("旧セーブ: 報酬はNEW"), Mode->GetStageRunData().NewSpecialCoinIds, TArray<FName>{RewardId});
		TestTrue(TEXT("旧セーブ: 保存成功"), Mode->bClearSaveSucceeded);
		TestEqual(TEXT("旧セーブ: 探索用＋報酬で累計2枚"), Fixture.Instance->GetSpecialCoinCount(), 2);

		TestTrue(TEXT("旧セーブ: 同じClear結果の再保存も成功"), Mode->RetryClearSave());
		Mode->ConfirmFirstClearReward();
		TestEqual(TEXT("旧セーブ: 再試行・再判定で重複しない"), Mode->GetStageRunData().SpecialCoinIds.Num(), 1);
		TestEqual(TEXT("旧セーブ: 累計は2枚のまま"), Fixture.Instance->GetSpecialCoinCount(), 2);
		TestFalse(TEXT("旧セーブ: 受け取った後の再Clearでは付与しない"),
			Fixture.Instance->GetProgress()->CanGrantFirstClearReward(RewardId));
	}

	// GameOver（同フレームのClear要求なし）：報酬なし、進行も変えない。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		Mode->CapturedBoarCount = 0;
		Mode->RecordSpecialCoin(FieldId);
		Mode->RequestGameOver();
		Mode->ResolveStageEnd();
		TestTrue(TEXT("GameOver確定"), Mode->GetStageState() == EBoarStageState::GameOver);
		TestTrue(TEXT("GameOver: 報酬なし"), Mode->GetStageRunData().FirstClearRewardCoinId.IsNone());
		TestTrue(TEXT("GameOver: 今回のコインを破棄"), Mode->GetStageRunData().SpecialCoinIds.IsEmpty());
		TestTrue(TEXT("GameOver: 次の初回Clearで付与できる"),
			Fixture.Instance->GetProgress()->CanGrantFirstClearReward(RewardId));
	}

	// 保存失敗 → 再試行：報酬は1回だけRunに入り、再試行の成功で初めて永続化する。保存せず戻る場合は進行に残らない。
	{
		IConsoleVariable* SimulateFailure = IConsoleManager::Get().FindConsoleVariable(TEXT("Boar.Save.SimulateFailure"));
		if (!TestNotNull(TEXT("保存失敗の模擬"), SimulateFailure))
			return false;

		FStartupWorld Fixture;
		ON_SCOPE_EXIT
		{
			SimulateFailure->Set(0, ECVF_SetByCode);
			UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0);
		};
		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		SimulateFailure->Set(1, ECVF_SetByCode);
		AddExpectedError(TEXT("\\[Save\\] Progress could not be saved\\."), EAutomationExpectedErrorFlags::Contains, 1);
		AddExpectedError(TEXT("Clear save pending"), EAutomationExpectedErrorFlags::Contains, 1);
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestFalse(TEXT("保存失敗"), Mode->bClearSaveSucceeded);
		TestEqual(TEXT("失敗時もRunの報酬は1枚"), Mode->GetStageRunData().SpecialCoinIds, TArray<FName>{RewardId});
		TestFalse(TEXT("失敗した報酬は進行へ反映しない"), Fixture.Instance->GetProgress()->SpecialCoinIds.Contains(RewardId));
		TestTrue(TEXT("保存せず戻れば、次の初回Clearで再び対象"),
			Fixture.Instance->GetProgress()->CanGrantFirstClearReward(RewardId));

		SimulateFailure->Set(0, ECVF_SetByCode);
		TestTrue(TEXT("再試行で保存成功"), Mode->RetryClearSave());
		TestEqual(TEXT("再試行で重複付与しない"), Mode->GetStageRunData().SpecialCoinIds.Num(), 1);
		TestEqual(TEXT("NEWは最初の確定のまま"), Mode->GetStageRunData().NewSpecialCoinIds, TArray<FName>{RewardId});
		TestTrue(TEXT("再試行の成功で永続化"), Fixture.Instance->GetProgress()->SpecialCoinIds.Contains(RewardId));
	}

	// 報酬を持たないStage（Stage 2相当）：従来どおり報酬なしでClear保存する。
	{
		FStartupWorld Fixture;
		ON_SCOPE_EXIT { UGameplayStatics::DeleteGameInSlot(SlotOf(Fixture), 0); };
		ABoarGameMode* Mode = PrepareClear(Fixture, NAME_None);
		Mode->RequestStageClear();
		Mode->ResolveStageEnd();
		TestTrue(TEXT("報酬未設定: 報酬IDなし"), Mode->GetStageRunData().FirstClearRewardCoinId.IsNone());
		TestTrue(TEXT("報酬未設定: コインなし"), Mode->GetStageRunData().SpecialCoinIds.IsEmpty());
		TestTrue(TEXT("報酬未設定: Clear保存は従来どおり"), Fixture.Instance->GetProgress()->ClearedStageIds.Contains(StageId));
	}

	// 演出用コインと勝利演出の段取り。演出は報酬の付与に関与せず、報酬がある時だけ降下と後続の待ちを入れる。
	{
		FStartupWorld Fixture;
		ABoarGameMode* Mode = PrepareClear(Fixture, RewardId);
		MutableProgress(Fixture)->SpecialCoinIds.Add(RewardId);

		const FTransform Placement(FVector(0.f, 0.f, 200.f));
		auto* Coin = Fixture.World->SpawnActorDeferred<ASpecialCoin>(ASpecialCoin::StaticClass(), Placement);
		if (!TestNotNull(TEXT("演出用コイン"), Coin))
			return false;
		Coin->SpecialCoinId = RewardId;
		Coin->InitializePresentationOnly();
		Coin->FinishSpawning(Placement);
		Coin->DispatchBeginPlay();
		TestFalse(TEXT("保存済みIDでも演出用は表示する"), Coin->IsHidden());
		const auto* Trigger = Coin->FindComponentByClass<USphereComponent>();
		TestTrue(TEXT("演出用は取得判定を持たない"),
			Trigger && Trigger->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		Coin->PlayPresentationCollect();
		TestTrue(TEXT("取得演出の後は取得済みの見た目"), Coin->IsCollected() && Coin->IsHidden());
		TestTrue(TEXT("演出の取得はRunへ記録しない"), Mode->GetStageRunData().SpecialCoinIds.IsEmpty());

		auto* Director = Fixture.World->SpawnActor<AStageClearPresentationDirector>(
			LoadClass<AStageClearPresentationDirector>(nullptr, TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageClearPresentation.BP_StageClearPresentation_C")));
		if (!TestNotNull(TEXT("勝利演出Director"), Director))
			return false;
		auto FindStep = [](const TArray<FBoarPresentationStep>& Steps, FName Name)
		{
			return Steps.FindByPredicate([Name](const FBoarPresentationStep& Step) { return Step.Name == Name; });
		};

		Director->RewardCoin.CoinClass = ASpecialCoin::StaticClass();
		const TArray<FBoarPresentationStep> Normal = Director->MakePresentationSteps();
		TestNull(TEXT("報酬なしのClearは降下演出なし"), FindStep(Normal, TEXT("RewardCoinDrop")));
		const FBoarPresentationStep* NormalGlow = FindStep(Normal, TEXT("Glow"));
		TestTrue(TEXT("報酬なしは従来の時刻"), NormalGlow && FMath::IsNearlyEqual(NormalGlow->Time, Director->Timeline.GlowTime));

		Director->SetFirstClearRewardCoin(RewardId);
		const TArray<FBoarPresentationStep> Reward = Director->MakePresentationSteps();
		const FBoarPresentationStep* Drop = FindStep(Reward, TEXT("RewardCoinDrop"));
		const FBoarPresentationStep* Glow = FindStep(Reward, TEXT("Glow"));
		const FBoarPresentationStep* Finish = FindStep(Reward, TEXT("Finish"));
		TestNotNull(TEXT("報酬ありは降下演出を入れる"), Drop);
		TestTrue(TEXT("発光以降を遅らせ、取得を消失より先に見せる"), Glow && FMath::IsNearlyEqual(Glow->Time,
			Director->Timeline.GlowTime + Director->RewardCoin.FollowingStepsDelay));
		TestTrue(TEXT("完了も同じだけ遅らせる"), Finish && FMath::IsNearlyEqual(Finish->Time,
			Director->Timeline.FinishTime + Director->RewardCoin.FollowingStepsDelay));
		TestTrue(TEXT("既定値では発光の前に取得し終える"), Drop && Glow
			&& Director->RewardCoin.AppearTime + Director->RewardCoin.DropDuration < Glow->Time);

		// Playerがいない状況では降下を始めない（コインを残さない）。
		Director->BeginRewardCoinDrop();
		int32 CoinCount = 0;
		for (TActorIterator<ASpecialCoin> It(Fixture.World); It; ++It)
			if (It->GetOwner() == Director)
				++CoinCount;
		TestEqual(TEXT("Player不在では演出用コインを生成しない"), CoinCount, 0);

		Director->RewardCoin.CoinClass = nullptr;
		AddExpectedMessage(TEXT("降下演出を省きます"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
		const TArray<FBoarPresentationStep> Unset = Director->MakePresentationSteps();
		TestNull(TEXT("見た目未設定なら降下演出を省く"), FindStep(Unset, TEXT("RewardCoinDrop")));
		const FBoarPresentationStep* UnsetGlow = FindStep(Unset, TEXT("Glow"));
		TestTrue(TEXT("見た目未設定なら従来の時刻（進行を止めない）"),
			UnsetGlow && FMath::IsNearlyEqual(UnsetGlow->Time, Director->Timeline.GlowTime));
		Director->Destroy();
	}

	return true;
}

#endif
