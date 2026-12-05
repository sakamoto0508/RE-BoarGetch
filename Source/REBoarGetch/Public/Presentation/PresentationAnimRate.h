#pragma once

#include "CoreMinimal.h"

/**
 * 演出が倍率（Meshのアニメーション再生倍率・Boarの移動時間倍率）を一時的に変えるときの控えです。
 * 自分が設定した値のまま残っている間だけ上書き・復元し、他の処理が倍率を変えたら以後は触りません。
 * 捕獲演出の局所減速とGameOverのヒットストップが共通で使います。
 */
struct REBOARGETCH_API FPresentationAnimRate
{
	/** 減速前の倍率。 */
	float OriginalRate = 1.0f;
	/** 最後に設定した倍率。 */
	float AppliedRate = 1.0f;
	/** 倍率を設定中か。 */
	bool bApplied = false;
	/** 他の処理が倍率を変えたため、以後触らないか。 */
	bool bOwnershipLost = false;

	/**
	 * 元の倍率にScaleを掛けた値を設定します。設定すべき値を返し、触らないときは未設定を返します。
	 * @param CurrentRate 現在の倍率。初回は元の倍率として控え、2回目以降は自分が設定した値かを確かめます。
	 */
	TOptional<float> Apply(float CurrentRate, float Scale);

	/** 自分が設定した値のまま残っていれば、戻す値（元の倍率）を返します。呼んだ後は設定中ではなくなります。 */
	TOptional<float> Restore(float CurrentRate);
};
