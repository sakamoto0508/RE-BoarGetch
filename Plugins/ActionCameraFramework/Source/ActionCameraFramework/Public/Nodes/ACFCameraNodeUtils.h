#pragma once

#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "Nodes/ACFCameraTargetGroup.h"
#include "Nodes/ACFCameraNode_LookAt.h"
#include "ACFCameraNode.h"

/** 組み込みのノードが共有する小さな補助関数。 */
namespace ACFNodes
{
	/** ノードの実行時の状態への型付きのアクセス。無い・別の型なら null。 */
	template <typename T>
	T* GetState(FInstancedStruct* RuntimeState)
	{
		return RuntimeState ? RuntimeState->GetMutablePtr<T>() : nullptr;
	}

	/** Aim のノードが狙う対象（Look At の対象、Follow の対象、Target Group の中心）を追跡する。 */
	inline bool TrackAimSource(FACFCameraTargetTrackingState& State, const FACFCameraNodeContext& Context, EACFCameraLookAtSource Source,
		const FACFCameraTargetMotionSettings& Motion, FACFCameraTrackedTarget& Out)
	{
		if (Source == EACFCameraLookAtSource::TargetGroup)
		{
			FVector Center;
			const bool bValid = ACFTargetGroup::ComputeGroupCenter(Context.Request.TargetGroup, Center);
			return State.TrackPoint(bValid, FTransform(Center), Motion, Context.GetDeltaTime(), false, Out);
		}
		const FACFCameraTarget& Target = Source == EACFCameraLookAtSource::FollowTarget ? Context.Request.FollowTarget : Context.Request.LookAtTarget;
		return State.Track(Target, Motion, Context.GetDeltaTime(), Out);
	}

	inline FVector ApplyOffset(const FVector& Base, const FQuat& TargetRotation, const FVector& Offset, EACFCameraOffsetSpace Space)
	{
		return Space == EACFCameraOffsetSpace::TargetLocal ? Base + TargetRotation.RotateVector(Offset) : Base + Offset;
	}
}
