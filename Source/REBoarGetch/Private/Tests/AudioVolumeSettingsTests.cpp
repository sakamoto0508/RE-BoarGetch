#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Audio/BoarAudioVolumeStore.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace AudioVolumeSettingsTests
{
	constexpr float Tolerance = UE_KINDA_SMALL_NUMBER;

	/** テスト専用の設定ファイル。抜けるときに消し、ユーザーの設定には触れない。 */
	struct FTemporaryConfig
	{
		FString Path = FPaths::ConvertRelativePathToFull(
			FPaths::AutomationTransientDir() / TEXT("AudioVolume_") + FGuid::NewGuid().ToString() + TEXT(".ini"));

		FTemporaryConfig()
		{
			// 実際の設定ファイルと同じく、起動時に読み込み済みの状態にする。GConfigは知らないファイルへの書き込みを無視する。
			GConfig->SetFile(Path, &Empty);
		}

		~FTemporaryConfig()
		{
			GConfig->UnloadFile(Path);
			IFileManager::Get().Delete(*Path, false, true, true);
		}

		/** 中身の無い設定。初回起動に当たる。 */
		const FConfigFile Empty;

		/** メモリ上の設定を捨て、ディスクから読み直す（再起動の代わり）。 */
		void Reload() const
		{
			GConfig->UnloadFile(Path);
			GConfig->LoadFile(Path);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarAudioVolumePersistenceTest, "REBoarGetch.Spec.AudioVolume.Persistence",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarAudioVolumePersistenceTest::RunTest(const FString& Parameters)
{
	using namespace AudioVolumeSettingsTests;
	const FTemporaryConfig Config;
	const FBoarAudioVolumes First = BoarAudioVolumeStore::Load(Config.Path);
	TestEqual(TEXT("初回起動のBGMは等倍"), First.BGM, 1.0f);
	TestEqual(TEXT("初回起動のSEは等倍"), First.SoundEffect, 1.0f);

	constexpr float BGM = 0.35f;
	constexpr float SoundEffect = 0.0f;
	auto* Audio = NewObject<UBoarAudioManagerSubsystem>(NewObject<UGameInstance>());
	Audio->VolumeConfigFile = Config.Path;
	Audio->SetBGMVolume(BGM);
	Audio->SetSoundEffectVolume(SoundEffect);
	TestFalse(TEXT("変更しただけではディスクへ書かない"), IFileManager::Get().FileExists(*Config.Path));

	Audio->SaveVolumeSettings();
	TestTrue(TEXT("保存するとディスクへ書く"), IFileManager::Get().FileExists(*Config.Path));
	Config.Reload();
	const FBoarAudioVolumes Restored = BoarAudioVolumeStore::Load(Config.Path);
	TestEqual(TEXT("BGMを復元する"), Restored.BGM, BGM, Tolerance);
	TestEqual(TEXT("SEの0%を復元する"), Restored.SoundEffect, SoundEffect, Tolerance);

	// 手で編集された値。範囲外は収め、数値でなければ既定値に戻す。
	FFileHelper::SaveStringToFile(TEXT("[REBoarGetch.AudioVolume]\r\nBGMVolume=4.0\r\nSoundEffectVolume=abc\r\n"), *Config.Path);
	Config.Reload();
	TestTrue(TEXT("編集した設定が読み込まれている"), GConfig->DoesSectionExist(TEXT("REBoarGetch.AudioVolume"), Config.Path));
	const FBoarAudioVolumes Edited = BoarAudioVolumeStore::Load(Config.Path);
	TestEqual(TEXT("範囲外の音量は上限に収める"), Edited.BGM, 1.0f);
	TestEqual(TEXT("数値でない音量は既定値に戻す"), Edited.SoundEffect, 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarMutedBGMTest, "REBoarGetch.Spec.AudioVolume.MutedBGM",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarMutedBGMTest::RunTest(const FString& Parameters)
{
	using namespace AudioVolumeSettingsTests;
	auto* Audio = NewObject<UBoarAudioManagerSubsystem>(NewObject<UGameInstance>());
	auto* BGM = NewObject<UAudioComponent>();
	// 実デバイスに依存せず、再生中フラグだけで音量管理を検証する。
	BGM->SetActiveFlag(true);
	Audio->BGMComponent = BGM;

	constexpr float Volume = 0.4f;
	Audio->SetBGMVolume(Volume);
	TestEqual(TEXT("音量を即時反映する"), BGM->VolumeMultiplier, Volume, Tolerance);
	Audio->SetSoundEffectVolume(0.0f);
	TestEqual(TEXT("SEの消音はBGMへ影響しない"), BGM->VolumeMultiplier, Volume, Tolerance);
	TestTrue(TEXT("SEの消音でBGMは止まらない"), BGM->GetPlayState() != EAudioComponentPlayState::Paused);

	Audio->SetBGMVolume(0.0f);
	TestTrue(TEXT("0%では一時停止で消音する"), BGM->GetPlayState() == EAudioComponentPlayState::Paused);
	TestTrue(TEXT("曲は再生中のまま扱う"), Audio->IsBGMPlaying());

	Audio->SetBGMVolume(Volume);
	TestTrue(TEXT("音量を戻すと再開する"), BGM->GetPlayState() != EAudioComponentPlayState::Paused);
	TestEqual(TEXT("戻した音量で鳴らす"), BGM->VolumeMultiplier, Volume, Tolerance);
	return true;
}

#endif
