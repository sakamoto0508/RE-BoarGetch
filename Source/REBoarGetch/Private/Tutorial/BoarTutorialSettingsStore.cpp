#include "Tutorial/BoarTutorialSettingsStore.h"

#include "Misc/ConfigCacheIni.h"

namespace
{
	/** 設定のセクション名と項目名。変えると保存済みの設定を読めなくなる。 */
	const TCHAR* TutorialSection = TEXT("REBoarGetch.Tutorial");
	const TCHAR* AutoTutorialKey = TEXT("AutoTutorialEnabled");

	/** 初期設定はON（初見プレイヤーに説明を出す）。 */
	constexpr bool DefaultAutoTutorialEnabled = true;
}

bool BoarTutorialSettingsStore::LoadAutoTutorialEnabled(const FString& ConfigFile)
{
	// 手で編集されて読めない値はOFFとして扱わず、既定のONへ戻す（説明が出ないまま気付けない事態を避ける）。
	FString Text;
	if (!GConfig || !GConfig->GetString(TutorialSection, AutoTutorialKey, Text, ConfigFile))
		return DefaultAutoTutorialEnabled;

	Text.TrimStartAndEndInline();
	if (Text.Equals(TEXT("True"), ESearchCase::IgnoreCase) || Text == TEXT("1"))
		return true;

	if (Text.Equals(TEXT("False"), ESearchCase::IgnoreCase) || Text == TEXT("0"))
		return false;

	return DefaultAutoTutorialEnabled;
}

void BoarTutorialSettingsStore::SaveAutoTutorialEnabled(bool bEnabled, const FString& ConfigFile)
{
	if (!GConfig)
		return;

	GConfig->SetBool(TutorialSection, AutoTutorialKey, bEnabled, ConfigFile);
	GConfig->Flush(false, ConfigFile);
}
