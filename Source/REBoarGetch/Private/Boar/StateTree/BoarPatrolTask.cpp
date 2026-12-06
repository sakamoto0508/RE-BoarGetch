#include "Boar/StateTree/BoarPatrolTask.h"

#include "AIController.h"
#include "Boar/BoarBase.h"
#include "BoarPatrolLocation.h"
#include "Cage/Cage.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationSystem.h"

#include "StateTreeExecutionContext.h"
#include "StateTreeExecutionTypes.h"

namespace
{
	/** 1回の徘徊抽選で使う、檻1基の外周と壁のCollision。 */
	struct FPatrolCageObstacle
	{
		/** ボアを遮るCollisionを囲むワールド座標のBounds。 */
		FBox Bounds = FBox(ForceInit);

		/** 経路の確認に使う、ボアを遮るComponent。 */
		TInlineComponentArray<UPrimitiveComponent*> BlockingComponents;
	};

	/** NavMeshが檻の壁をまたぐ経路を返しても、徘徊中に壁へ向かわせない。 */
	bool DoesPathHitCage(const FNavigationPath& Path, const FPatrolCageObstacle& Cage,
		const FCollisionShape& CapsuleShape, const FVector& CapsuleHalfExtent)
	{
		const FBox SweepBounds = Cage.Bounds.ExpandBy(CapsuleHalfExtent);
		const FVector CenterOffset(0.0, 0.0, CapsuleHalfExtent.Z);
		const TArray<FNavPathPoint>& Points = Path.GetPathPoints();
		for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
		{
			const FVector Start = Points[PointIndex - 1].Location + CenterOffset;
			const FVector End = Points[PointIndex].Location + CenterOffset;
			if (!FMath::LineBoxIntersection(SweepBounds, Start, End, End - Start))
				continue;

			// 経路には候補地点の余白を適用しない。壁のそばを通る経路や檻の外側へ離れる移動は、実際の壁を避けられれば許可する。
			for (UPrimitiveComponent* Component : Cage.BlockingComponents)
			{
				FHitResult Hit;
				if (Component->SweepComponent(Hit, Start, End, FQuat::Identity, CapsuleShape))
					return true;
			}
		}

		return false;
	}
}

bool BoarPatrolLocation::IsWithinCageClearance(const FBox& CageBounds, const FVector& CandidateFeet,
	double BoarHeightCm, double ClearanceCm)
{
	// 檻と高さが重ならない別の段丘まで、平面距離だけで除外しない。
	if (CandidateFeet.Z > CageBounds.Max.Z || CandidateFeet.Z + BoarHeightCm < CageBounds.Min.Z)
		return false;

	const double DistanceX = FMath::Max3(CageBounds.Min.X - CandidateFeet.X, CandidateFeet.X - CageBounds.Max.X, 0.0);
	const double DistanceY = FMath::Max3(CageBounds.Min.Y - CandidateFeet.Y, CandidateFeet.Y - CageBounds.Max.Y, 0.0);
	return FMath::Square(DistanceX) + FMath::Square(DistanceY) <= FMath::Square(ClearanceCm);
}

EStateTreeRunStatus FStateTreeBoarPatrolTask::EnterState(
	FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;

	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	ABoarBase* Boar = Cast<ABoarBase>(InstanceData.NPC.Get());
	if (Boar == nullptr)
		return EStateTreeRunStatus::Failed;

	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(Boar->GetWorld());
	if (NavigationSystem == nullptr)
		return EStateTreeRunStatus::Failed;

	const FVector Origin = Boar->GetNavAgentLocation();
	ANavigationData* NavData = NavigationSystem->GetNavDataForProps(Boar->GetNavAgentPropertiesRef(), Origin);
	if (NavData == nullptr)
		return EStateTreeRunStatus::Failed;

	const UCapsuleComponent* Capsule = Boar->GetCapsuleComponent();
	const FCollisionShape CapsuleShape = Capsule->GetCollisionShape();
	const FVector CapsuleHalfExtent = CapsuleShape.GetExtent();
	const double BoarHeightCm = 2.0 * CapsuleHalfExtent.Z;
	const double ClearanceCm = CapsuleHalfExtent.X + FMath::Max(0.0f, CageClearanceCm);
	const ECollisionChannel BoarChannel = Capsule->GetCollisionObjectType();

	// 壁のCollisionがNavMeshに反映されない檻もある。毎候補・毎Tickの検索を避け、徘徊開始時に壁全体のBoundsを集める。
	TArray<FPatrolCageObstacle, TInlineAllocator<2>> CageObstacles;
	for (TActorIterator<ACage> It(Boar->GetWorld()); It; ++It)
	{
		const ACage* Cage = *It;
		if (Cage->GetIsCageDestroyed() || !Cage->GetActorEnableCollision())
			continue;

		FPatrolCageObstacle Obstacle;
		for (UPrimitiveComponent* Component : TInlineComponentArray<UPrimitiveComponent*>(Cage))
		{
			if (Component->IsQueryCollisionEnabled()
				&& Component->GetCollisionResponseToChannel(BoarChannel) == ECR_Block
				&& Capsule->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) == ECR_Block)
			{
				Obstacle.Bounds += Component->Bounds.GetBox();
				Obstacle.BlockingComponents.Add(Component);
			}
		}

		if (Obstacle.Bounds.IsValid)
			CageObstacles.Add(MoveTemp(Obstacle));
	}

	const AAIController* Controller = Cast<AAIController>(Boar->GetController());
	const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(*NavData, Controller,
		Controller ? Controller->GetDefaultNavigationFilterClass() : nullptr);
	const int32 MaxAttempts = FMath::Max(1, MaxPatrolLocationAttempts);
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		FNavLocation Candidate;
		if (!NavigationSystem->GetRandomReachablePointInRadius(Origin, PatrolRadius, Candidate, NavData, Filter))
			continue;

		// 現在地が檻に近くても、外へ出る目的地を選べるように候補地点だけを判定する。
		const bool bNearCage = CageObstacles.ContainsByPredicate([&](const FPatrolCageObstacle& Cage)
		{
			return BoarPatrolLocation::IsWithinCageClearance(Cage.Bounds, Candidate.Location, BoarHeightCm, ClearanceCm);
		});
		if (bNearCage)
			continue;

		if (!CageObstacles.IsEmpty())
		{
			FPathFindingQuery Query(Controller, *NavData, Origin, Candidate.Location, Filter);
			Query.SetAllowPartialPaths(false);
			const FPathFindingResult Result = NavigationSystem->FindPathSync(Query);
			if (!Result.IsSuccessful() || !Result.Path.IsValid())
				continue;

			const bool bHitsCage = CageObstacles.ContainsByPredicate([&](const FPatrolCageObstacle& Cage)
			{
				return DoesPathHitCage(*Result.Path, Cage, CapsuleShape, CapsuleHalfExtent);
			});
			if (bHitsCage)
				continue;
		}

		InstanceData.PatrolLocation = Candidate.Location;
		return EStateTreeRunStatus::Running;
	}

	// 有効な地点を選べなかった回は、後続のMove Toへ目的地を渡さず既存の失敗遷移に委ねる。
	return EStateTreeRunStatus::Failed;
}
