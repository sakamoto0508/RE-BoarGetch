#include "Component/StageIntroductionPresentationComponent.h"

#include "REBoarGetch.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageIntroductionPresentationDirector.h"
#include "Presentation/StageIntroductionTimeline.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"

void UStageIntroductionPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// Level遷移・PIE終了ではGameplayを開始せず、演出だけを片付ける。
	CancelPresentation();
	Super::EndPlay(Reason);
}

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

	auto* PC = Cast<ABoarPlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController() || !PC->GetPawn())
		return false;

	Mode = ResolveMode();

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// BeginPresentationより先にモードを渡すため、BeginPlayを遅らせて生成する。
	Params.bDeferConstruction = true;
	Director = GetWorld()->SpawnActor<AStageIntroductionPresentationDirector>(DirectorClass, FTransform::Identity, Params);
	if (!Director)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageIntro] 演出Directorを生成できないため、演出なしで開始します。"));
		return false;
	}

	Director->SetIntroductionMode(Mode);
	// FinishSpawningはBPのConstructionとBeginPlayを実行するため、中断を受けられる状態にしてから呼ぶ。
	State = EStageIntroductionRequestState::Playing;
	const TWeakObjectPtr<AStageIntroductionPresentationDirector> Starting(Director.Get());
	Director->FinishSpawning(FTransform::Identity);
	// Construction中に中断・再開された場合、元の開始処理で新しいDirectorを操作しません。
	if (Starting != TWeakObjectPtr<AStageIntroductionPresentationDirector>(Director.Get()))
		return IsValid(Director) && State == EStageIntroductionRequestState::Playing;
	if (!Starting.IsValid() || State != EStageIntroductionRequestState::Playing)
	{
		CancelPresentation();
		return false;
	}

	Director->BeginPresentation(PC, FSimpleDelegate::CreateUObject(
		this, &UStageIntroductionPresentationComponent::FinishFromDirector, TWeakObjectPtr<AStageIntroductionPresentationDirector>(Director.Get())));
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

	// Gameplayの開始（入力・Timer・AI）はGameModeだけが行う。Directorはタイトルの余韻を出した後に自分で消える。
	if (ABoarGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		GameMode->CompleteStageIntroduction();
}

void UStageIntroductionPresentationComponent::CancelPresentation()
{
	AStageIntroductionPresentationDirector* CancelledDirector = Director;
	Director = nullptr;

	// Destroy中のコールバックが完了を通知しても、Gameplayを開始しないよう先に再生状態を解除する。
	if (State == EStageIntroductionRequestState::Playing)
		State = EStageIntroductionRequestState::Idle;

	if (IsValid(CancelledDirector))
		CancelledDirector->Destroy();
}
