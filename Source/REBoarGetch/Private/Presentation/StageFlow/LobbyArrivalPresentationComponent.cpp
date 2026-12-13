#include "Presentation/StageFlow/LobbyArrivalPresentationComponent.h"

#include "REBoarGetch.h"
#include "Core/BoarGameMode.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationDirector.h"

#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"

ULobbyArrivalPresentationComponent::ULobbyArrivalPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ABoarPlayerController* ULobbyArrivalPresentationComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

ELobbyArrivalSource ULobbyArrivalPresentationComponent::ResolveSource() const
{
	const UWorld* World = GetWorld();
	const AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	// ステージでは開始演出（UStageIntroductionPresentationComponent）が転送を担当するため、ここでは扱わない。
	if (!GameMode || Cast<ABoarGameMode>(GameMode))
		return ELobbyArrivalSource::None;

	return BoarLobbyArrival::ParseTravelOptions(GameMode->OptionsString);
}

void ULobbyArrivalPresentationComponent::BeginPlay()
{
	Super::BeginPlay();

	const ABoarPlayerController* PC = GetController();
	if (!bEnabled || !PC || !PC->IsLocalController())
		return;

	Source = ResolveSource();
	if (Source == ELobbyArrivalSource::None)
		return;

	// OwnerのBeginPlayはこのComponentのBeginPlayの後で入力状態を初期化する（RestoreGameplayInputState）。
	// ここでロックすると初期化でフラグだけが戻り、移動入力のIgnoreが残るため、次のTick（最初の描画の前）で開始する。
	StartTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ULobbyArrivalPresentationComponent::StartPresentation));
}

void ULobbyArrivalPresentationComponent::CancelPresentation()
{
	// Level遷移・PIE終了では完了を待たず、Directorを破棄して入力ロックを戻す。
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(StartTimer);

	auto* Cancelled = DetachDirector(Director);
	EndPresentation();
	DestroyDirector(Cancelled);
}

void ULobbyArrivalPresentationComponent::StartPresentation()
{
	if (bStartAttempted)
		return;
	bStartAttempted = true;

	ABoarPlayerController* PC = GetLocalPresentationController();
	if (!DirectorClass || !PC || !IsValid(PC->GetPawn()))
	{
		if (!DirectorClass)
			UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] DirectorClass が未設定のため、演出なしで開始します。"));
		return;
	}

	const auto Spawn = SpawnDirector(DirectorClass, Director, true);
	// 生成中に中断された要求からは、後続の処理を開始しない。
	if (Spawn == EBoarDirectorSpawn::Interrupted)
		return;
	if (Spawn == EBoarDirectorSpawn::Failed)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] 演出Directorを生成できないため、演出なしで開始します。"));
		return;
	}

	Director->SetArrivalSource(Source);

	// Directorが開始直後に完了しても解除できるよう、ロックと再生状態を先に立てる。
	bActive = true;
	if (!bInputLocked)
	{
		bInputLocked = true;
		PC->ChangeArrivalInputLock(true);
		if (!IsValid(this) || !bActive)
			return;
	}
	GetWorld()->GetTimerManager().SetTimer(TimeoutTimer, FTimerDelegate::CreateUObject(this, &ULobbyArrivalPresentationComponent::HandleTimeout),
		TimeoutSeconds, false);

	const auto Result = FinishDirectorSpawn(Director);
	if (Result == EBoarDirectorSpawn::Interrupted)
		return;
	if (Result == EBoarDirectorSpawn::Failed)
	{
		CancelPresentation();
		return;
	}

	BeginPlayback(PC, this, Director, &ULobbyArrivalPresentationComponent::FinishFromDirector);
}

void ULobbyArrivalPresentationComponent::FinishFromDirector(TWeakObjectPtr<ALobbyArrivalPresentationDirector> FinishedDirector)
{
	if (!FinishedDirector.IsValid() || FinishedDirector.Get() != Director)
		return;

	// Directorは完了後に自分で破棄される。参照を先に外してから解除する。
	DetachDirector(Director);
	EndPresentation();
}

void ULobbyArrivalPresentationComponent::HandleTimeout()
{
	if (!bActive)
		return;
	UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] %.1f秒以内に完了しなかったため、演出を打ち切って操作を開始します。"), TimeoutSeconds);

	CancelPresentation();
}

void ULobbyArrivalPresentationComponent::EndPresentation()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(TimeoutTimer);

	bActive = false;
	if (bInputLocked)
	{
		bInputLocked = false;
		if (ABoarPlayerController* PC = GetController(); IsValid(PC))
			PC->ChangeArrivalInputLock(false);
	}
}
