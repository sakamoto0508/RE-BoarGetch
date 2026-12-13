#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"

#include "REBoarGetch.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageFlow/StageIntroductionPresentationDirector.h"
#include "Presentation/StageFlow/StageIntroductionTimeline.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"

EStageIntroductionMode UStageIntroductionPresentationComponent::ResolveMode() const
{
	const UWorld* World = GetWorld();
	const ABoarGameMode* GameMode = World ? World->GetAuthGameMode<ABoarGameMode>() : nullptr;

	// Retryは遷移オプションでだけ伝わる（Map再読込で状態が残らないため）。
	const bool bRetry = GameMode
		&& UGameplayStatics::ParseOption(GameMode->OptionsString, BoarStageIntroduction::TravelOptionKey)
			== BoarStageIntroduction::RetryOptionValue;

	// 訪問履歴は保存していないため、クリア済みかどうかを再プレイの判定に使う（SaveDataは読むだけ）。
	const UStageConfig* Config = GameMode ? GameMode->GetStageConfig() : nullptr;
	const UBoarGameInstance* Instance = World ? World->GetGameInstance<UBoarGameInstance>() : nullptr;
	const UBoarSaveGame* Progress = Instance && Instance->IsProgressReady() ? Instance->GetProgress() : nullptr;
	const bool bCleared = Config && Progress && Progress->ClearedStageIds.Contains(Config->StageId);

	return FStageIntroductionTimeline::ResolveMode(bRetry, bCleared);
}

bool UStageIntroductionPresentationComponent::StartPresentation()
{
	// 1回のStageで開始できるのは1度だけ。開始できなければ呼び出し側がすぐGameplayを開始する。
	if (!bEnabled || !DirectorClass || State != EStageIntroductionRequestState::Idle)
		return false;

	auto* PC = GetLocalPresentationController();
	if (!PC || !IsValid(PC->GetPawn()))
		return false;

	Mode = ResolveMode();

	const auto Spawn = SpawnDirector(DirectorClass, Director, true);
	// 中断を生成失敗として扱うと、呼び出し元が古い要求でゲーム進行を再開してしまう。
	if (Spawn == EBoarDirectorSpawn::Interrupted)
		return true;
	if (Spawn == EBoarDirectorSpawn::Failed)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageIntro] 演出Directorを生成できないため、演出なしで開始します。"));
		return false;
	}

	Director->SetIntroductionMode(Mode);
	// FinishSpawningはBPのConstructionとBeginPlayを実行するため、中断を受けられる状態にしてから呼ぶ。
	State = EStageIntroductionRequestState::Playing;
	const auto Result = FinishDirectorSpawn(Director);
	if (Result == EBoarDirectorSpawn::Interrupted)
		return true;
	if (Result == EBoarDirectorSpawn::Failed)
	{
		CancelPresentation();
		return false;
	}

	BeginPlayback(PC, this, Director, &UStageIntroductionPresentationComponent::FinishFromDirector);
	return true;
}

bool UStageIntroductionPresentationComponent::RequestSkip()
{
	return bAllowSkip && State == EStageIntroductionRequestState::Playing && IsValid(Director) && Director->RequestSkip();
}

void UStageIntroductionPresentationComponent::FinishFromDirector(TWeakObjectPtr<AStageIntroductionPresentationDirector> Source)
{
	if (Source.IsValid() && Source.Get() == Director)
		Finish();
}

void UStageIntroductionPresentationComponent::Finish()
{
	if (State != EStageIntroductionRequestState::Playing)
		return;

	State = EStageIntroductionRequestState::Finished;
	StopWatching(Director);

	// Gameplayの開始（入力・Timer・AI）はGameModeだけが行う。Directorはタイトルの余韻を出した後に自分で消える。
	if (ABoarGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		GameMode->CompleteStageIntroduction();
}

void UStageIntroductionPresentationComponent::CancelPresentation()
{
	auto* CancelledDirector = DetachDirector(Director);

	// Destroy中のコールバックが完了を通知しても、Gameplayを開始しないよう先に再生状態を解除する。
	if (State == EStageIntroductionRequestState::Playing)
		State = EStageIntroductionRequestState::Idle;

	DestroyDirector(CancelledDirector);
}
