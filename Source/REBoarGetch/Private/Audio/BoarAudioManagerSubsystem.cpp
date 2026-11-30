#include "Audio/BoarAudioManagerSubsystem.h"

#include "Audio/BoarAudioSettings.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	/** Pitch倍率の下限。0以下だと再生されない（または不正な値になる）ため。 */
	constexpr float MinPitchMultiplier = 0.01f;

	// Project Settings > Mix の音源ごとの音量。全ての再生経路で同じ倍率を掛ける。
	float SoundGain(const USoundBase* Sound)
	{
		return GetDefault<UBoarAudioSettings>()->GetSoundVolume(Sound);
	}
}

void UBoarAudioManagerSubsystem::PlayBGM(
	UObject* WorldContextObject,
	USoundBase* BGM,
	float FadeInDuration,
	bool bRestartIfAlreadyPlaying)
{
	// World ContextまたはSound未設定時はSpawn処理へ進まず、安全に無視する。
	if (!WorldContextObject || !BGM)
		return;


	// 同じBGMが再生中なら、明示的なRestart要求がない限り再生成しない。
	if (BGMComponent && BGMComponent->IsPlaying() && CurrentBGM == BGM && !bRestartIfAlreadyPlaying)
		return;

	// 従来どおり、旧曲は即時停止してから新しい曲をフェードインする。
	StartBGM(WorldContextObject, BGM, FadeInDuration, 0.0f);
}

void UBoarAudioManagerSubsystem::ApplyLevelBGM(
	UObject* WorldContextObject,
	USoundBase* BGM,
	float FadeInDuration,
	float FadeOutDuration,
	bool bRestartIfAlreadyPlaying)
{
	// 未設定のLevelでは前のLevelのBGMを持ち込まない。
	if (!BGM)
	{
		StopBGM(FadeOutDuration);
		return;
	}

	if (!WorldContextObject)
		return;

	// LobbyとGadget Labのように同じ曲を使うLevel間では、曲を頭から鳴らし直さない。
	if (BGMComponent && BGMComponent->IsPlaying() && CurrentBGM == BGM && !bRestartIfAlreadyPlaying)
		return;

	// Level / Stage BGMはループ再生する（音源アセットのLooping設定に依存しない）。
	StartBGM(WorldContextObject, BGM, FadeInDuration, FadeOutDuration, true);
}

void UBoarAudioManagerSubsystem::StopBGMUnless(USoundBase* KeepBGM, float FadeOutDuration)
{
	if (KeepBGM && CurrentBGM == KeepBGM && IsBGMPlaying())
		return;

	StopBGM(FadeOutDuration);
}

void UBoarAudioManagerSubsystem::StartBGM(
	UObject* WorldContextObject,
	USoundBase* BGM,
	float FadeInDuration,
	float OldFadeOutDuration,
	bool bLoop)
{
	// 曲を切り替える前に旧ComponentのDelegateを外し、終了通知の競合を防ぐ。
	ReleaseCurrentBGM(OldFadeOutDuration);

	// PersistAcrossLevelTransitionをtrueにし、Level遷移でBGMが途切れないようにする。
	// 2D Sound（UI扱い）なのでゲームのPause中も再生を続ける。終了時は自動で破棄する。
	CurrentBGM = BGM;
	bLoopCurrentBGM = bLoop;
	BGMComponent = UGameplayStatics::SpawnSound2D(
		WorldContextObject,
		BGM,
		MasterVolume * BGMVolume * SoundGain(BGM),
		1.0f,
		0.0f,
		nullptr,
		true,
		true);

	if (!BGMComponent)
	{
		CurrentBGM = nullptr;
		bLoopCurrentBGM = false;
		return;
	}

	// 自然終了時やFadeOut完了時に参照を解放できるよう通知を購読する。
	BGMComponent->OnAudioFinished.AddUniqueDynamic(this, &UBoarAudioManagerSubsystem::HandleBGMFinished);
	BGMComponent->FadeIn(FMath::Max(0.0f, FadeInDuration), MasterVolume * BGMVolume * SoundGain(BGM));
}

