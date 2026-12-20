#include "Core/BoarGameMode.h"
#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"

#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Core/BoarCaptureResolution.h"
#include "Core/BoarGadgetLoadoutInitializer.h"
#include "Core/BoarStageSpawner.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "Stage/StageConfig.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "BoarGameInstance.h"
#include "BoarSaveGame.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "Gadget/GadgetComponent.h"
#include "Capture/CapturePresentationComponent.h"
#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"
#include "Gadget/GadgetBase.h"
#include "TimerManager.h"

namespace
{
	/** 開始・終了演出の完了待ちTimeoutの下限（秒）。0以下だとTimerが即座に切れるため。 */
	constexpr float MinStagePresentationTimeoutSeconds = 0.1f;
}

ABoarGameMode::ABoarGameMode()
{
	PlayerControllerClass = ABoarPlayerController::StaticClass();

	DefaultPawnClass = ABoarPlayerCharacter::StaticClass();
}

void ABoarGameMode::HandleBoarCaptured(ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	// 演出なしの捕獲は、この時点が捕獲成功イベント。
	if (ConfirmCapture(Boar))
		RecordCaptureOrder(Boar, bStartsNewCaptureUse);
}

void ABoarGameMode::RecordCaptureOrder(const ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	if (!IsValid(Boar) || Boar->BoarUniqueId.IsNone())
		return;
	// 時刻・フレームではなく使用単位の通し番号を使う。Gadgetは使用ごとの最初の捕獲成功だけをtrueで通知するため
	// （NetGadgetのbSuccessFeedbackPlayedThisUse）、同じ一振りの捕獲は判定窓の別フレームでも同じ番号になる。
	if (bStartsNewCaptureUse || CaptureEventOrder == 0)
		++CaptureEventOrder;
	StageRunData.LastCaptureOrderByBoar.Add(Boar->BoarUniqueId, CaptureEventOrder);
}

void ABoarGameMode::SnapshotHousedBoars()
{
	if (StageRunData.bHousedSnapshotTaken)
		return;
	// 正本は各Cageの収容配列。演出中（確定待ち）・解放済み・逃走中・即解放の個体はここに含まれない。
	TArray<FName> Ids;

	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
		It->AppendHousedBoarUniqueIds(Ids);

	Ids.Sort([](const FName A, const FName B) { return A.LexicalLess(B); });
	StageRunData.HousedBoarUniqueIds = MoveTemp(Ids);
	StageRunData.bHousedSnapshotTaken = true;
}

void ABoarGameMode::ConfirmFirstClearReward()
{
	// Clear確定前（未凍結）の1回だけ。保存の再試行では呼ばないため、同じRunへ二重に付与しない。
	if (StageState != EBoarStageState::Cleared || StageRunData.bResultFrozen || !StageRunData.FirstClearRewardCoinId.IsNone())
		return;

	const FName RewardId = StageConfig ? StageConfig->FirstClearRewardSpecialCoinId : NAME_None;
	if (RewardId.IsNone())
		return;

	const UBoarGameInstance* Instance = GetGameInstance<UBoarGameInstance>();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	// 進行が読めない場合は判定できない。保存もできないため報酬は付与せず、Clear結果は既存の保存失敗の流れに任せる。
	// Clear済みStageでも報酬IDが未取得なら付与する（報酬導入前にClearした旧セーブの救済）。
	if (!Progress || !Progress->CanGrantFirstClearReward(RewardId))
		return;

	StageRunData.SpecialCoinIds.AddUnique(RewardId);
	StageRunData.FirstClearRewardCoinId = RewardId;
	UE_LOG(LogREBoarGetch, Log, TEXT("[Stage] 初回Clear報酬 %s をClear結果へ追加しました。"), *RewardId.ToString());
}

bool ABoarGameMode::ConfirmCapture(ABoarBase* Boar)
{
	if (!IsValid(Boar) || !Boar->IsCaptured() || !CanAdvanceStage() || HandledCapturedBoars.Contains(Boar))
		return false;
	// 確定待ちだった場合も、確定済みへ移す（同じBoarを両方の正本に置かない）。
	PendingCapturedBoars.Remove(Boar);
	HandledCapturedBoars.Add(Boar);

	BoarCaptureResolution::Resolve(GetWorld(), Boar, StageRunData, HealPickupClass, HealItemDropChance);
	RefreshHousedBoarCount();
	return true;
}

