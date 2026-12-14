#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BoarEase.generated.h"

/** 補間の種類（DOTweenのEaseと同じ並び・同じ式）。In＝出だしがゆっくり、Out＝終わりがゆっくり、InOut＝両方。 */
UENUM(BlueprintType)
enum class EBoarEase : uint8
{
	Linear,
	InSine,
	OutSine,
	InOutSine,
	InQuad,
	OutQuad,
	InOutQuad,
	InCubic,
	OutCubic,
	InOutCubic,
	InQuart,
	OutQuart,
	InOutQuart,
	InQuint,
	OutQuint,
	InOutQuint,
	InExpo,
	OutExpo,
	InOutExpo,
	InCirc,
	OutCirc,
	InOutCirc,
	/** ばねのように行き過ぎて揺れる（Overshoot＝振幅、Period＝揺れの周期）。 */
	InElastic,
	OutElastic,
	InOutElastic,
	/** いったん逆へ戻ってから進む／行き過ぎて戻る（Overshoot＝戻りの大きさ）。 */
	InBack,
	OutBack,
	InOutBack,
	/** 床で跳ねるように進む。 */
	InBounce,
	OutBounce,
	InOutBounce,
};

/** DOTweenの既定の Overshoot（Back の戻りの大きさ、Elastic の振幅）。 */
inline constexpr float BoarEaseDefaultOvershoot = 1.70158f;

/** Easeの式。WorldもActorも使わない。 */
struct REBOARGETCH_API FBoarEase
{
	/**
	 * 進み（0～1、範囲外は丸める）をEaseで変換します。0で0、1で1。Back・Elasticは途中で0～1の外へ出ます。
	 * Overshoot：Backの戻りの大きさ・Elasticの振幅（1未満のElasticは1として扱う）。Period：Elasticの周期（0以下ならDOTweenの既定）。
	 */
	static float Evaluate(EBoarEase Ease, float Alpha, float Overshoot = BoarEaseDefaultOvershoot, float Period = 0.f);
};

/** 時間とEaseの組（DOTweenの SetEase(Ease, overshoot, period) と同じ調整項目）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarTweenSettings
{
	GENERATED_BODY()

	/** かける時間（秒）。0なら一瞬で終わります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tween", meta = (ClampMin = "0", Units = "s"))
	float Duration = .2f;

	/** 補間の進み方を決めるイージングの種類。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tween")
	EBoarEase Ease = EBoarEase::OutQuad;

	/** Back：戻り・行き過ぎの大きさ。Elastic：振幅（1以上）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tween", meta = (ClampMin = "0"))
	float Overshoot = BoarEaseDefaultOvershoot;

	/** Elastic：揺れの周期（0ならDOTweenの既定）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tween", meta = (ClampMin = "0"))
	float Period = 0.f;

	FBoarTweenSettings() = default;
	FBoarTweenSettings(float InDuration, EBoarEase InEase) : Duration(InDuration), Ease(InEase) {}

	/** 開始からElapsed秒の進み（Ease後）。Duration以降は1。 */
	float Evaluate(float Elapsed) const;
};

/** BPからEaseを使うための関数。 */
UCLASS()
class REBOARGETCH_API UBoarEaseLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 進み（0～1）をEaseで変換します（DOTweenと同じ式）。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|Ease")
	static float BoarEase(EBoarEase Ease, float Alpha, float Overshoot = 1.70158f, float Period = 0.f);
};
