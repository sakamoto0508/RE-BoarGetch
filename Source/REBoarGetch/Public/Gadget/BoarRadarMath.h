#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "BoarRadarMath.generated.h"

/** ボアレーダーの探知強度の計算に使う調整値です。Actor・Widgetに依存せず、テストから直接渡せます。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarRadarSignalSettings
{
	GENERATED_BODY()

	/** 最大探知距離（cm）。XYZを含む3D直線距離で判定します。0以下なら探知しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxDetectionRange = 4000.0f;

	/** 真後ろの対象に使う方向係数です。正面は1、真横はこの値と1の中間になります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinDirectionFactor = 0.3f;

	/**
	 * 水平距離がこの値以下の対象（真上・真下）は向きを決められないため、真横と同じ中立の方向係数を使います（cm）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", Units = "cm"))
	float NeutralHorizontalRadius = 25.0f;

	/**
	 * 水平距離がこの値以上なら向きだけで方向係数を決めます（cm）。NeutralHorizontalRadiusとの間は中立値から滑らかに補間し、
	 * 真上付近を通り過ぎたときに反応が急変しないようにします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", Units = "cm"))
	float FullDirectionHorizontalRadius = 100.0f;
};

/** 1体の対象に対する探知強度とその内訳です。デバッグ表示にもそのまま使います。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarRadarSignal
{
	GENERATED_BODY()

	/** 3D直線距離（cm）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Radar")
	float Distance = 0.0f;

	/** 距離係数（0〜1）。Clamp(1 - Distance / MaxDetectionRange, 0, 1)。 */
	UPROPERTY(BlueprintReadOnly, Category = "Radar")
	float DistanceFactor = 0.0f;

	/** 方向係数（MinDirectionFactor〜1）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Radar")
	float DirectionFactor = 0.0f;

	/** 最終探知強度（0〜1）。DistanceFactor * DirectionFactor。 */
	UPROPERTY(BlueprintReadOnly, Category = "Radar")
	float Strength = 0.0f;
};

/** ボアレーダーの探知強度の計算です。World・Actorを持たない純粋な計算だけを置きます。 */
struct REBOARGETCH_API FBoarRadarMath
{
	/** 距離係数です。Rangeが0以下、または距離が負・非数なら0を返します。 */
	static float ComputeDistanceFactor(float Distance, float Range);

	/** 向きを決められない対象（真上・真下・ゼロベクトル）に使う中立の方向係数です（真横と同じ値）。 */
	static float ComputeNeutralDirectionFactor(const FBoarRadarSignalSettings& Settings);

	/**
	 * 方向係数です。ForwardとToTargetを水平XY面へ投影し、正規化した内積から
	 * Lerp(MinDirectionFactor, 1, (Dot + 1) / 2) を求めます。水平の差が小さい対象とForwardのゼロベクトルは中立値を使います。
	 */
	static float ComputeDirectionFactor(const FVector& Forward, const FVector& ToTarget, const FBoarRadarSignalSettings& Settings);

	/** Originから見たTargetの探知強度とその内訳です。 */
	static FBoarRadarSignal ComputeSignal(
		const FVector& Origin, const FVector& Forward, const FVector& Target, const FBoarRadarSignalSettings& Settings);
};

/** 探知対象の切替を安定させる調整値です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarRadarTargetSwitchSettings
{
	GENERATED_BODY()

	/** 現在の対象より、この値以上強い候補だけを切替の候補にします（強度の差、0〜1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SwitchThreshold = 0.15f;

	/** 切替の候補が、この秒数続けて優勢な場合に切り替えます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", Units = "s"))
	float SwitchDelay = 0.25f;

	/** 対象を選んでから、この秒数は別の有効な候補へ切り替えません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radar", meta = (ClampMin = "0.0", Units = "s"))
	float MinTargetHoldTime = 0.35f;
};

/** 1回の探知で得た候補です。Strengthが0以下の候補は選ばれません。 */
struct FBoarRadarCandidate
{
	TWeakObjectPtr<const AActor> Actor;
	FBoarRadarSignal Signal;
};

/**
 * 最も強く反応する1体を選び、僅差で対象が高速に入れ替わらないようにする選択状態です。
 * 現在の対象が候補から消えた（収容・破棄・範囲外）場合は、待たずにその時点で選び直します。
 */
class REBOARGETCH_API FBoarRadarTargetSelector
{
public:
	/** 候補から今回の対象を決めます。DeltaSecondsは前回の呼び出しからの経過時間です。対象がいなければnullを返します。 */
	const AActor* Update(TConstArrayView<FBoarRadarCandidate> Candidates, float DeltaSeconds, const FBoarRadarTargetSwitchSettings& Settings);

	/** 対象・強度・切替待ちを初期化します。 */
	void Reset();

	const AActor* GetTarget() const { return Target.Get(); }
	/** 現在の対象の強度と内訳です。対象がいなければすべて0です。 */
	const FBoarRadarSignal& GetSignal() const { return Signal; }
	/** 切替を待っている候補です（デバッグ表示用）。 */
	const AActor* GetChallenger() const { return Challenger.Get(); }
	float GetChallengerTime() const { return ChallengerTime; }
	float GetTargetHeldTime() const { return TargetHeldTime; }

private:
	void SelectTarget(const FBoarRadarCandidate* Candidate);

	TWeakObjectPtr<const AActor> Target;
	FBoarRadarSignal Signal;
	float TargetHeldTime = 0.0f;
	TWeakObjectPtr<const AActor> Challenger;
	float ChallengerTime = 0.0f;
};
