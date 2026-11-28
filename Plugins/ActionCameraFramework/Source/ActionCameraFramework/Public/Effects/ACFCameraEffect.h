#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/Object.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "ACFCameraEffect.generated.h"

struct FInstancedStruct;

/** エフェクトの層1つの評価の入力。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectContext
{
	FACFCameraEffectContext(const FACFCameraEvaluationContext& InEvaluation, const FACFCameraEffectParams& InParams, const FACFCameraPose& InCamera)
		: Evaluation(InEvaluation), Params(InParams), CameraPose(InCamera)
	{
	}

	/** このフレームの評価の状況。 */
	const FACFCameraEvaluationContext& Evaluation;
	/** 再生ごとのパラメータ。 */
	const FACFCameraEffectParams& Params;
	/** エフェクトを掛けるカメラ（要求のブレンドの後、どのエフェクトよりも前）。 */
	const FACFCameraPose& CameraPose;
	/** この層が始まってからの秒数（このフレームの分は進めてある）。 */
	float Time = 0.f;
	/** 再生ごとに決定的なシード（Params.RandomSeed かハンドルの ID）。 */
	int32 Seed = 0;
	/** 減衰・方向のあるエフェクトのための発生源があるか。 */
	bool bHasSource = false;
	/** 発生源の位置（bHasSource のときだけ有効）。 */
	FVector SourceLocation = FVector::ZeroVector;
	/** 動きに反応するエフェクト（Speed FOV / Roll）を動かす Actor: Params.TargetActor かプレイヤーの Pawn。 */
	const AActor* MotionTarget = nullptr;

	float GetDeltaTime() const { return Evaluation.DeltaTime; }
};

/**
 * カメラのエフェクトの層1つ（Punch、Recoil、Impulse、Shake、Speed FOV、Roll など）。
 *
 * カメラのノードと同じく、エフェクトは共有のプリセットの Instanced のサブオブジェクトで、実行時に変えてはいけない。再生ごとの状態は
 * GetRuntimeStateType() に置く（再生ごとに1回確保し、エフェクトが終わると解放する）。スタックは素の出力にエンベロープ・Weight・
 * 倍率・減衰・強さのカーブを掛け、動いている全ての層を成分ごとに合わせる（EACFCameraEffectBlendMode を参照）。
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, DontCollapseCategories, BlueprintType)
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect : public UObject
{
	GENERATED_BODY()

public:
	/** このレイヤーを再生に含めるかどうかです。オフにすると他のレイヤーとの違いを確認できます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	bool bEnabled = true;

	/** 再生開始時の立ち上がり、最大強度の維持、終了時の減衰を設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	FACFCameraEffectEnvelope Envelope;

	/** Override は優先度の小さい順に適用する（一番高いものが最後に上に来る）。Additive の層は無視する。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	int32 Priority = 0;

	/** このレイヤーの強さの倍率です。1 は設定どおり、0.5 は半分、0 は効果なしです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	/** 他のカメラ効果との合成方法です。Additive は加算、Override は上書き、Multiply は乗算です。処理対象は効果の種類によって異なります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	EACFCameraEffectBlendMode BlendMode = EACFCameraEffectBlendMode::Additive;

	/** 任意の、時間に対する強さ（開始からの秒数 → 倍率）。エンベロープに掛ける。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	TObjectPtr<UCurveFloat> IntensityCurve = nullptr;

	/** 発生源から遠いカメラほどエフェクトを弱める距離設定です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attenuation")
	FACFCameraEffectAttenuation DistanceAttenuation;

	virtual const UScriptStruct* GetRuntimeStateType() const { return nullptr; }

	/** 再生の最初の評価で呼ばれる。 */
	virtual void OnStart(const FACFCameraEffectContext& Context, FInstancedStruct* State) const {}

	/** エフェクトに止まるよう頼まれたときに呼ばれる（bImmediate = Release なし）。 */
	virtual void OnStop(FInstancedStruct* State, bool bImmediate) const {}

	/** 層が外されるときに1回呼ばれる（ここでリソースを解放する）。 */
	virtual void OnEnd(FInstancedStruct* State) const {}

	/** エンベロープの Release ではなく、層自身の寿命（例: Camera Shake の Blend Out）がいつ終わるかを決めるなら true。 */
	virtual bool HandlesOwnRelease() const { return false; }

	/** 追加の終わりの条件（終わった Shake）。 */
	virtual bool IsFinished(const FInstancedStruct* State) const { return false; }

	/** 素の出力（Weight 1）。DeltaTime <= 0 のときは状態を進めてはいけない。 */
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const {}
};

/**
 * 使い回せるカメラのエフェクト（Cinemachine の Impulse / Noise Profile にあたるもの）: 1つ以上の層を一緒に再生し、1つのハンドルで
 * 一緒に止める。例: 「重い着地」 = Impulse + Shake + FOV のパンチ。
 */
UCLASS(BlueprintType, meta = (ToolTip = "被弾や着地などで、一緒に再生する揺れ・押し戻し・画角変化を設定します。"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffectPreset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 同時に開始するカメラ効果です。例えば、被弾時の押し戻しと揺れを組み合わせられます。 */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Layers (効果レイヤー)")
	TArray<TObjectPtr<UACFCameraEffect>> Layers;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
