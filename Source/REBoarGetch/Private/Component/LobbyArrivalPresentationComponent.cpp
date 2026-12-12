#include "Component/LobbyArrivalPresentationComponent.h"

#include "REBoarGetch.h"
#include "Core/BoarGameMode.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/LobbyArrivalPresentationDirector.h"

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

void ULobbyArrivalPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// Level遷移・PIE終了では完了を待たず、Directorを破棄して入力ロックを戻す。
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(StartTimer);

	ALobbyArrivalPresentationDirector* Cancelled = Director;
	Director = nullptr;
	EndPresentation();
	if (IsValid(Cancelled))
		Cancelled->Destroy();

	Super::EndPlay(Reason);
}

void ULobbyArrivalPresentationComponent::StartPresentation()
{
	if (bStartAttempted)
		return;
	bStartAttempted = true;

	ABoarPlayerController* PC = GetController();
	if (!DirectorClass || !PC || !PC->GetPawn())
	{
		if (!DirectorClass)
			UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] DirectorClass が未設定のため、演出なしで開始します。"));
		return;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// BeginPresentationより先に経路を渡すため、BeginPlayを遅らせて生成する。
	Params.bDeferConstruction = true;
	Director = GetWorld()->SpawnActor<ALobbyArrivalPresentationDirector>(DirectorClass, FTransform::Identity, Params);
	if (!Director)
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
		PC->SetStageInputBlocked(true);
	}
	GetWorld()->GetTimerManager().SetTimer(TimeoutTimer, FTimerDelegate::CreateUObject(this, &ULobbyArrivalPresentationComponent::HandleTimeout),
		TimeoutSeconds, false);

	const TWeakObjectPtr<ALobbyArrivalPresentationDirector> Starting(Director.Get());
	Director->FinishSpawning(FTransform::Identity);
	// BPのConstruction・BeginPlayから中断された場合は、残りを始めない。
	if (!Starting.IsValid() || Starting.Get() != Director)
	{
		EndPresentation();
		return;
	}

	Director->BeginPresentation(PC, FSimpleDelegate::CreateUObject(this, &ULobbyArrivalPresentationComponent::FinishFromDirector, Starting));
}

void ULobbyArrivalPresentationComponent::FinishFromDirector(TWeakObjectPtr<ALobbyArrivalPresentationDirector> FinishedDirector)
{
	if (!FinishedDirector.IsValid() || FinishedDirector.Get() != Director)
		return;

	// Directorは完了後に自分で破棄される。参照を先に外してから解除する。
	Director = nullptr;
	EndPresentation();
}

void ULobbyArrivalPresentationComponent::HandleTimeout()
{
	UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] %.1f秒以内に完了しなかったため、演出を打ち切って操作を開始します。"), TimeoutSeconds);

	ALobbyArrivalPresentationDirector* Cancelled = Director;
	Director = nullptr;
	EndPresentation();
	if (IsValid(Cancelled))
		Cancelled->Destroy();
}

void ULobbyArrivalPresentationComponent::EndPresentation()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(TimeoutTimer);

	bActive = false;
	if (bInputLocked)
	{
		bInputLocked = false;
		if (ABoarPlayerController* PC = GetController())
			PC->SetStageInputBlocked(false);
	}
}
