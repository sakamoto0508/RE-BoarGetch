#include "Component/PlayerFootstepAudioComponent.h"

#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Audio/BoarAudioTypes.h"
#include "Core/BoarGameMode.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/BoarPlayerCharacter.h"
#include "Sound/SoundBase.h"

UPlayerFootstepAudioComponent::UPlayerFootstepAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerFootstepAudioComponent::BeginPlay()
{
	Super::BeginPlay();

	// 複数のPlayer・Retryで同じ並びにならないよう、生成ごとに種を変える。
	VariationStream.GenerateNewSeed();
}

const ABoarPlayerCharacter* UPlayerFootstepAudioComponent::GetOwnerPlayer() const
{
	return Cast<ABoarPlayerCharacter>(GetOwner());
}

const FBoarFootstepSurfaceSound* UPlayerFootstepAudioComponent::FindSurfaceSound(const FBoarPlayerAudioSettings& Settings, EPhysicalSurface Surface)
{
	if (Surface == SurfaceType_Default)
		return nullptr;

	const FBoarFootstepSurfaceSound* Found = Settings.SurfaceFootsteps.FindByPredicate(
		[Surface](const FBoarFootstepSurfaceSound& Entry) { return Entry.Surface == Surface; });

	// 音源を差し込む前の空の項目は「未設定」として既定の足音へ回す。
	if (!Found || !Found->Sounds.ContainsByPredicate([](const TObjectPtr<USoundBase>& Sound) { return Sound != nullptr; }))
		return nullptr;

	return Found;
}

int32 UPlayerFootstepAudioComponent::PickVariationIndex(int32 NumCandidates, int32 PreviousIndex, FRandomStream& Stream)
{
	if (NumCandidates <= 0)
		return INDEX_NONE;

	if (NumCandidates == 1 || !FMath::IsWithin(PreviousIndex, 0, NumCandidates))
		return Stream.RandRange(0, NumCandidates - 1);

	// 直前の番号を除いたNumCandidates-1個から選び、直前以降を1つずらして元の番号へ戻す（再抽選のループを避ける）。
	const int32 Index = Stream.RandRange(0, NumCandidates - 2);
	return Index >= PreviousIndex ? Index + 1 : Index;
}

FPlayerFootstepSurface UPlayerFootstepAudioComponent::ResolveSurfaceAt(const FVector& FootLocation) const
{
	FPlayerFootstepSurface Result;
	const UWorld* World = GetWorld();
	const ABoarPlayerCharacter* Player = GetOwnerPlayer();
	if (!World || !Player)
		return Result;

	const FBoarPlayerAudioSettings& Settings = Player->GetPlayerAudio();
	if (Settings.FootstepTraceObjectTypes.IsEmpty())
		return Result;

	// 面ごとのMaterialを得るためComplexで当てる。Player自身と装備中のGadget（取り付いたActor）は地面ではない。
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerFootstepSurface), true, Player);
	Query.bReturnPhysicalMaterial = true;
	TArray<AActor*> AttachedActors;
	Player->GetAttachedActors(AttachedActors, true, true);
	Query.AddIgnoredActors(AttachedActors);

	const FVector Start = FootLocation + FVector(0.0, 0.0, Settings.FootstepTraceStartOffset);
	const FVector End = FootLocation - FVector(0.0, 0.0, Settings.FootstepTraceDistance);
	FHitResult Hit;
	if (!World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(Settings.FootstepTraceObjectTypes), Query))
		return Result;

	Result.Surface = UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get());
	Result.Source = Result.Surface == SurfaceType_Default
		? EPlayerFootstepSurfaceSource::NoPhysicalMaterial
		: EPlayerFootstepSurfaceSource::PhysicalMaterial;
	return Result;
}

USoundBase* UPlayerFootstepAudioComponent::SelectSound(const FBoarPlayerAudioSettings& Settings, const FBoarFootstepSurfaceSound* SurfaceSound, EPhysicalSurface Surface)
{
	if (!SurfaceSound)
		return Settings.Footstep;

	TArray<USoundBase*, TInlineAllocator<8>> Candidates;
	for (const TObjectPtr<USoundBase>& Sound : SurfaceSound->Sounds)
	{
		if (Sound)
			Candidates.Add(Sound);
	}

	int32& PreviousIndex = LastVariationBySurface.FindOrAdd(static_cast<uint8>(Surface), INDEX_NONE);
	PreviousIndex = PickVariationIndex(Candidates.Num(), PreviousIndex, VariationStream);
	return Candidates.IsValidIndex(PreviousIndex) ? Candidates[PreviousIndex] : Settings.Footstep.Get();
}

void UPlayerFootstepAudioComponent::HandleFootstep(FName FootBone, const FVector& FootLocation, float NotifyVolumeMultiplier)
{
	UWorld* World = GetWorld();
	const ABoarPlayerCharacter* Player = GetOwnerPlayer();
	if (!World || !World->IsGameWorld() || !Player)
		return;

	// Stage Clear / GameOverの演出中は歩行Animationが残っていても鳴らさない。GameModeを置かないLobby等では常に許可される。
	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return;

	const FBoarPlayerAudioSettings& Settings = Player->GetPlayerAudio();
	const UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	if (!Move || Move->Velocity.Size2D() < Settings.FootstepMinSpeed)
		return;

	const double Now = World->GetTimeSeconds();
	if (const double* Last = LastFootstepTimeByFoot.Find(FootBone); Last && Now - *Last >= 0.0 && Now - *Last < Settings.FootstepMinIntervalPerFoot)
		return;

	// 材質は鳴らす瞬間の足元だけで調べる（地面を跨いだ直後の1歩目から正しい音にする）。
	const FPlayerFootstepSurface Surface = ResolveSurfaceAt(FootLocation);
	const FBoarFootstepSurfaceSound* SurfaceSound = FindSurfaceSound(Settings, Surface.Surface);
	USoundBase* Sound = SelectSound(Settings, SurfaceSound, Surface.Surface);
	if (!Sound)
		return;

	UE_LOG(LogREBoarGetch, Verbose, TEXT("Player footstep: Foot=%s Surface=%d Source=%d Sound=%s"),
		*FootBone.ToString(), static_cast<int32>(Surface.Surface), static_cast<int32>(Surface.Source), *GetNameSafe(Sound));

	const float SurfaceVolume = SurfaceSound ? SurfaceSound->VolumeMultiplier : 1.0f;
	const float SurfacePitch = SurfaceSound ? SurfaceSound->PitchMultiplier : 1.0f;
	const float Volume = Settings.FootstepVolume * NotifyVolumeMultiplier * SurfaceVolume
		* VariationStream.FRandRange(Settings.FootstepVolumeVariation.Min, Settings.FootstepVolumeVariation.Max);
	const float Pitch = SurfacePitch
		* VariationStream.FRandRange(Settings.FootstepPitchVariation.Min, Settings.FootstepPitchVariation.Max);

	UGameInstance* GameInstance = World->GetGameInstance();
	UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;
	if (!Audio)
		return;

	// 一度きりの短い音のため追従させず、接地した足の位置に置く。
	Audio->PlayWorldSoundEffect(const_cast<ABoarPlayerCharacter*>(Player), Sound, FootLocation, nullptr,
		Settings.Attenuation, Volume, Pitch);

	LastFootstepTimeByFoot.Add(FootBone, Now);
	LastSurface = Surface;
	++PlayedFootstepCount;
}