void UBoarAudioManagerSubsystem::ReleaseCurrentBGM(float FadeOutDuration)
{
	if (BGMComponent)
	{
		// 管理対象から先に外し、フェード中の旧曲が新しいBGMの参照を消さないようにする。
		BGMComponent->OnAudioFinished.RemoveDynamic(this, &UBoarAudioManagerSubsystem::HandleBGMFinished);

		if (FadeOutDuration > 0.0f && BGMComponent->IsPlaying())
			BGMComponent->FadeOut(FadeOutDuration, 0.0f);
		else
			BGMComponent->Stop();
	}

	BGMComponent = nullptr;
	CurrentBGM = nullptr;
	bLoopCurrentBGM = false;
}

void UBoarAudioManagerSubsystem::StopBGM(float FadeOutDuration)
{
	// 正の時間が指定されている場合だけFadeOutし、それ以外は即時停止する。
	// フェード中の旧曲は管理対象から外すため、直後のPlayBGM / ApplyLevelBGMと競合しない。
	ReleaseCurrentBGM(FadeOutDuration);
}

void UBoarAudioManagerSubsystem::PlaySoundEffect2D(
	UObject* WorldContextObject,
	USoundBase* Sound,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	// 個別倍率は負数を許可せず、MasterとSEカテゴリ音量を乗算して再生する。
	if (!WorldContextObject || !Sound)
		return;


	UGameplayStatics::PlaySound2D(
		WorldContextObject,
		Sound,
		MasterVolume * SoundEffectVolume * SoundGain(Sound) * FMath::Max(0.0f, VolumeMultiplier),
		FMath::Max(MinPitchMultiplier, PitchMultiplier));
}

UAudioComponent* UBoarAudioManagerSubsystem::SpawnSoundEffect2D(
	UObject* WorldContextObject, USoundBase* Sound, float VolumeMultiplier, float PitchMultiplier)
{
	if (!WorldContextObject || !Sound)
		return nullptr;

	const float BaseVolume = FMath::Max(0.f, VolumeMultiplier) * SoundGain(Sound);
	UAudioComponent* Component = UGameplayStatics::CreateSound2D(
		WorldContextObject, Sound, MasterVolume * SoundEffectVolume * BaseVolume,
		FMath::Max(MinPitchMultiplier, PitchMultiplier));
	if (Component)
	{
		Component->bIsUISound = false;
		Component->Play();
		ManagedSoundEffects.Add(Component, BaseVolume);
	}
	return Component;
}

void UBoarAudioManagerSubsystem::PlaySoundEffectAtLocation(
	UObject* WorldContextObject,
	USoundBase* Sound,
	FVector Location,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	// 位置付きSEも2D SEと同じ音量規則を使い、Pitchはゼロ除算を避ける。
	if (!WorldContextObject || !Sound)
		return;


	UGameplayStatics::PlaySoundAtLocation(
		WorldContextObject,
		Sound,
		Location,
		MasterVolume * SoundEffectVolume * SoundGain(Sound) * FMath::Max(0.0f, VolumeMultiplier),
		FMath::Max(MinPitchMultiplier, PitchMultiplier));
}

void UBoarAudioManagerSubsystem::PlayUISound(UObject* WorldContextObject, EBoarUISound Sound)
{
	// UI音はPause中も鳴る2D再生（PlaySound2DのUI扱い）。
	PlaySoundEffect2D(WorldContextObject, GetDefault<UBoarAudioSettings>()->GetUISound(Sound));
}

