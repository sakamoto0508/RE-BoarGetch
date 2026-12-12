#include "Core/BoarCaptureResolution.h"
#include "REBoarGetch.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Item/HealPickup.h"
#include "Stage/StageRunData.h"
#include "EngineUtils.h"
#include "Engine/World.h"

ACage* BoarCaptureResolution::FindDestination(UWorld* World, const FVector& CaptureLocation)
{
	if (!World)
		return nullptr;

	ACage* NearestHealthy = nullptr;
	ACage* NearestDestroyed = nullptr;

	for (TActorIterator<ACage> It(World); It; ++It)
	{
		ACage*& Candidate = It->GetIsCageDestroyed() ? NearestDestroyed : NearestHealthy;
		const double Distance = FVector::DistSquared(CaptureLocation, It->GetActorLocation());

		// 同距離だけは既存Actorのパス順で安定化します。永続IDには使用しません。
		if (!Candidate || Distance < FVector::DistSquared(CaptureLocation, Candidate->GetActorLocation()) ||
			(Distance == FVector::DistSquared(CaptureLocation, Candidate->GetActorLocation()) &&
				It->GetPathName() < Candidate->GetPathName()))
			Candidate = *It;
	}

	return NearestHealthy ? NearestHealthy : NearestDestroyed;
}

void BoarCaptureResolution::Resolve(UWorld* World, ABoarBase* Boar, FStageRunData& Run,
                                    TSubclassOf<AHealPickup> HealPickupClass,
                                    float HealItemDropChance)
{
	if (!World || !IsValid(Boar))
		return;

	const FVector CaptureLocation = Boar->GetActorLocation();
	ACage* Destination = FindDestination(World, CaptureLocation);

	if (!Boar->BoarUniqueId.IsNone())
		Run.CapturedBoarUniqueIds.AddUnique(Boar->BoarUniqueId);
	else
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Stage] %s に永続的な BoarUniqueId がありません。"), *GetNameSafe(Boar));

	if (ACage* Cage = Destination)
		Cage->CollectBoar(Boar);
	else
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Stage] 檻が無いため、捕獲したBoarを解放します。"));
		Boar->ReleaseBoar();
	}

	// 回復アイテムは捕獲した場所で回収できるようにする。檻へ移した後の座標ではなく、上で控えた捕獲地点を使う。
	// FRandは[0, 1)なので「<」で比べる（確率0で出ず、1で必ず出る）。
	if (HealPickupClass && FMath::FRand() < HealItemDropChance)
		AHealPickup::SpawnDrop(World, HealPickupClass, CaptureLocation, Boar);
}
