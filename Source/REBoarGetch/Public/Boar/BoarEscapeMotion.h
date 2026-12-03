#pragma once

#include "CoreMinimal.h"
#include "BoarDataAsset.h"
#include "Boar/BoarEscapeMotionTypes.h"

/** 逃走時の状態遷移・方向維持・旋回を管理する。 */
class REBOARGETCH_API FBoarEscapeMotion
{
public:
	/** 逃走状態を読みます。 */
	const FBoarEscapeMotionState& GetState() const { return State; }
	/** 移行中だけの書き込み口です。*/
	FBoarEscapeMotionState& GetMutableState() { return State; }
	
	/** 切り返し中（減速〜旋回）か返します。 */
	bool IsPivoting() const;
	
	/** 逃走中の速度倍率（減速・停止・加速）です。 */
	float GetSpeedScale(const FBoarEscapeTurnSettings& Settings)const;
	
	/** 切り返しの判定角度（度）です。基準は維持方向、無ければActorの正面です。 */
	float GetReferenceYawDelta(const FVector& Direction,float CurrentYaw) const;

private:
	/** 逃走システムのRuntime状態。 */
	FBoarEscapeMotionState State;
};
