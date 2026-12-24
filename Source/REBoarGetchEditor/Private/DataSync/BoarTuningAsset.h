#pragma once

#include "DataSync/BoarTuningTypes.h"

class UBoarDataAsset;

/** UBoarDataAssetの値を、Reflectionだけを使って読み書きする。 */
namespace BoarTuningAsset
{
	/** 同期する項目の許可リスト。対象を増減するときに変更するのはここだけ。 */
	TConstArrayView<const TCHAR*> GetSyncedKeys();

	/** 指定した項目の型・説明・範囲をプロパティから集める。名前を解決できない項目と未対応の型はエラーにする。 */
	FBoarTuningSchema BuildSchema(TConstArrayView<const TCHAR*> Keys, FBoarTuningReport& Report);

	/** 全セルの値を読む。種別の未登録と、CSVに書けない値（NaN / Infinity）はエラーにする。 */
	FBoarTuningTable Read(const UBoarDataAsset& Asset, const FBoarTuningSchema& Schema, FBoarTuningReport& Report);

	/** 全セルの値を書く。Readがエラーなしで通ったAssetと、全セルが設定済みの表を渡すこと。Undoの記録と保存は行わない。 */
	void Write(UBoarDataAsset& Asset, const FBoarTuningSchema& Schema, const FBoarTuningTable& Table);
}
