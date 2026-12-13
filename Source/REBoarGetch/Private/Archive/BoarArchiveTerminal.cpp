#include "Archive/BoarArchiveTerminal.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Player/BoarPlayerController.h"
#include "Core/BoarFacilityGameMode.h"
#include "Engine/World.h"

ABoarArchiveTerminal::ABoarArchiveTerminal()
{
	Action = EHubPortalAction::Archive;
	bRequiresInteraction = true;
	TerminalVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TerminalVisual"));
	TerminalVisual->SetupAttachment(Trigger);
	TerminalVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TerminalVisual->SetCanEverAffectNavigation(false);
}

void ABoarArchiveTerminal::Interact(APlayerController* Controller)
{
	auto* PC = GetInteractingPlayer(Controller);
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>() : nullptr;
	if (!PC || !IsValid(Mode) || !Mode->bArchive)
		return;
	if (bDisplaySelection)
		PC->OpenArchiveDisplaySelection();
	else
		PC->OpenFacilityMenu(true);
}