void UBoarAudioManagerSubsystem::PlayPortalSound(UObject* WorldContextObject, EBoarPortalSound Sound)
{
	const UBoarAudioSettings* Settings = GetDefault<UBoarAudioSettings>();
	USoundBase* SoundAsset = Settings->GetPortalSound(Sound);
	if (Sound != EBoarPortalSound::Activate)
	{
		PlaySoundEffect2D(WorldContextObject, SoundAsset);
		return;
	}

	if (!WorldContextObject || !SoundAsset)
		return;

	// 連続遷移では前の遷移音の残りだけを消し、新しい遷移の音と重ねない。
	if (UAudioComponent* Previous = PortalActivateComponent.Get(); Previous && Previous->IsPlaying())
		StopManagedSound(Previous, Settings->PortalActivateOverlapFadeOutSeconds);

	// PlaySound2Dの音は所属Worldと一緒に破棄される。ACFは画面を覆い切った直後にOpenLevelするため、
	// Close演出より長いActivate音は旧Worldの破棄で頭だけ鳴って切れていた。BGMと同じくLevel遷移をまたいで鳴らし、
	// 鳴り終わったら自動破棄させる（Pause中も鳴るUI扱いの2D音である点はPlaySound2Dと同じ）。
	const float BaseVolume = SoundGain(SoundAsset);
	UAudioComponent* Component = UGameplayStatics::SpawnSound2D(
		WorldContextObject, SoundAsset, MasterVolume * SoundEffectVolume * BaseVolume, 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ true);
	PortalActivateComponent = Component;

	// 鳴っている間のSE音量変更も反映する。自動破棄後の登録はApplyManagedSoundEffectVolumeが取り除く。
	if (Component)
		ManagedSoundEffects.Add(Component, BaseVolume);
}

USoundAttenuation* UBoarAudioManagerSubsystem::ResolveWorldAttenuation(USoundAttenuation* Attenuation)
{
	return Attenuation ? Attenuation : GetDefault<UBoarAudioSettings>()->GetDefaultWorldAttenuation();
}

void UBoarAudioManagerSubsystem::PlayWorldSoundEffect(
	UObject* WorldContextObject,
	USoundBase* Sound,
	FVector Location,
	USceneComponent* AttachTo,
	USoundAttenuation* Attenuation,
	float VolumeMultiplier,
	float PitchMultiplier)
{
	if (!Sound || (!WorldContextObject && !AttachTo))
		return;

	const float Volume = MasterVolume * SoundEffectVolume * SoundGain(Sound) * FMath::Max(0.0f, VolumeMultiplier);
	const float Pitch = FMath::Max(MinPitchMultiplier, PitchMultiplier);
	USoundAttenuation* ResolvedAttenuation = ResolveWorldAttenuation(Attenuation);

	if (AttachTo)
	{
		// 一回きりの追従音。終了時に自動破棄し、所有Actorが消えたら止める。
		UGameplayStatics::SpawnSoundAttached(Sound, AttachTo, NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, true, Volume, Pitch, 0.0f, ResolvedAttenuation);
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(WorldContextObject, Sound, Location, FRotator::ZeroRotator,
		Volume, Pitch, 0.0f, ResolvedAttenuation);
}

UAudioComponent* UBoarAudioManagerSubsystem::SpawnManagedSoundAttached(
	USoundBase* Sound,
	USceneComponent* AttachTo,
	USoundAttenuation* Attenuation,
	float VolumeMultiplier,
	float PitchMultiplier,
	float FadeInDuration)
{
	if (!Sound || !AttachTo)
		return nullptr;

	const float BaseVolume = FMath::Max(0.0f, VolumeMultiplier) * SoundGain(Sound);
	const float Volume = MasterVolume * SoundEffectVolume * BaseVolume;
	UAudioComponent* Component = UGameplayStatics::SpawnSoundAttached(Sound, AttachTo, NAME_None,
		FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, Volume,
		FMath::Max(MinPitchMultiplier, PitchMultiplier), 0.0f, ResolveWorldAttenuation(Attenuation));

	if (!Component)
		return nullptr;

	if (FadeInDuration > 0.0f)
		Component->FadeIn(FadeInDuration, Volume);

	ManagedSoundEffects.Add(Component, BaseVolume);
	return Component;
}

void UBoarAudioManagerSubsystem::StopManagedSound(UAudioComponent* Component, float FadeOutDuration)
{
	if (!Component)
		return;

	ManagedSoundEffects.Remove(Component);

	if (FadeOutDuration > 0.0f && Component->IsPlaying())
		Component->FadeOut(FadeOutDuration, 0.0f);
	else
		Component->Stop();
}

void UBoarAudioManagerSubsystem::SetMasterVolume(float NewVolume)
{
	// 設定値を有効範囲へ制限し、再生中BGMにも即時反映する。
	MasterVolume = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	ApplyBGMVolume();
	ApplyManagedSoundEffectVolume();
}

void UBoarAudioManagerSubsystem::SetBGMVolume(float NewVolume)
{
	// BGMカテゴリだけを変更し、Master音量との積をComponentへ再適用する。
	BGMVolume = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	ApplyBGMVolume();
}

void UBoarAudioManagerSubsystem::SetSoundEffectVolume(float NewVolume)
{
	// 一回きりのSEは次回再生から、ループ・継続音は登録済みComponentへ即時反映する。
	SoundEffectVolume = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	ApplyManagedSoundEffectVolume();
}

bool UBoarAudioManagerSubsystem::IsBGMPlaying() const
{
	return BGMComponent && BGMComponent->IsPlaying();
}

void UBoarAudioManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// LoadMap・PIE開始のどちらでもActor初期化後に呼ばれる。GameModeが確定しているのでStageかどうかを判定できる。
	WorldInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(
		this, &UBoarAudioManagerSubsystem::HandleWorldActorsInitialized);
}

