#include "UI/StageSelect/StageDioramaCache.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/StageSelect/BoarStagePreviewActor.h"

namespace
{
	/** ミニチュア撮影用Actorを置く画面外の位置（cm）。 */
	const FVector PreviewActorSpawnLocation(0, 0, -100000);
}

UMaterialInstanceDynamic* FStageDioramaCache::GetOrCreate(UWorld* World, UObject& BrushOuter, FName StageId,
	const TSoftClassPtr<ABoarStagePreviewActor>& PreviewClass, UMaterialInterface* PreviewMaterial)
{
	if (!World || CachedWorld.Get() != World)
	{
		Release();
		CachedWorld = World;
	}

	if (!World || PreviewClass.IsNull() || !PreviewMaterial)
		return nullptr;

	if (const FStageDioramaEntry* Existing = Entries.Find(StageId); Existing && Existing->Actor.IsValid())
		return Existing->Brush.Get();

	Entries.Remove(StageId);
	UClass* Class = PreviewClass.LoadSynchronous();
	if (!Class)
		return nullptr;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABoarStagePreviewActor* Actor = World->SpawnActor<ABoarStagePreviewActor>(Class, PreviewActorSpawnLocation,
		FRotator::ZeroRotator, Params);
	if (!Actor)
		return nullptr;

	UTextureRenderTarget2D* Target = Actor->CreatePreview();
	UMaterialInstanceDynamic* Brush = Target ? UMaterialInstanceDynamic::Create(PreviewMaterial, &BrushOuter) : nullptr;
	if (!Brush)
	{
		Actor->Destroy();
		return nullptr;
	}

	Brush->SetTextureParameterValue(TEXT("PreviewTexture"), Target);
	FStageDioramaEntry& Entry = Entries.Add(StageId);
	Entry.Actor = Actor;
	Entry.Brush = Brush;
	return Brush;
}

void FStageDioramaCache::Retain(TFunctionRef<bool(FName)> IsVisible)
{
	TArray<TWeakObjectPtr<ABoarStagePreviewActor>> Removed;
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		if (!It.Value().Actor.IsValid() || !IsVisible(It.Key()))
		{
			Removed.Add(It.Value().Actor);
			It.RemoveCurrent();
		}
	}

	// 破棄通知から参照されても解放済みの組を再利用しないよう、削除を確定してからActorを破棄します。
	for (const auto& Actor : Removed)
		if (ABoarStagePreviewActor* Preview = Actor.Get())
			Preview->Destroy();
}

void FStageDioramaCache::SetActiveStage(FName StageId) const
{
	for (const auto& Pair : Entries)
		if (ABoarStagePreviewActor* Actor = Pair.Value.Actor.Get())
			Actor->SetTurntableActive(!StageId.IsNone() && Pair.Key == StageId);
}

bool FStageDioramaCache::OwnsBrush(const UObject* Resource) const
{
	if (Resource)
		for (const auto& Pair : Entries)
			if (Pair.Value.Brush == Resource)
				return true;
	return false;
}

void FStageDioramaCache::Release()
{
	CachedWorld.Reset();
	Retain([](FName) { return false; });
}
