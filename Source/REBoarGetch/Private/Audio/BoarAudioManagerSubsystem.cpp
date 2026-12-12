#include "Audio/BoarAudioManagerSubsystem.h"

#include "Audio/BoarAudioSettings.h"
#include "Audio/BoarAudioVolumeStore.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

namespace
{
	/** Pitch倍率の下限。0以下だと再生されない（または不正な値になる）ため。 */
	constexpr float MinPitchMultiplier = 0.01f;

	/** これ以下のBGMは無音として扱う。エンジンが「聞こえない音」とみなして再生を打ち切る音量と同じ。 */
	constexpr float SilentVolume = UE_KINDA_SMALL_NUMBER;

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
	BGMComponent = UGameplayStatics::CreateSound2D(
		WorldContextObject,
		BGM,
		MixBGMVolume(BGM),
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

	// FadeIn自体が再生を開始する。基本音量に乗算されるフェードだけを等倍まで進める。
	BGMComponent->OnAudioFinished.AddUniqueDynamic(this, &UBoarAudioManagerSubsystem::HandleBGMFinished);
	// BGM音量0のまま始めるときは、音を出す前に一時停止の状態へしておく。
	ApplyBGMVolume();
	BGMComponent->FadeIn(FMath::Max(0.0f, FadeInDuration));
}

void UBoarAudioManagerSubsystem::ReleaseCurrentBGM(float FadeOutDuration)
{
	if (BGMComponent)
	{
		// 旧曲のループ通知を外し、フェード中は音量設定だけを反映する。
		BGMComponent->OnAudioFinished.RemoveDynamic(this, &UBoarAudioManagerSubsystem::HandleBGMFinished);

		// 無音で一時停止中の曲はフェードアウトさせるものが無いため、そのまま止める。
		const bool bAudible = BGMComponent->IsPlaying() && BGMComponent->GetPlayState() != EAudioComponentPlayState::Paused;
		if (FadeOutDuration > 0.0f && bAudible)
		{
			FadingOutBGMs.Add(BGMComponent.Get());
			WatchManagedPlayback(*BGMComponent);
			BGMComponent->FadeOut(FadeOutDuration, 0.0f);
		}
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
	// 旧曲は現行BGMの参照から外し、直後のPlayBGM / ApplyLevelBGMと競合させない。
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
		WorldContextObject, Sound, MixSoundEffectVolume(BaseVolume),
		FMath::Max(MinPitchMultiplier, PitchMultiplier));
	if (Component)
	{
		Component->bIsUISound = false;
		Component->Play();
		RegisterManagedSoundEffect(*Component, BaseVolume);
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
	// Level遷移を開始する音だけ、旧Worldの破棄をまたいで最後まで鳴らす。
	const bool bLevelTransitionSound =
		Sound == EBoarPortalSound::Activate || Sound == EBoarPortalSound::ReturnToLobby;
	if (!bLevelTransitionSound)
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
	// Close演出より長い遷移音は旧Worldの破棄で頭だけ鳴って切れていた。BGMと同じくLevel遷移をまたいで鳴らし、
	// 鳴り終わったら自動破棄させる（Pause中も鳴るUI扱いの2D音である点はPlaySound2Dと同じ）。
	const float BaseVolume = SoundGain(SoundAsset);
	UAudioComponent* Component = UGameplayStatics::SpawnSound2D(
		WorldContextObject, SoundAsset, MixSoundEffectVolume(BaseVolume), 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ true);
	PortalActivateComponent = Component;

	// 遷移をまたぐ音にも、再生が終わるまでSE音量変更を反映する。
	if (Component)
		RegisterManagedSoundEffect(*Component, BaseVolume);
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
	if (!Sound || !IsValid(AttachTo))
		return nullptr;

	UWorld* World = AttachTo->GetWorld();
	if (!World || World->IsNetMode(NM_DedicatedServer))
		return nullptr;

	// SpawnSoundAttachedは即時再生するため、同じ所有Actor・距離減衰で未再生のComponentを作る。
	FAudioDevice::FCreateComponentParams Params(World, AttachTo->GetOwner());
	Params.SetLocation(AttachTo->GetComponentLocation());
	Params.AttenuationSettings = ResolveWorldAttenuation(Attenuation);
	UAudioComponent* Component = FAudioDevice::CreateComponent(Sound, Params);
	if (!Component)
		return nullptr;

	const float BaseVolume = FMath::Max(0.0f, VolumeMultiplier) * SoundGain(Sound);
	Component->AttachToComponent(AttachTo, FAttachmentTransformRules::KeepRelativeTransform);
	Component->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	Component->SetVolumeMultiplier(MixSoundEffectVolume(BaseVolume));
	Component->SetPitchMultiplier(FMath::Max(MinPitchMultiplier, PitchMultiplier));
	Component->bAllowSpatialization = Params.ShouldUseAttenuation();
	Component->bIsUISound = !World->IsGameWorld();
	Component->bAutoDestroy = true;
	Component->SubtitlePriority = Sound->GetSubtitlePriority();

	Component->FadeIn(FMath::Max(0.0f, FadeInDuration));
	RegisterManagedSoundEffect(*Component, BaseVolume);
	return Component;
}

void UBoarAudioManagerSubsystem::SetManagedSoundEffectVolume(UAudioComponent* Component, float VolumeMultiplier)
{
	if (!IsValid(Component) || !Component->IsPlaying())
		return;

	if (float* BaseVolume = ManagedSoundEffects.Find(Component))
	{
		*BaseVolume = FMath::Max(0.0f, VolumeMultiplier) * SoundGain(Component->GetSound());
		Component->SetVolumeMultiplier(MixSoundEffectVolume(*BaseVolume));
	}
}

void UBoarAudioManagerSubsystem::StopManagedSound(UAudioComponent* Component, float FadeOutDuration)
{
	if (!IsValid(Component))
		return;

	// フェード中も出音が残るため設定を反映し、停止通知が来た時点で登録を外す。
	if (FadeOutDuration > 0.0f && Component->IsPlaying())
		Component->FadeOut(FadeOutDuration, 0.0f);
	else
	{
		ManagedSoundEffects.Remove(Component);
		Component->Stop();
	}
}

void UBoarAudioManagerSubsystem::SetMasterVolume(float NewVolume)
{
	// 設定値を有効範囲へ制限し、再生中BGMにも即時反映する。
	MasterVolume = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	ApplyBGMVolume();
	ApplyManagedSoundEffectVolume();
	ApplyDirectSoundEffectVolume();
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
	ApplyDirectSoundEffectVolume();
}

void UBoarAudioManagerSubsystem::SaveVolumeSettings()
{
	if (VolumeConfigFile.IsEmpty())
		return;

	const FBoarAudioVolumes Current{BGMVolume, SoundEffectVolume};
	if (Current.IsNearlyEqual(BoarAudioVolumeStore::Load(VolumeConfigFile)))
		return;

	BoarAudioVolumeStore::Save(Current, VolumeConfigFile);
}

bool UBoarAudioManagerSubsystem::IsBGMPlaying() const
{
	return BGMComponent && BGMComponent->IsPlaying();
}

void UBoarAudioManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 最初のBGM・SEが鳴る前に復元し、起動直後だけ既定の音量で鳴るのを防ぐ。
	VolumeConfigFile = GGameUserSettingsIni;
	const FBoarAudioVolumes Saved = BoarAudioVolumeStore::Load(VolumeConfigFile);
	BGMVolume = Saved.BGM;
	SoundEffectVolume = Saved.SoundEffect;

	// LoadMap・PIE開始のどちらでもActor初期化後に呼ばれる。GameModeが確定しているのでStageかどうかを判定できる。
	WorldInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(
		this, &UBoarAudioManagerSubsystem::HandleWorldActorsInitialized);
}

void UBoarAudioManagerSubsystem::HandleWorldActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance())
		return;

	// Sound MixはWorldのAudio Deviceへ掛けるため、Subsystemの初期化時ではなくWorldができてから適用する。
	ApplyDirectSoundEffectVolume();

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
	ReleaseDirectSoundEffectMix();
	// GameInstance終了後にAudioFinishedからSubsystemへ通知されないよう先に解除する。
	ReleaseCurrentBGM(0.0f);
	for (const auto& Entry : ManagedSoundEffects)
	{
		if (UAudioComponent* Component = Entry.Key.Get())
			Component->OnAudioPlayStateChangedNative.RemoveAll(this);
	}
	ManagedSoundEffects.Empty();

	for (const TWeakObjectPtr<UAudioComponent>& Entry : FadingOutBGMs)
	{
		if (UAudioComponent* Component = Entry.Get())
		{
			Component->OnAudioPlayStateChangedNative.RemoveAll(this);
			Component->Stop();
		}
	}
	FadingOutBGMs.Empty();
	Super::Deinitialize();
}

