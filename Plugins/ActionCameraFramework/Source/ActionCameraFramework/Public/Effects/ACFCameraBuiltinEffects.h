#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Effects/ACFCameraEffect.h"
#include "ACFCameraBuiltinEffects.generated.h"

// -------------------------------------------------------------------------------------------------
// Punch

/** エンベロープで形を付けた、瞬間的なカメラの蹴り: 位置・回転・FOV のオフセット（ダッシュの FOV のパンチにも）。 */
UCLASS(meta = (DisplayName = "Camera Punch"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_Punch : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_Punch();

	/** カメラ位置に加えるオフセット（cm）です。軸は Space で選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Punch")
	FVector Location = FVector(-30.f, 0.f, 0.f);

	/** パンチの位置オフセットをカメラ軸またはワールド軸で指定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Punch")
	EACFCameraEffectSpace Space = EACFCameraEffectSpace::Camera;

	/** カメラの向きに加える回転量（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Punch")
	FRotator Rotation = FRotator::ZeroRotator;

	/** degree（Additive）、絶対的な FOV（Override）、または倍率（Multiply）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Punch")
	float FOV = 0.f;

	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};

// -------------------------------------------------------------------------------------------------
// Recoil

/** 反動の層の、再生ごとの状態。 */
USTRUCT()
struct FACFCameraRecoilState
{
	GENERATED_BODY()
	/** 今回の発射の Yaw のばらつき（degree）。 */
	float Yaw = 0.f;
	/** 今回の発射の Roll のばらつき（degree）。 */
	float Roll = 0.f;
};

/** 攻撃の反動: 後ろへの蹴りと上向きの Pitch に、発射ごとのランダムな Yaw / Roll のばらつき。発射ごとに重なる。 */
UCLASS(meta = (DisplayName = "Camera Recoil"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_Recoil : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_Recoil();

	/** カメラが後ろへ動く距離（cm。PreCollision）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (Units = cm))
	float KickBack = 12.f;

	/** 反動でカメラが上向きに跳ねる角度（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (Units = cm))
	float KickUp = 2.f;

	/** 上向きの Pitch（degree。PostCollision）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (Units = deg))
	float PitchKick = 2.5f;

	/** 発射ごとの [-YawSpread, YawSpread] のランダムな Yaw。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.0", Units = deg))
	float YawSpread = 0.8f;

	/** 再生ごとに選ぶランダムなロール角の最大幅です。実際の角度はこの値の負から正の範囲です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.0", Units = deg))
	float RollSpread = 1.f;

	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraRecoilState::StaticStruct(); }
	virtual void OnStart(const FACFCameraEffectContext& Context, FInstancedStruct* State) const override;
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};

// -------------------------------------------------------------------------------------------------
// Impulse

UENUM(BlueprintType)
enum class EACFCameraImpulseDirection : uint8
{
	/** 発生源からカメラへ（爆発）。無ければ Params.Direction・カメラの上。 */
	AwayFromSource,
	/** Params.Direction（ワールド）。無ければ Fixed。 */
	ParamsDirection,
	/** Space での FixedDirection。 */
	Fixed,
};

/** 衝撃の層の、再生ごとの状態。 */
USTRUCT()
struct FACFCameraImpulseState
{
	GENERATED_BODY()
	/** 開始時に決めたワールドの方向（衝撃はカメラと一緒に回らない）。 */
	FVector Direction = FVector::UpVector;
};

/**
 * 衝撃（爆発、着地、ヒット）: ある方向への変位。任意で減衰する波として振動し（Frequency > 0）、回転の蹴りも付けられる。
 * 距離による減衰は DistanceAttenuation。ノイズの Shake ではなく、1つの決定的な波形: ノイズには Camera Shake の層を使う。
 */
UCLASS(meta = (DisplayName = "Camera Impulse"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_Impulse : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_Impulse();

	/** 衝撃がカメラを押す方向の決め方です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse")
	EACFCameraImpulseDirection DirectionMode = EACFCameraImpulseDirection::AwayFromSource;

	/** 方向を固定する場合に使用するベクトルです。基準軸は Space で選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse")
	FVector FixedDirection = FVector(0.f, 0.f, -1.f);

	/** 固定方向を指定する座標系です。World はワールド軸、Camera はカメラ軸です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse")
	EACFCameraEffectSpace Space = EACFCameraEffectSpace::World;

	/** 衝撃でカメラを移動させる振幅（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse", meta = (Units = cm))
	float Amplitude = 25.f;

	/** 1秒あたりの振動の回数（0 = エンベロープで形を付けた1回の押し）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse", meta = (ClampMin = "0.0"))
	float Frequency = 12.f;

	/** 回転の蹴り（degree）。同じ波で振動する。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulse")
	FRotator RotationAmplitude = FRotator(1.5f, 0.f, 1.f);

	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraImpulseState::StaticStruct(); }
	virtual void OnStart(const FACFCameraEffectContext& Context, FInstancedStruct* State) const override;
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};

// -------------------------------------------------------------------------------------------------
// Camera Shake（UE の UCameraShakeBase を使う）

/** Camera Shake の層の、再生ごとの状態。 */
USTRUCT()
struct FACFCameraShakeLayerState
{
	GENERATED_BODY()

	/** ACF が持つ Shake のインスタンス。PlayerCameraManager には登録しないので、UE がこれを二重に適用することはない。 */
	UPROPERTY()
	TObjectPtr<UCameraShakeBase> Shake = nullptr;
};

/**
 * 標準の UCameraShakeBase（波の発振器、Perlin ノイズ、シーケンスなど、どのパターンでも）を ACF のパイプラインの中で再生する:
 * Shake はカメラのコピーで評価し、その位置の差分は PreCollision へ（Collision を通す）、回転・FOV の差分は PostCollision へ送る。
 * Shake 自身の Blend In / Out と長さを使い、層のエンベロープの既定は「Shake が終わるまで」。Shake のポストプロセスの出力は、UE と
 * 同じく PlayerCameraManager へ渡す。
 */
UCLASS(meta = (DisplayName = "Camera Shake (UE)"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_Shake : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_Shake();

	/** 再生する UE Camera Shake のクラスです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shake")
	TSubclassOf<UCameraShakeBase> ShakeClass;

	/** UE Camera Shake に渡す強度倍率です。1 はクラスの設定どおりです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shake", meta = (ClampMin = "0.0"))
	float ShakeScale = 1.f;

	/** 揺れをカメラとワールドのどちらの座標系で再生するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shake")
	ECameraShakePlaySpace PlaySpace = ECameraShakePlaySpace::CameraLocal;

	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraShakeLayerState::StaticStruct(); }
	virtual void OnStart(const FACFCameraEffectContext& Context, FInstancedStruct* State) const override;
	virtual void OnStop(FInstancedStruct* State, bool bImmediate) const override;
	virtual void OnEnd(FInstancedStruct* State) const override;
	virtual bool HandlesOwnRelease() const override { return true; }
	virtual bool IsFinished(const FInstancedStruct* State) const override;
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};

// -------------------------------------------------------------------------------------------------
// 速さに応じた FOV

/** 動きに反応する層（Speed FOV・Roll）の、再生ごとの状態。 */
USTRUCT()
struct FACFCameraMotionState
{
	GENERATED_BODY()
	/** 前回の対象の位置（ワールド座標）。 */
	FVector PreviousLocation = FVector::ZeroVector;
	/** 前回の対象の Yaw（degree）。 */
	float PreviousYaw = 0.f;
	/** 動きを測る対象。寿命は延ばさない。 */
	TWeakObjectPtr<const AActor> Target;
	/** なめらかにした今の値（FOV の degree か Roll の degree）。 */
	float Value = 0.f;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
};

/** 対象の速さで FOV を広げる（ダッシュ・スプリントの感じ）。ふつうは無限の Sustain で1回再生する。 */
UCLASS(meta = (DisplayName = "Speed FOV"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_SpeedFOV : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_SpeedFOV();

	/** この速さより下では変えない。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (ClampMin = "0.0"))
	float MinSpeed = 300.f;

	/** 画角の変化が最大に達する速度（cm/s）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (ClampMin = "0.0"))
	float MaxSpeed = 1200.f;

	/** MaxSpeed で足す角度（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (Units = deg))
	float FOVAtMaxSpeed = 15.f;

	/** このエフェクトを含むカメラの FOV を [MinFOV, MaxFOV] に収める（適用する先の FOV に対して）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (Units = deg))
	float MinFOV = 30.f;

	/** 速度連動の効果を適用したあとの水平画角の上限（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (Units = deg))
	float MaxFOV = 110.f;

	/** 広げる・狭めるときの時定数（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (ClampMin = "0.0", Units = s))
	float RiseTime = 0.25f;

	/** 減速で画角を狭めるときの時定数（秒）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV", meta = (ClampMin = "0.0", Units = s))
	float FallTime = 0.5f;

	/** オンにするとジャンプや落下の上下速度を画角補正の計算から外します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed FOV")
	bool bIgnoreVerticalSpeed = true;

	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraMotionState::StaticStruct(); }
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};

// -------------------------------------------------------------------------------------------------
// Roll

/** 対象の曲がりと横の動きに合わせてカメラを傾ける（Roll のオフセット。なめらかにする）。 */
UCLASS(meta = (DisplayName = "Camera Roll"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraEffect_Roll : public UACFCameraEffect
{
	GENERATED_BODY()

public:
	UACFCameraEffect_Roll();

	/** 対象の Yaw の速さ（degree/s）あたりの Roll（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roll")
	float RollPerYawRate = 0.02f;

	/** カメラに対する横の速さ（cm/s）あたりの Roll（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roll")
	float RollPerLateralSpeed = 0.006f;

	/** この効果でカメラが傾く最大角度（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roll", meta = (ClampMin = "0.0", Units = deg))
	float MaxRoll = 6.f;

	/** 目標の Roll への時定数（水平に戻るときも）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roll", meta = (ClampMin = "0.0", Units = s))
	float ResponseTime = 0.2f;

	/** 傾きが小さくなるときの時定数（秒）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roll", meta = (ClampMin = "0.0", Units = s))
	float ReturnTime = 0.4f;

	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraMotionState::StaticStruct(); }
	virtual void Evaluate(const FACFCameraEffectContext& Context, FInstancedStruct* State, FACFCameraEffectOutput& Out) const override;
};
