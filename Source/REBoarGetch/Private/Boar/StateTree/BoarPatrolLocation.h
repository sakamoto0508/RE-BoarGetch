#pragma once

#include "CoreMinimal.h"

namespace BoarPatrolLocation
{
	/** 候補地点（足元）に立つボアが檻の水平余白に入るかを、ワールド座標とcmで判定する。 */
	bool IsWithinCageClearance(const FBox& CageBounds, const FVector& CandidateFeet,
		double BoarHeightCm, double ClearanceCm);
}