void ABoarGameMode::RegisterPendingCapture(ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	if (!IsValid(Boar) || !Boar->IsCaptured() || !CanAdvanceStage() || HandledCapturedBoars.Contains(Boar))
		return;
	// 演出ありの捕獲は、確定待ちに登録した時点が捕獲成功イベント（確定は演出後）。
	// 二重登録では期限を延ばさない（最初の登録から上限時間で必ず確定させる）。
	if (PendingCapturedBoars.Contains(Boar))
		return;

	PendingCapturedBoars.Add(Boar, GetWorld()->GetTimeSeconds() + PendingCaptureTimeoutSeconds);
	RecordCaptureOrder(Boar, bStartsNewCaptureUse);
}

void ABoarGameMode::ConfirmExpiredPendingCaptures(double Now)
{
	TArray<TWeakObjectPtr<ABoarBase>> Expired;

	for (const TPair<TWeakObjectPtr<ABoarBase>, double>& Pending : PendingCapturedBoars)
		if (Pending.Value <= Now)
			Expired.Add(Pending.Key);

	if (Expired.IsEmpty())
		return;

	UE_LOG(LogREBoarGetch, Warning, TEXT("[Capture] 捕獲演出から%.1f秒以内に完了通知が届かなかったため、%d体の捕獲を確定します。"),
		PendingCaptureTimeoutSeconds, Expired.Num());
	CompletePendingCaptures(Expired);
}

UCapturePresentationComponent* ABoarGameMode::FindCapturePresentation(const UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC ? PC->FindComponentByClass<UCapturePresentationComponent>() : nullptr;
}

void ABoarGameMode::BeginCaptureResolution(ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	UWorld* World = Boar ? Boar->GetWorld() : nullptr;
	if (!World)
		return;

	IBoarCaptureConfirmationOwner* Mode = IBoarCaptureConfirmationOwner::Find(World);
	if (UCapturePresentationComponent* Presentation = FindCapturePresentation(World);
		Presentation && Presentation->PresentCapturedBoar(Boar, bStartsNewCaptureUse))
	{
		if (Mode)
			Mode->RegisterPendingCapture(Boar, bStartsNewCaptureUse);

		return;
	}

	if (Mode)
		Mode->ConfirmCaptureWithoutPresentation(Boar, bStartsNewCaptureUse);
}

TArray<ABoarBase*> ABoarGameMode::CompletePendingCaptures(const TArray<TWeakObjectPtr<ABoarBase>>& Boars)
{
	TArray<ABoarBase*> Confirmed;

	for (const TWeakObjectPtr<ABoarBase>& Boar : Boars)
	{
		if (PendingCapturedBoars.Remove(Boar) == 0)
			continue;
		// この一振りの途中で目標に達したら、その時点の収容数を守るため以降の捕獲確定を止める。
		if (ConfirmCapture(Boar.Get()))
			Confirmed.Add(Boar.Get());
	}

	// 確定できた場合はConfirmCapture内で再集計・通知済み。1体も確定しなかった場合だけ従来どおり再集計する。
	if (!Boars.IsEmpty() && Confirmed.IsEmpty())
		RefreshHousedBoarCount();

	return Confirmed;
}

bool ABoarGameMode::IsCapturePending(const ABoarBase* Boar) const
{
	return PendingCapturedBoars.Contains(TWeakObjectPtr<ABoarBase>(const_cast<ABoarBase*>(Boar)));
}

void ABoarGameMode::DiscardPendingCapture(const TWeakObjectPtr<ABoarBase>& Boar)
{
	PendingCapturedBoars.Remove(Boar);
}

