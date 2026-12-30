#include "Rendering/RetroRenderWorldSubsystem.h"
#include "Rendering/RetroRenderActor.h"
#include "Rendering/RetroRenderComponent.h"
#include "Rendering/RetroRenderSettings.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogRetroAutoApply, Log, All);

URetroRenderSettings::URetroRenderSettings() = default;

bool URetroRenderWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URetroRenderWorldSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	const URetroRenderSettings* Settings = GetDefault<URetroRenderSettings>();
	if (!Settings->bAutoApplyInGame || World.GetNetMode() == NM_DedicatedServer) return;
	// PIEのPackage名にはUEDPIE_N_が付くため、外して元のMap名で比べる。
	const FString MapPackage = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	for (const FSoftObjectPath& Excluded : Settings->ExcludedMaps)
	{
		if (Excluded.GetLongPackageName() == MapPackage) return;
	}
	if (URetroRenderComponent::FindWorldOwner(&World))
	{
		UE_LOG(LogRetroAutoApply, Log, TEXT("%s has its own Retro Render actor; project default not applied."), *MapPackage);
		return;
	}
	if (!SpawnRenderer(Settings->DefaultPreset, Settings->bDefaultCRTOverlay)) return;
	UE_LOG(LogRetroAutoApply, Log, TEXT("%s: project default %s%s applied."), *MapPackage, *RetroPresetName(Settings->DefaultPreset),
		Settings->bDefaultCRTOverlay ? TEXT(" + CRT") : TEXT(""));
}

ARetroRenderActor* URetroRenderWorldSubsystem::SpawnRenderer(ERetroRenderPreset Preset, bool bCRTOverlay)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	FActorSpawnParameters Params;
	Params.Name = TEXT("RetroRender_ProjectDefault");
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	Params.ObjectFlags |= RF_Transient;
	Params.bDeferConstruction = true;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARetroRenderActor* Actor = World->SpawnActor<ARetroRenderActor>(ARetroRenderActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor) return nullptr;
	Actor->FinishSpawning(FTransform::Identity);
	// ComponentはFinishSpawningより前に登録され、ARetroRenderActorの既定（PS1）で始まっているので、ここで設定し直す。
	Actor->Renderer->SetPreset(Preset);
	Actor->Renderer->SetCRTOverlay(bCRTOverlay);
	AutoActor = Actor;
	return Actor;
}

URetroRenderComponent* URetroRenderWorldSubsystem::GetRenderer() const
{
	return URetroRenderComponent::FindWorldOwner(GetWorld());
}

URetroRenderComponent* URetroRenderWorldSubsystem::GetOrCreateRenderer()
{
	if (URetroRenderComponent* Existing = GetRenderer()) return Existing;
	return SpawnRenderer(ERetroRenderPreset::OFF, false) ? GetRenderer() : nullptr;
}

void URetroRenderWorldSubsystem::EnableRetroRender(ERetroRenderPreset Preset, bool bCRTOverlay)
{
	URetroRenderComponent* Renderer = GetOrCreateRenderer();
	if (!Renderer) return;
	Renderer->SetPreset(Preset);
	Renderer->SetCRTOverlay(bCRTOverlay);
	Renderer->SetRetroEnabled(true);
}

void URetroRenderWorldSubsystem::DisableRetroRender()
{
	if (URetroRenderComponent* Renderer = GetRenderer()) Renderer->SetRetroEnabled(false);
}
