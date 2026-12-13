#include "Presentation/Common/PresentationMontage.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"

FName FPresentationMontage::GetSlotName(const UAnimMontage& Montage)
{
	return Montage.SlotAnimTracks.IsEmpty() ? NAME_None : Montage.SlotAnimTracks[0].SlotName;
}

UAnimSequenceBase* FPresentationMontage::GetFallbackSequence(const UAnimMontage& Montage, UAnimSequenceBase* Preferred)
{
	if (Preferred)
		return Preferred;

	if (Montage.SlotAnimTracks.IsEmpty() || Montage.SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
		return nullptr;

	return Montage.SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference();
}

UAnimSequenceBase* FPresentationMontage::SwitchToSingleNodeIfSlotInactive(USkeletalMeshComponent& Mesh, UAnimMontage& Montage,
	UAnimSequenceBase* Preferred, float PlayRate)
{
	UAnimInstance* Anim = Mesh.GetAnimInstance();
	UAnimSequenceBase* Sequence = GetFallbackSequence(Montage, Preferred);
	if (!Anim || !Sequence || Anim->GetSlotNodeGlobalWeight(GetSlotName(Montage)) > KINDA_SMALL_NUMBER)
		return nullptr;

	const float Position = Anim->Montage_GetPosition(&Montage);
	Anim->Montage_Stop(0.f, &Montage);
	Mesh.PlayAnimation(Sequence, false);
	Mesh.SetPosition(Position, false);
	Mesh.SetPlayRate(PlayRate);
	return Sequence;
}

void FPresentationMontage::Stop(USkeletalMeshComponent& Mesh, UAnimMontage* Montage, bool bSingleNode, bool bMontageStarted,
	float BlendOutTime)
{
	if (bSingleNode)
	{
		if (Mesh.GetAnimationMode() == EAnimationMode::AnimationSingleNode)
		{
			Mesh.SetAnimationMode(EAnimationMode::AnimationBlueprint);
		}
	}
	else if (UAnimInstance* Anim = Mesh.GetAnimInstance(); Anim && Montage && bMontageStarted && Anim->Montage_IsActive(Montage))
	{
		Anim->Montage_Stop(BlendOutTime, Montage);
	}
}