void ABoarGameMode::StartPlay()
{
	if (bStartupAttempted)
		return;

	bStartupAttempted = true;
	StageRunData = FStageRunData();
	StageRunData.StageId = StageConfig ? StageConfig->StageId : NAME_None;
	CaptureEventOrder = 0;

	// 前のLevel（Lobby等）から続くBGMは、このStageの曲でなければ読み込み直後に止める。
	// Stage BGMは開始演出が画面を開いた時点か、演出が先に開始できなければPlaying開始時にフェードインする。
	if (StageConfig)
		if (auto* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
			Audio->StopBGMUnless(StageConfig->StageBGM, StageConfig->PreviousBGMFadeOutSeconds);

	// UEがActorへBeginPlayを配る前に必須依存を準備する。
	// 各ActorのBeginPlay順ではなく、この処理の成否をGameplay開始の根拠にする。
	const bool bPrepared = PrepareStage();
	Super::StartPlay();

	// BeginPlayで追加された装備・演出Actorも含め、開始可否が確定するまで停止を維持する。
	SetStageActorsStopped(true);

	if (!bPrepared)
	{
		if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
			PC->HandleStageInitializationFailed(InitializationError);

		OnStageInitializationFailed(InitializationError);
		return;
	}

	bStageInitializationComplete = true;
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 準備中: 初期化完了"));
	WorldTickEndHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &ABoarGameMode::HandleWorldTickEnd);

	if (bWaitForStageIntroduction && StageConfig)
	{
		// 完了通知が同期で返る場合にも解除できるよう、BPイベントより先に監視を開始する。
		GetWorldTimerManager().SetTimer(IntroductionTimeoutHandle, this,
			&ABoarGameMode::HandleIntroductionTimeout,
			FMath::Max(MinStagePresentationTimeoutSeconds, StageIntroductionTimeoutSeconds), false);
		OnStageIntroductionRequested();
		return;
	}

	// ステージ開始演出（カメラ・転送・実体化）はPlayerController側のComponentが再生し、完了時にCompleteStageIntroductionを呼ぶ。
	// 監視は同期で完了が返る場合にも解除できるよう開始より先に始める。開始できなければ演出なしで即開始する。
	auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController());
	if (StageConfig && PC && PC->StageIntroductionPresentation)
	{
		GetWorldTimerManager().SetTimer(IntroductionTimeoutHandle, this,
			&ABoarGameMode::HandleIntroductionTimeout,
			FMath::Max(MinStagePresentationTimeoutSeconds, StageIntroductionTimeoutSeconds), false);

		if (PC->StageIntroductionPresentation->StartPresentation())
			return;

		GetWorldTimerManager().ClearTimer(IntroductionTimeoutHandle);
	}

	CompleteStageIntroduction();
}

bool ABoarGameMode::PrepareStage()
{
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 1/4 設定と進行データを検証"));

	if (!ValidateStageSetup())
		return false;

	SetStageActorsStopped(true);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 2/4 設定されたActorをSpawn"));

	// 生成方法はBoarStageSpawnerへ委譲し、GameModeは順序と成否だけを判断します。
	const UBoarGameInstance* Instance = GetGameInstance<UBoarGameInstance>();

	if (!BoarStageSpawner::SpawnConfiguredBoars(GetWorld(), StageConfig)
		|| !BoarStageSpawner::SpawnConfiguredSpecialCoins(GetWorld(), StageConfig, SpecialCoinClass,
			Instance ? Instance->GetProgress() : nullptr))
		return FailInitialization(NSLOCTEXT("StageInit", "SpawnFailed", "ステージの配置を準備できませんでした。"));

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 3/4 檻・Boar・PlayerのHP・装備構成を初期化"));

	if (!InitializeStageActors())
		return false;

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 4/4 BeginPlayと導入演出の準備完了"));
	return true;
}

bool ABoarGameMode::ValidateStageSetup()
{
	// StageConfigの無い検証用マップでも、配置済みActorと既定の装備で遊べるようにする。
	if (!StageConfig)
		return true;
	if (StageConfig->StageId.IsNone() || StageConfig->TargetCaptureCount < 0)
		return FailInitialization(NSLOCTEXT("StageInit", "InvalidConfig", "ステージ設定が正しくありません。"));

	const auto* Instance = GetGameInstance<UBoarGameInstance>();
	if (!Instance || !Instance->IsProgressReady())
		return FailInitialization(NSLOCTEXT("StageInit", "ProgressUnavailable", "進行データを読み込めませんでした。"));

	return true;
}

bool ABoarGameMode::InitializeStageActors()
{
	// 個々の設定方法は担当APIへ委譲し、この関数は必須Actorの準備結果を集約する。
	int32 CageCount = 0, BoarCount = 0, PlayerCount = 0;

	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
	{
		It->InitializeForStage();
		++CageCount;
	}

	for (TActorIterator<ABoarBase> It(GetWorld()); It; ++It)
	{
		It->InitializeForStage();

		if (!It->IsCaptured())
			++BoarCount;
	}

	const auto Context = BoarGadgetLoadoutInitializer::ResolveContext(GetWorld());

	for (TActorIterator<ABoarPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->InitializeForPlay(Context))
			return FailInitialization(NSLOCTEXT("StageInit", "PlayerFailed", "プレイヤーの体力・装備を準備できませんでした。"));

		++PlayerCount;
	}

	if (StageConfig && PlayerCount == 0)
		return FailInitialization(NSLOCTEXT("StageInit", "NoPlayer", "プレイヤーを生成できませんでした。"));
	if (StageConfig && StageConfig->TargetCaptureCount > 0 &&
		(CageCount == 0 || BoarCount < StageConfig->TargetCaptureCount))
		return FailInitialization(NSLOCTEXT("StageInit", "UnreachableTarget", "捕獲目標に必要な檻・ボアが不足しています。"));

	return true;
}

