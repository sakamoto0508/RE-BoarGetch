#include "Presentation/Common/BoarPresentationComponentBase.h"

#include "Engine/World.h"
#include "Player/BoarPlayerController.h"

ABoarPlayerController* UBoarPresentationComponentBase::GetLocalPresentationController() const
{
	auto* PC = Cast<ABoarPlayerController>(GetOwner());
	return !bEndingPlay && !bSpawning && IsValid(this) && IsValid(PC) && PC->IsLocalController() && GetWorld()
		? PC : nullptr;
}

ABoarPresentationDirector* UBoarPresentationComponentBase::SpawnTransientDirector(UClass* Class, bool bDeferred)
{
	auto* PC = GetLocalPresentationController();
	if (!PC || !Class || Class->HasAnyClassFlags(CLASS_Abstract))
		return nullptr;

	TGuardValue<bool> Guard(bSpawning, true);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = bDeferred;
	return GetWorld()->SpawnActor<ABoarPresentationDirector>(Class, FTransform::Identity, Params);
}

EBoarDirectorSpawn UBoarPresentationComponentBase::FinishDirectorSpawn(ABoarPresentationDirector* Starting)
{
	const uint64 Request = Revision;
	if (!IsValid(Starting))
		return EBoarDirectorSpawn::Failed;
	Starting->FinishSpawning(FTransform::Identity);
	if (!IsValid(this) || Request != Revision || bEndingPlay)
		return EBoarDirectorSpawn::Interrupted;
	return IsValid(Starting) && IsValid(GetOwner()) ? EBoarDirectorSpawn::Ready : EBoarDirectorSpawn::Failed;
}

void UBoarPresentationComponentBase::StopWatching(ABoarPresentationDirector* Current)
{
	if (PrimaryComponentTick.bCanEverTick)
		SetComponentTickEnabled(false);
	if (IsValid(Current))
		Current->OnFinished.Unbind();
}

void UBoarPresentationComponentBase::DestroyDirector(ABoarPresentationDirector* Previous)
{
	if (IsValid(Previous) && !Previous->IsActorBeingDestroyed())
		Previous->Destroy();
}

void UBoarPresentationComponentBase::EndPlay(const EEndPlayReason::Type Reason)
{
	bEndingPlay = true;
	CancelPresentation();
	Super::EndPlay(Reason);
}
