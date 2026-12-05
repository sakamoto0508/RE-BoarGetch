#pragma once

#include "CoreMinimal.h"

/** 捕獲時の局所減速（Hit Stop → Slow）の調整値です。値は捕獲演出Componentの調整値から渡します。 */
struct FCaptureTimeControlSettings
{
	/** Hit Stopの長さ（実時間・秒）。 */
	float HitStopDuration = 0.1f;
	/** Hit Stop後のSlowの長さ（実時間・秒）。 */
	float SlowDuration = 0.27f;
	/** Hit Stop中・Slow中のアニメーション再生倍率。 */
	float HitStopAnimRate = 0.01f;
	float SlowAnimRate = 0.3f;
	/** 移動の時間倍率にアニメーション再生倍率と同じ値を使うか。 */
	bool bMatchMovementToAnimation = true;
	/** Hit Stop中・Slow中の移動時間倍率（bMatchMovementToAnimationがfalseのときだけ使います）。 */
	float HitStopMoveScale = 0.01f;
	float SlowMoveScale = 0.3f;
};

/** 共有演出の開始からの経過時間で決まる、周囲のBoarの速さの段階です。 */
enum class ECaptureTimePhase : uint8
{
	/** ほぼ止める。 */
	HitStop,
	/** ゆっくり動かす。 */
	Slow,
	/** 元の速さへ戻す。 */
	Normal,
};

/** 周囲のBoarへ掛ける倍率です。 */
struct FCaptureTimeScale
{
	/** MeshのGlobalAnimRateScaleへ掛ける倍率。 */
	float AnimRate = 1.0f;
	/** 移動コンポーネントの演出用時間倍率。 */
	float MoveScale = 1.0f;
};

/**
 * 演出がMeshのアニメーション再生倍率を一時的に変えるときの控えです。
 * 自分が設定した値のまま残っている間だけ上書き・復元し、他の処理が倍率を変えたら以後は触りません。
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
	 * @param CurrentRate Meshの現在の倍率。初回は元の倍率として控え、2回目以降は自分が設定した値かを確かめます。
	 */
	TOptional<float> Apply(float CurrentRate, float Scale);

	/** 自分が設定した値のまま残っていれば、戻す値（元の倍率）を返します。呼んだ後は設定中ではなくなります。 */
	TOptional<float> Restore(float CurrentRate);
};

/** 捕獲時の局所減速の段階と倍率の決め方です。WorldもActorも持ちません。対象の収集・倍率の適用は捕獲演出Componentが行います。 */
struct REBOARGETCH_API FCaptureTimeControl
{
	/** 倍率の下限。0にするとアニメーション・移動が完全に止まって復帰計算が崩れるため。 */
	static constexpr float MinRate = 0.001f;

	/** 共有演出の開始からの経過時間での段階です。 */
	static ECaptureTimePhase GetPhase(float SharedAge, const FCaptureTimeControlSettings& Settings);

	/** Hit Stop・Slowそれぞれの倍率です（Normalなら1）。 */
	static FCaptureTimeScale GetScale(ECaptureTimePhase Phase, const FCaptureTimeControlSettings& Settings);
};