void UBoarAudioManagerSubsystem::HandleWorldActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance())
		return;

	// StageのBGMはABoarGameMode（StageConfig）がPlaying開始に合わせて制御する。
	if (Cast<ABoarGameMode>(World->GetAuthGameMode()))
		return;

	const UBoarAudioSettings* Settings = GetDefault<UBoarAudioSettings>();
	const FString Package = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	const FBoarLevelBGMEntry* Entry = Settings->FindLevelBGM(Package);

	if (!Entry)
	{
		// 一覧に無いLevel（Title等）へ前のLevelのBGMを持ち込まない。
		if (Settings->bStopBGMInUnlistedLevels)
			StopBGM(Settings->UnlistedLevelFadeOutSeconds);
		return;
	}

	USoundBase* BGM = Entry->BGM.LoadSynchronous();
	if (!BGM && Entry->bKeepCurrentBGMWhenUnset)
		return;

	ApplyLevelBGM(World, BGM, Entry->FadeInSeconds, Entry->PreviousBGMFadeOutSeconds, false);
}

void UBoarAudioManagerSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitializedHandle);
	// GameInstance終了後にAudioFinishedからSubsystemへ通知されないよう先に解除する。
	ReleaseCurrentBGM(0.0f);
	ManagedSoundEffects.Empty();
	Super::Deinitialize();
}

void UBoarAudioManagerSubsystem::ApplyBGMVolume()
{
	// BGMの実効音量はMasterとBGMカテゴリの積で決定する。
	if (BGMComponent)
	{
		BGMComponent->SetVolumeMultiplier(MasterVolume * BGMVolume * SoundGain(CurrentBGM));
	}
}

void UBoarAudioManagerSubsystem::ApplyManagedSoundEffectVolume()
{
	for (auto It = ManagedSoundEffects.CreateIterator(); It; ++It)
	{
		UAudioComponent* Component = It.Key().Get();
		if (!Component)
		{
			It.RemoveCurrent();
			continue;
		}

		Component->SetVolumeMultiplier(MasterVolume * SoundEffectVolume * It.Value());
	}
}

void UBoarAudioManagerSubsystem::HandleBGMFinished()
{
	// 再生Componentが終了した時点で、現在BGMの管理状態も空へ戻す。
	// 停止・曲の切替・フェードアウトでは先に通知を外しているので、ここへ来るのは最後まで再生し終えた時だけ。
	USoundBase* Finished = CurrentBGM;
	const bool bLoop = bLoopCurrentBGM;
	BGMComponent = nullptr;
	CurrentBGM = nullptr;
	bLoopCurrentBGM = false;

	// Level / Stage BGMは頭から再生し直す（フェードなし）。継ぎ目なしで繋ぐには音源側のLoopingも有効にする。
	if (bLoop && Finished)
		StartBGM(GetGameInstance(), Finished, 0.0f, 0.0f, true);
}
