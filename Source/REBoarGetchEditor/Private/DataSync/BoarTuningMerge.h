#pragma once

#include "CoreMinimal.h"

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
	/** operator==で比べられる値なら型を問わない。TOptionalを渡すと、行がない状態も1つの値として比べる。 */
	template <typename ValueType>
	EBoarTuningMerge Compare(const ValueType& Base, const ValueType& Asset, const ValueType& Csv)
	{
		const bool bAssetChanged = !(Asset == Base);
		const bool bCsvChanged = !(Csv == Base);

		if (bAssetChanged && bCsvChanged)
			return Asset == Csv ? EBoarTuningMerge::SameChange : EBoarTuningMerge::Conflict;

		if (bCsvChanged)
			return EBoarTuningMerge::TakeCsv;

		return bAssetChanged ? EBoarTuningMerge::KeepAsset : EBoarTuningMerge::Unchanged;
	}
}
