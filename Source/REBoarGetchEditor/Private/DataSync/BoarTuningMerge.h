#pragma once

#include "DataSync/BoarTuningTypes.h"

/** 3-way比較で決まる、1セルの扱いです。 */
enum class EBoarTuningMerge : uint8
{
	/** DataAssetもCSVもBaseから変わっていない。 */
	Unchanged,
	/** CSVだけが変わったため、CSVの値を採用する。 */
	TakeCsv,
	/** DataAssetだけが変わったため、DataAssetの値を維持する。 */
	KeepAsset,
	/** 両方が同じ値に変わったため、その値を採用する。 */
	SameChange,
	/** 両方が別の値に変わったため、自動では決められない。 */
	Conflict,
};

/** 最後に同期した値（Base）を基準に比較する。UObjectやファイルには依存しない。 */
namespace BoarTuningMerge
{
	EBoarTuningMerge Compare(const FBoarTuningValue& Base, const FBoarTuningValue& Asset, const FBoarTuningValue& Csv);
}
