#pragma once

#include "CoreMinimal.h"

/**
 * Tutorial自動表示のON/OFFを、進行セーブとは別の設定ファイル（通常はGameUserSettings.ini）へ読み書きする。
 * 音量設定と同じ保存先にし、進行セーブの初期化で設定が消えず、設定の保存失敗で進行セーブを壊さないようにする。
 */
namespace BoarTutorialSettingsStore
{
	/** ConfigFileから読む。項目が無い・真偽値として読めない場合は既定のON。 */
	bool LoadAutoTutorialEnabled(const FString& ConfigFile);

	/** ConfigFileへ書き、すぐディスクへ反映する。同じファイルの他の項目は変えない。 */
	void SaveAutoTutorialEnabled(bool bEnabled, const FString& ConfigFile);
}
