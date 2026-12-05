#pragma once

#include "CoreMinimal.h"
#include "Presentation/PresentationAnimRate.h"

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