bool ABoarGameMode::FailInitialization(const FText& Reason)
{
	InitializationError = Reason;
	UE_LOG(LogREBoarGetch, Error, TEXT("[StageInit] %s"), *Reason.ToString());
	return false;
}

void ABoarGameMode::EvaluateStageClearCondition()
{
	if (bStageClearRequested || StageConfig == nullptr)
		return;

	const int32 TargetCaptureCount = StageConfig->TargetCaptureCount;

	// 目標未設定の検証マップが開始直後にクリアしないよう、0以下は判定を無効にする。
	if (TargetCaptureCount <= 0 || CapturedBoarCount < TargetCaptureCount)
		return;

	RequestStageClear();
}

void ABoarGameMode::HandlePlayerDeath(ABoarPlayerCharacter* PlayerCharacter)
{
	(void)PlayerCharacter;
	RequestGameOver();
}

bool ABoarGameMode::IsStageProgressAllowed(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const ABoarGameMode* Mode = World ? World->GetAuthGameMode<ABoarGameMode>() : nullptr;
	return !Mode || Mode->CanAdvanceStage();
}

void ABoarGameMode::RefreshHousedBoarCount()
{
	if (!CanAdvanceStage())
		return;

	int32 Count = 0;

	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
		Count += It->GetCapturedBoarCount();

	for (auto It = HandledCapturedBoars.CreateIterator(); It; ++It)
		if (!It->IsValid() || !It->Get()->IsCaptured())
			It.RemoveCurrent();

	CapturedBoarCount = Count;
	StageRunData.CurrentHousedCount = Count;
	OnCapturedBoarCountChanged.Broadcast(Count, StageConfig ? StageConfig->TargetCaptureCount : 0);
	EvaluateStageClearCondition();
}

void ABoarGameMode::RequestStageClear()
{
	// 勝敗は収容数で確定する。残っている受信演出は終了遷移時に打ち切り、死亡要求よりClearを優先する。
	if (StageState == EBoarStageState::Playing && StageConfig && StageConfig->TargetCaptureCount > 0
		&& CapturedBoarCount >= StageConfig->TargetCaptureCount)
		bStageClearRequested = true;
}

void ABoarGameMode::RequestGameOver()
{
	if (StageState == EBoarStageState::Playing)
		bGameOverRequested = true;
}

void ABoarGameMode::HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || TickType == LEVELTICK_PauseTick)
		return;
	if (StageState == EBoarStageState::Playing)
		StageRunData.ClearTimeSeconds += DeltaSeconds;

	if (!PendingCapturedBoars.IsEmpty())
		ConfirmExpiredPendingCaptures(World->GetTimeSeconds());

	ResolveStageEnd();
}

