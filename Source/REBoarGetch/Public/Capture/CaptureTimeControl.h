#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/PresentationAnimRate.h"

/** 捕獲時の局所減速（Hit Stop → Slow）の調整値です。値は捕獲演出Componentの調整値から渡します。 */
struct FCaptureTimeControlSettings
{
	/** Hit Stopの長さ（実時間・秒）。 */
	float HitStopDuration = 0.1f;
	/** Hit Stop後のSlowの長さ（実時間・秒）。 */
	float SlowDuration = 0.27f;
	/** Hit Stop中に周囲のBoarへ適用するアニメーション再生倍率。 */
	float HitStopAnimRate = 0.01f;
	/** Hit Stop後のSlow中に周囲のBoarへ適用するアニメーション再生倍率。 */
	float SlowAnimRate = 0.3f;
	/** 移動の時間倍率にアニメーション再生倍率と同じ値を使うか。 */
	bool bMatchMovementToAnimation = true;
	/** Hit Stop中の移動時間倍率。アニメーションに同期させない場合に使います。 */
	float HitStopMoveScale = 0.01f;
	/** Slow中の移動時間倍率。アニメーションに同期させない場合に使います。 */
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

/** 捕獲時の局所減速の段階と倍率の決め方です。WorldもActorも持ちません。対象の収集・倍率の適用はFCaptureLocalSlowが行います。 */
struct REBOARGETCH_API FCaptureTimeControl
{
	/** 倍率の下限。0にするとアニメーション・移動が完全に止まって復帰計算が崩れるため。 */
	static constexpr float MinRate = 0.001f;

	/** 共有演出の開始からの経過時間での段階です。 */
	static ECaptureTimePhase GetPhase(float SharedAge, const FCaptureTimeControlSettings& Settings);

	/** Hit Stop・Slowそれぞれの倍率です（Normalなら1）。 */
	static FCaptureTimeScale GetScale(ECaptureTimePhase Phase, const FCaptureTimeControlSettings& Settings);
};

class ABoarBase;
class UWorld;

/** 共有演出1回分の局所減速。対象は弱参照で追跡し、変更したアニメーションと移動の演出用倍率を復元します。 */
class FCaptureLocalSlow
{
public:
	/** 前回の対象を破棄します。新しい共有演出の開始時に呼びます。 */
	void Reset();
	/** 指定地点の周囲（半径はcm）の未捕獲Boarを追加します。登録済みの対象の復元値は保持します。 */
	void Collect(UWorld* World, const FVector& Center, float Radius);
	/** 同じ倍率を重ねずに適用し、無効または捕獲済みの対象を取り除きます。 */
	void Apply(const FCaptureTimeScale& Scale);
	/** 自分が変更した倍率を復元します。Pause解除後も再適用できるよう対象は保持します。 */
	void Restore();

private:
	/** 1体分の局所減速の復元状態。 */
	struct FSlowedBoar
	{
		/** 減速対象の寿命を延長しない弱参照。 */
		TWeakObjectPtr<ABoarBase> Boar;
		/** MeshのGlobalAnimRateScaleの控え。 */
		FPresentationAnimRate AnimRate;
		/** 移動コンポーネントの演出用時間倍率の控え。 */
		FPresentationAnimRate MoveScale;
	};

	/** 自分が設定した値が残っている場合だけ、1体分の倍率を復元します。 */
	static void RestoreBoar(FSlowedBoar& Slowed);

	/** 現在の共有演出で集めた減速対象。 */
	TArray<FSlowedBoar> SlowedBoars;
};
