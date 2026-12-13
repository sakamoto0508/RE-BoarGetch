#pragma once

#include "CoreMinimal.h"

/** 設定やActorを保持せず、待機中と取得中の回転・浮遊を計算します。 */
struct REBOARGETCH_API FPickupIdleMotion
{
	/** 回転角を度単位で進め、逆回転でも[0, 360)に収めます。時間は秒です。 */
	static float AdvanceSpin(float Degrees, float DeltaTime, float DegreesPerSecond, float Multiplier = 1.f);
	/** 周期と経過時間は秒。1往復を1とする位相を返します。 */
	static float AdvancePhase(float Phase, float DeltaTime, float Period);
	/** 基準位置からの上下変位（cm）を返します。 */
	static float BobOffset(float Phase, float Amplitude);
};