void ABoarGameMode::ResolveStageEnd()
{
	// 要求の到着順で勝敗を決めず、フレーム終端でClear優先を一度だけ適用する。
	const EBoarStageState Next = ResolveBoarStageEnd(StageState, bStageClearRequested, bGameOverRequested);
	if (Next == StageState)
		return;

	// 捕獲演出の中断から確定処理に戻っても、勝敗決定後の収容数を変えないよう先に状態を確定する。
	StageState = Next;

	if (bWaitForStageEndPresentation)
	{
		// BPから同期で完了通知が来てもタイマーが残らないよう、演出イベントより先に予約する。
		GetWorldTimerManager().SetTimer(EndPresentationTimeoutHandle, this,
			&ABoarGameMode::HandleEndPresentationTimeout,
			FMath::Max(MinStagePresentationTimeoutSeconds, StageEndPresentationTimeoutSeconds), false);
	}

	if (UCapturePresentationComponent* Presentation = FindCapturePresentation(GetWorld()))
		Presentation->CancelPresentation();
	PendingCapturedBoars.Reset();
	SetStageActorsStopped(true);

	// Clear・GameOverの確定前に受け付けた説明を、終了演出・Result・GameOver画面へ持ち込まない（中断なので確認済みにはしない）。
	if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
		if (PC->Tutorial)
			PC->Tutorial->CancelAll(EBoarTutorialEndReason::StageEnded);

	if (StageState == EBoarStageState::Cleared)
	{
		// 収容数とClear判定に使ったCageの状態から、登録対象を保存より先に確定する。
		SnapshotHousedBoars();
		// 初回Clear報酬はNEW判定・保存（RetryClearSave内のFreezeRunResult）より先に確定し、探索用コインと同じ保存に含める。
		ConfirmFirstClearReward();
		RetryClearSave();
		OnStageCleared();

		// 勝利演出はClear専用です。完了時にComponentがCompleteStageEndPresentationを呼びます。
		// 確定済みの報酬IDを渡し、演出側で保存後のSaveDataから報酬を再判定させません。
		// BP側で独自演出を待つ設定（bWaitForStageEndPresentation）の場合はそちらを優先します。
		if (bUseStageClearPresentation && !bWaitForStageEndPresentation)
			if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
				if (PC->StageClearPresentation
					&& PC->StageClearPresentation->StartPresentation(StageRunData.FirstClearRewardCoinId))
					return;
	}
	else
	{
		// GameOverでは今回の未確定進行を破棄し、永続データには触れません。
		StageRunData = FStageRunData();
		OnGameOver();

		// GameOver演出もClearと同じ完了通知（CompleteStageEndPresentation）でUIへ進みます。
		// BP側で独自演出を待つ設定（bWaitForStageEndPresentation）の場合はそちらを優先します。
		if (bUseGameOverPresentation && !bWaitForStageEndPresentation)
			if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
				if (PC->GameOverPresentation && PC->GameOverPresentation->StartPresentation())
					return;
	}

	if (!bWaitForStageEndPresentation)
		CompleteStageEndPresentation();
}

bool ABoarGameMode::RetryClearSave()
{
	// 保存と演出は別の完了条件。再試行で成功した場合もResultは一度だけ表示する。
	if (StageState != EBoarStageState::Cleared)
		return false;
	if (!bClearSaveSucceeded)
	{
		UBoarGameInstance* Instance = GetGameInstance<UBoarGameInstance>();
		bClearSaveSucceeded = Instance && Instance->CommitClearedRun(StageRunData);
		if (!bClearSaveSucceeded) UE_LOG(LogREBoarGetch, Error,
			TEXT(
				"[Stage] Clear save pending. Configure BoarGameInstance / StageId or retry saving."
			));
	}

	if (bClearSaveSucceeded && bEndPresentationCompleted)
		CompleteStageEndPresentation();

	// Result表示後の再試行で保存できた場合は、Resultの警告を消して通常の操作へ戻す。
	if (bClearSaveSucceeded && bEndUIShown)
		if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
			PC->HandleClearSaveRecovered();

	return bClearSaveSucceeded;
}

void ABoarGameMode::CompleteStageIntroduction()
{
	// BPから早期・重複通知が来ても、準備失敗や終了済み状態をPlayingへ戻さない。
	if (!bStageInitializationComplete || StageState != EBoarStageState::Preparing)
		return;

	GetWorldTimerManager().ClearTimer(IntroductionTimeoutHandle);
	StageState = EBoarStageState::Playing;
	SetStageActorsStopped(false);

	// Stage BGMは開始演出が先に始めていなければPlaying開始からフェードインする。
	// Clear / GameOverでの停止・ジングルは各Presentation BP（StopStageBGM等）が担当する。
	StartStageBGM();
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] プレイ中: ステージ進行を有効化"));
	RefreshHousedBoarCount();

	// 開始演出（Skip・Retry・演出なしの即時開始を含む）の間に表示待ちになった説明を、Playingになった時点で出す。
	if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
		if (PC->TutorialPresenter)
			PC->TutorialPresenter->HandleGameplayStateChanged();
}

