#include "Animation/AnimNotify_BoarFootstep.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Audio/BoarAudioTypes.h"
#include "Boar/BoarBase.h"
#include "Component/FootstepDustComponent.h"
#include "Component/PlayerFootstepAudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BoarPlayerCharacter.h"

void UAnimNotify_BoarFootstep::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	// Animation Editorのプレビューなどゲーム外では鳴らさない（音量設定を持つSubsystemが無いため）。
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld() || !World->GetGameInstance())
		return;

	ACharacter* Character = Cast<ACharacter>(MeshComp->GetOwner());
	if (!Character)
		return;

	// BlendSpaceの重なりで空中に残ったNotifyは鳴らさない。
	if (const UCharacterMovementComponent* Move = Character->GetCharacterMovement(); Move && !Move->IsMovingOnGround())
		return;

	// 走行の土煙（演出のみ）。足音の有無・音量設定とは独立に、所有者のComponentが条件（速度・種別・地面）を判定する。
	if (UFootstepDustComponent* Dust = Character->FindComponentByClass<UFootstepDustComponent>())
		Dust->HandleFootstep(MeshComp, FootBone);

	FVector Location = Character->GetActorLocation();
	if (!FootBone.IsNone() && MeshComp->DoesSocketExist(FootBone))
		Location = MeshComp->GetSocketLocation(FootBone);
	else if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		Location.Z -= Capsule->GetScaledCapsuleHalfHeight();

	// Playerは接地面ごとの音選び・重複防止の状態を持つComponentへ任せる（Notifyはキャラクターごとの状態を持たない）。
	if (Cast<ABoarPlayerCharacter>(Character))
	{
		if (UPlayerFootstepAudioComponent* FootstepAudio = Character->FindComponentByClass<UPlayerFootstepAudioComponent>())
			FootstepAudio->HandleFootstep(FootBone, Location, VolumeMultiplier);
		return;
	}

	const auto* Boar = Cast<ABoarBase>(Character);
	if (!Boar || Boar->IsCaptured())
		return;

	const FBoarArchetypeAudioSettings& BoarAudio = Boar->GetAudioSettings();
	if (!BoarAudio.Footstep)
		return;

	// 同じ音源の繰り返しが機械的に聞こえないよう、1歩ごとに音量とピッチを少し揺らす。全Boarで1つの乱数を共有し、Notifyは個体ごとの状態を持たない。
	static FRandomStream VariationStream(FPlatformTime::Cycles());
	const FBoarFootstepVariation Variation = MakeBoarFootstepVariation(BoarAudio, VolumeMultiplier, VariationStream);

	if (auto* Audio = World->GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
		Audio->PlayWorldSoundEffect(Character, BoarAudio.Footstep, Location, nullptr, BoarAudio.Attenuation,
			Variation.Volume, Variation.Pitch);
}

UAnimNotify_BoarFootstep::FBoarFootstepVariation UAnimNotify_BoarFootstep::MakeBoarFootstepVariation(
	const FBoarArchetypeAudioSettings& Audio, float VolumeMultiplier, FRandomStream& Stream)
{
	FBoarFootstepVariation Result;
	Result.Volume = Audio.FootstepVolume * VolumeMultiplier
		* Stream.FRandRange(Audio.FootstepVolumeVariation.Min, Audio.FootstepVolumeVariation.Max);
	Result.Pitch = Stream.FRandRange(Audio.FootstepPitchVariation.Min, Audio.FootstepPitchVariation.Max);
	return Result;
}

FString UAnimNotify_BoarFootstep::GetNotifyName_Implementation() const
{
	return FootBone.IsNone() ? TEXT("Footstep") : FString::Printf(TEXT("Footstep (%s)"), *FootBone.ToString());
}
