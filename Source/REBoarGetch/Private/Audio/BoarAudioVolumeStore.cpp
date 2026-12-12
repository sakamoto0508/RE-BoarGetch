#include "Audio/BoarAudioVolumeStore.h"

#include "Misc/ConfigCacheIni.h"

namespace
{
	/** 音量設定のセクション名と項目名。変えると保存済みの設定を読めなくなる。 */
	const TCHAR* VolumeSection = TEXT("REBoarGetch.AudioVolume");
	const TCHAR* BGMKey = TEXT("BGMVolume");
	const TCHAR* SoundEffectKey = TEXT("SoundEffectVolume");

	float LoadVolume(const TCHAR* Key, float DefaultVolume, const FString& ConfigFile)
	{
		// 手で編集された設定ファイルの数値以外の文字は、0（無音）として読まずに既定値へ戻す。
		FString Text;
		float Volume = DefaultVolume;
		if (!GConfig->GetString(VolumeSection, Key, Text, ConfigFile) || !LexTryParseString(Volume, *Text) || !FMath::IsFinite(Volume))
			return DefaultVolume;

		return FMath::Clamp(Volume, 0.0f, 1.0f);
	}
}

FBoarAudioVolumes BoarAudioVolumeStore::Load(const FString& ConfigFile)
{
	FBoarAudioVolumes Volumes;
	if (!GConfig)
		return Volumes;

	Volumes.BGM = LoadVolume(BGMKey, Volumes.BGM, ConfigFile);
	Volumes.SoundEffect = LoadVolume(SoundEffectKey, Volumes.SoundEffect, ConfigFile);
	return Volumes;
}

void BoarAudioVolumeStore::Save(const FBoarAudioVolumes& Volumes, const FString& ConfigFile)
{
	if (!GConfig)
		return;

	GConfig->SetFloat(VolumeSection, BGMKey, Volumes.BGM, ConfigFile);
	GConfig->SetFloat(VolumeSection, SoundEffectKey, Volumes.SoundEffect, ConfigFile);
	GConfig->Flush(false, ConfigFile);
}