void UBoarAudioManagerSubsystem::ApplyBGMVolume()
{
	// 基本音量だけを更新し、AudioComponentが進めるフェードの途中経過は維持する。
	if (BGMComponent)
	{
		// 音量0をそのまま渡すと、エンジンがループしない音源を「聞こえない音」として終了させ、
		// HandleBGMFinishedが毎フレーム頭から再生し直してしまう。消音は一時停止で行い、音量を戻すと続きから鳴らす。
		const float Volume = MixBGMVolume(CurrentBGM);
		const bool bSilent = Volume <= SilentVolume;
		BGMComponent->SetVolumeMultiplier(bSilent ? 1.0f : Volume);
		BGMComponent->SetPaused(bSilent);
	}
	for (auto It = FadingOutBGMs.CreateIterator(); It; ++It)
	{
		if (UAudioComponent* Component = It->Get(); Component && Component->IsPlaying())
			Component->SetVolumeMultiplier(MixBGMVolume(Component->GetSound()));
		else
			It.RemoveCurrent();
	}
}

float UBoarAudioManagerSubsystem::MixBGMVolume(const USoundBase* BGM) const
{
	return MasterVolume * BGMVolume * SoundGain(BGM);
}

void UBoarAudioManagerSubsystem::ApplyDirectSoundEffectVolume()
{
	const UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld())
		return;

	const UBoarAudioSettings* Settings = GetDefault<UBoarAudioSettings>();
	USoundClass* SoundClass = Settings->DirectSoundEffectClass.LoadSynchronous();
	USoundMix* Mix = Settings->DirectSoundEffectMix.LoadSynchronous();
	if (!SoundClass || !Mix)
		return;

	UGameplayStatics::SetSoundMixClassOverride(World, Mix, SoundClass, MasterVolume * SoundEffectVolume, 1.0f, 0.0f, true);
	if (!bDirectSoundEffectMixActive)
	{
		UGameplayStatics::PushSoundMixModifier(World, Mix);
		bDirectSoundEffectMixActive = true;
	}
}

