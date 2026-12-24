#include "DataSync/BoarTuningMerge.h"

EBoarTuningMerge BoarTuningMerge::Compare(const FBoarTuningValue& Base, const FBoarTuningValue& Asset, const FBoarTuningValue& Csv)
{
	const bool bAssetChanged = !(Asset == Base);
	const bool bCsvChanged = !(Csv == Base);

	if (bAssetChanged && bCsvChanged)
		return Asset == Csv ? EBoarTuningMerge::SameChange : EBoarTuningMerge::Conflict;

	if (bCsvChanged)
		return EBoarTuningMerge::TakeCsv;

	return bAssetChanged ? EBoarTuningMerge::KeepAsset : EBoarTuningMerge::Unchanged;
}