void ABoarGameMode::StartStageBGM()
{
	if (bStageBGMStarted || !StageConfig || !StageConfig->StageBGM)
		return;

	// Retryでも開始状態から鳴らすため頭から再生し直す（同じ曲が前のLevelから続いていても頭出し）。
	if (auto* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
	{
		Audio->ApplyLevelBGM(this, StageConfig->StageBGM, StageConfig->StageBGMFadeInSeconds, 0.0f, true);
		// 演出中に再生できなければ、Playing開始時にもう一度要求できるようにする。
		bStageBGMStarted = Audio->GetCurrentBGM() == StageConfig->StageBGM && Audio->IsBGMPlaying();
	}
}

void ABoarGameMode::CompleteStageEndPresentation()
{
	if (StageState != EBoarStageState::Cleared && StageState != EBoarStageState::GameOver)
		return;

	GetWorldTimerManager().ClearTimer(EndPresentationTimeoutHandle);
	bEndPresentationCompleted = true;

	// 保存に失敗してもResultは出す。警告と再試行・保存せず戻るの操作はResult側が持つ。
	if (bEndUIShown)
		return;

	ABoarPlayerController* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!PC)
		return;

	bEndUIShown = true;

	if (StageState == EBoarStageState::Cleared)
	{
		// 保存前の段階で失敗するとNEW判定が固定されていない。表示のために固定済み扱いにする（NEWは空のまま、保存もしない）。
		if (!StageRunData.bResultFrozen)
		{
			UE_LOG(LogREBoarGetch, Error, TEXT("[Stage] Clear結果を確定できなかったため、NEW表示なしでResultを出します（保存は失敗扱い）。"));
			StageRunData.bResultFrozen = true;
		}

		PC->HandleStageCleared(StageRunData, StageConfig->TargetCaptureCount, bClearSaveSucceeded);
	}
	else
		PC->HandleStageGameOver();
}

void ABoarGameMode::HandleIntroductionTimeout()
{
	if (!bStageInitializationComplete || StageState != EBoarStageState::Preparing)
		return;

	UE_LOG(LogREBoarGetch, Warning, TEXT("[Stage] 導入演出がタイムアウトしたため、ゲームを続行します。"));

	// 演出を先に片付け（見た目・カメラを戻し）、演出側から遅れて完了が届かないようにしてから開始する。
	if (auto* PC = Cast<ABoarPlayerController>(GetWorld()->GetFirstPlayerController()))
		if (PC->StageIntroductionPresentation)
			PC->StageIntroductionPresentation->CancelPresentation();

	OnStagePresentationTimedOut(true);
	CompleteStageIntroduction();
}

void ABoarGameMode::HandleEndPresentationTimeout()
{
	if (bEndPresentationCompleted || (StageState != EBoarStageState::Cleared && StageState !=
		EBoarStageState::GameOver))
		return;

	UE_LOG(LogREBoarGetch, Warning, TEXT("[Stage] 終了演出がタイムアウトしたため、終了UIへ進みます。"));
	OnStagePresentationTimedOut(false);
	CompleteStageEndPresentation();
}

void ABoarGameMode::SetStageActorsStopped(bool bStopped)
{
	UWorld* World = GetWorld();
	if (!World)
		return;

	if (ABoarPlayerController* PC = Cast<ABoarPlayerController>(World->GetFirstPlayerController()))
		PC->SetStageInputBlocked(bStopped);

	for (TActorIterator<ABoarPlayerCharacter> It(World); It; ++It)
		It->SetStageStopped(bStopped);

	for (TActorIterator<ABoarBase> It(World); It; ++It)
		It->SetStageStopped(bStopped);

	for (TActorIterator<ACage> It(World); It; ++It)
		It->SetStageStopped(bStopped);

	// Cooldownの正本は各PawnのGadgetComponent。装備していないガジェットのCooldownも一緒に止める。
	for (TActorIterator<APawn> It(World); It; ++It)
		if (UGadgetComponent* Gadgets = It->FindComponentByClass<UGadgetComponent>())
			Gadgets->SetCooldownsStopped(bStopped);

	// Componentを持たない所有者のガジェットは、従来どおりActor自身のTimerを止める。
	for (TActorIterator<AGadgetBase> It(World); It; ++It)
		It->SetStageStopped(bStopped);
}

bool ABoarGameMode::RecordSpecialCoin(FName CoinId)
{
	if (!CanAdvanceStage() || CoinId.IsNone() || StageRunData.SpecialCoinIds.Contains(CoinId))
		return false;

	StageRunData.SpecialCoinIds.Add(CoinId);
	// 今回の挑戦で取得が成立した通知（未保存。永続化はClear保存で行う）。
	OnSpecialCoinRecorded.Broadcast(CoinId);
	return true;
}

void ABoarGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(IntroductionTimeoutHandle);
	GetWorldTimerManager().ClearTimer(EndPresentationTimeoutHandle);
	FWorldDelegates::OnWorldTickEnd.Remove(WorldTickEndHandle);
	Super::EndPlay(EndPlayReason);
}
