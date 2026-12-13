#pragma once

#include "CoreMinimal.h"

/** プレイヤーがオプションで変えるカテゴリ別の音量（0〜1）。既定値は、音源ごとの音量（Project Settings）をそのまま鳴らす等倍。 */
struct FBoarAudioVolumes
{
	/** BGM全体に掛ける音量。 */
	float BGM = 1.0f;

	/** SE全体に掛ける音量。 */
	float SoundEffect = 1.0f;

	/** 設定ファイルの小数の桁数で生じる差を無視して、同じ音量か。 */
	bool IsNearlyEqual(const FBoarAudioVolumes& Other) const
	{
		return FMath::IsNearlyEqual(BGM, Other.BGM, UE_KINDA_SMALL_NUMBER)
			&& FMath::IsNearlyEqual(SoundEffect, Other.SoundEffect, UE_KINDA_SMALL_NUMBER);
	}
};

/**
 * 音量設定を、進行セーブとは別の設定ファイル（通常はGameUserSettings.ini）へ読み書きする。
 * 進行セーブを初期化しても音量が残り、音量の保存が失敗しても進行セーブを壊さないよう、保存先を分けている。
 */
namespace BoarAudioVolumeStore
{
	/** ConfigFileから読む。項目が無い・数値でない場合はその項目だけ既定値、範囲外の値は0〜1に収める。 */
	FBoarAudioVolumes Load(const FString& ConfigFile);

	/** ConfigFileへ書き、すぐディスクへ反映する。同じファイルの他の項目は変えない。 */
	void Save(const FBoarAudioVolumes& Volumes, const FString& ConfigFile);
}
