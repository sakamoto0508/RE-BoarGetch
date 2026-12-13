#include "Stage/BoarFacilityInteraction.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void BoarFacilityInteraction::ConfigurePawnTrigger(UBoxComponent& Trigger)
{
	Trigger.SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger.SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger.SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

APlayerController* BoarFacilityInteraction::GetLocalPlayer(const AActor* Other)
{
	const auto* Pawn = Cast<APawn>(Other);
	auto* PC = IsValid(Pawn) ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	return IsValid(PC) && PC->IsLocalController() ? PC : nullptr;
}

bool BoarFacilityInteraction::IsLocalPlayerInRange(const APlayerController* Controller, const UBoxComponent* Trigger)
{
	if (!IsValid(Controller) || !Controller->IsLocalController() || !IsValid(Trigger))
		return false;

	// 候補抽出後に操作対象のPawnが変わることがあるため、Overlap開始時の参照は保持しない。
	const APawn* Pawn = Controller->GetPawn();
	return IsValid(Pawn) && Trigger->IsOverlappingActor(Pawn);
}

void BoarFacilityInteraction::PlayPortalSound(AActor& Facility, EBoarPortalSound Sound)
{
	if (auto* Audio = UGameInstance::GetSubsystem<UBoarAudioManagerSubsystem>(Facility.GetGameInstance()))
		Audio->PlayPortalSound(&Facility, Sound);
}