void UBoarAudioManagerSubsystem::ReleaseDirectSoundEffectMix()
{
	if (!bDirectSoundEffectMixActive)
		return;

	bDirectSoundEffectMixActive = false;
	const UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	USoundMix* Mix = GetDefault<UBoarAudioSettings>()->DirectSoundEffectMix.Get();
	if (!World || !Mix)
		return;

	// PIEはEditorとAudio Deviceを共有することがあるため、上書きを残さない。
	UGameplayStatics::ClearSoundMixClassOverride(World, Mix, GetDefault<UBoarAudioSettings>()->DirectSoundEffectClass.Get(), 0.0f);
	UGameplayStatics::PopSoundMixModifier(World, Mix);
}

float UBoarAudioManagerSubsystem::MixSoundEffectVolume(float BaseVolume) const
{
	return MasterVolume * SoundEffectVolume * BaseVolume;
}

void UBoarAudioManagerSubsystem::RegisterManagedSoundEffect(UAudioComponent& Component, float BaseVolume)
{
	if (Component.IsPlaying())
	{
		ManagedSoundEffects.Add(&Component, BaseVolume);
		WatchManagedPlayback(Component);
	}
}

void UBoarAudioManagerSubsystem::WatchManagedPlayback(UAudioComponent& Component)
{
	// 再生失敗でもStoppedは通知される。弱参照だけを保持し、終了時に登録を外す。
	const TWeakObjectPtr<UAudioComponent> Key(&Component);
	Component.OnAudioPlayStateChangedNative.AddWeakLambda(this, [this, Key](
		const UAudioComponent*, EAudioComponentPlayState PlayState)
	{
		if (PlayState == EAudioComponentPlayState::Stopped)
		{
			ManagedSoundEffects.Remove(Key);
			FadingOutBGMs.Remove(Key);
			if (UAudioComponent* Stopped = Key.Get())
				Stopped->OnAudioPlayStateChangedNative.RemoveAll(this);
		}
	});
}

void UBoarAudioManagerSubsystem::ApplyManagedSoundEffectVolume()
{
	for (auto It = ManagedSoundEffects.CreateIterator(); It; ++It)
	{
		UAudioComponent* Component = It.Key().Get();
		if (!Component || !Component->IsPlaying())
		{
			It.RemoveCurrent();
			continue;
		}

		Component->SetVolumeMultiplier(MixSoundEffectVolume(It.Value()));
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
