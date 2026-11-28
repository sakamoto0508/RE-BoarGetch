#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"
#include "ACFCameraEffectTypes.generated.h"

class AActor;
class UCurveFloat;

/** エフェクトが書く成分。位置は Collision の前、回転・FOV は後に適用する。 */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EACFCameraEffectChannel : uint8
{
	None = 0 UMETA(Hidden),
	Location = 1 << 0,
	Rotation = 1 << 1,
	FOV = 1 << 2,
};
ENUM_CLASS_FLAGS(EACFCameraEffectChannel);

/**
 * エフェクトが書く各成分で、カメラとどう合わせるか。成分ごとの順序は
 * Override（Priority の小さい順に、それぞれ Weight で補間）→ Multiply（FOV だけ）→ Additive。
 */
UENUM(BlueprintType)
enum class EACFCameraEffectBlendMode : uint8
{
	/** カメラに足すオフセット（Shake、パンチ、反動、Roll、速さによる FOV の degree）。順序に依存しない。 */
	Additive,
	/** エフェクトの Weight でその成分を近づける絶対値（例: ダッシュの固定の FOV）。優先度の一番高いものが勝つ。 */
	Override,
	/** FOV の倍率（1 = そのまま）。他の成分は Multiply を無視する。 */
	Multiply,
};

/** 位置・回転のオフセットの空間。 */
UENUM(BlueprintType)
enum class EACFCameraEffectSpace : uint8
{
	/** カメラからの相対（X = 前、Y = 右、Z = 上）。 */
	Camera,
	World,
};

UENUM(BlueprintType)
enum class EACFCameraEnvelopeShape : uint8
{
	Linear,
	/** Smoothstep の傾斜（傾斜の始めと終わりで速度が飛ばない）。 */
	Smooth,
};

/**
 * Attack → Sustain → Release の強さのエンベロープ（0..1）。
 * Sustain < 0 なら、エフェクトを止めるまで（Shake なら Shake が終わるまで）保つ。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectEnvelope
{
	GENERATED_BODY()

	/** 効果が最大強度に達するまでの秒数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Envelope", meta = (ClampMin = "0.0", Units = s))
	float Attack = 0.02f;

	/** 最大の強さを保つ秒数。負なら止めるまで。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Envelope", meta = (Units = s))
	float Sustain = 0.f;

	/** 効果が終了するとき、強度が0になるまでの秒数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Envelope", meta = (ClampMin = "0.0", Units = s))
	float Release = 0.25f;

	/** 立ち上がりと減衰に使う補間の形です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Envelope")
	EACFCameraEnvelopeShape Shape = EACFCameraEnvelopeShape::Smooth;

	bool IsInfinite() const { return Sustain < 0.f; }
	/** 全体の長さ。無限なら負の値。 */
	float GetDuration() const { return IsInfinite() ? -1.f : Attack + Sustain + Release; }

	/** 止めていないときの、Time での強さ。 */
	float Evaluate(float Time) const;
	/** ReleaseStart に ReleaseFrom の強さから始めた Release 中の強さ。 */
	float EvaluateRelease(float Time, float ReleaseStart, float ReleaseFrom) const;
	float ShapeRamp(float T) const;
};

/** 発生源（爆発、着地点）からの距離による減衰。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectAttenuation
{
	GENERATED_BODY()

	/** 発生源からの距離に応じて効果を弱めるかどうかです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attenuation", meta = (InlineEditConditionToggle))
	bool bEnabled = false;

	/** 発生源からこの距離までは最大の強さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attenuation", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = cm))
	float InnerRadius = 300.f;

	/** この距離から先は強さ 0。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attenuation", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = cm))
	float OuterRadius = 2000.f;

	/** 任意の減衰: 正規化した距離（0 = 内側、1 = 外側）→ 強さ。未設定なら線形。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attenuation", meta = (EditCondition = "bEnabled"))
	TObjectPtr<UCurveFloat> Falloff = nullptr;

	float Evaluate(float Distance) const;
};

/** 再生したエフェクトのプリセット1つの、中身を見せない ID。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectHandle
{
	GENERATED_BODY()

	FACFCameraEffectHandle() = default;
	explicit FACFCameraEffectHandle(int32 InId) : Id(InId) {}

	bool IsValid() const { return Id != INDEX_NONE; }
	void Invalidate() { Id = INDEX_NONE; }
	int32 GetId() const { return Id; }
	bool operator==(const FACFCameraEffectHandle& Other) const { return Id == Other.Id; }
	bool operator!=(const FACFCameraEffectHandle& Other) const { return Id != Other.Id; }
	FString ToString() const { return IsValid() ? FString::Printf(TEXT("ACFEffect#%d"), Id) : TEXT("ACFEffect#None"); }

private:
	/** エフェクトの ID（INDEX_NONE なら無効）。 */
	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/** 再生ごとのパラメータ（プリセットは共有され、変わらない）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectParams
{
	GENERATED_BODY()

	/** 全ての層の Weight に掛ける倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect", meta = (ClampMin = "0.0"))
	float Scale = 1.f;

	/** 距離による減衰と「発生源から」の衝撃に使う発生源（SourceActor が設定されていないときに使う）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect", meta = (InlineEditConditionToggle))
	bool bUseSourceLocation = false;

	/** 発生源の位置（ワールド座標）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect", meta = (EditCondition = "bUseSourceLocation"))
	FVector SourceLocation = FVector::ZeroVector;

	/** 動く発生源（弱参照）。破棄されたら、最後に分かっている位置を保つ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TWeakObjectPtr<AActor> SourceActor;

	/** その動きで Speed FOV / Roll を動かす Actor。空ならプレイヤーの Pawn。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TWeakObjectPtr<AActor> TargetActor;

	/** 設定すると、このオブジェクトが破棄されたときにエフェクトがすぐ止まる。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TWeakObjectPtr<UObject> Instigator;

	/** 発生源の無い衝撃のワールドの方向（ゼロ = 縦の揺れのためのカメラの上）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	FVector Direction = FVector::ZeroVector;

	/** ランダムなエフェクト（反動のばらつき）のシード。0 = ハンドルから作る（再生ごとに決定的なまま）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	int32 RandomSeed = 0;
};

/** 動いているエフェクトの読み取り専用の様子（Blueprint・デバッグ用）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectInfo
{
	GENERATED_BODY()

	/** エフェクトのハンドル。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	FACFCameraEffectHandle Handle;

	/** プリセットの名前。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	FName PresetName;

	/** 再生してからの秒数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	float Time = 0.f;

	/** 今の層の Weight の最大（エンベロープ x 倍率 x 減衰 x カーブ）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	float Weight = 0.f;

	/** 動いている層の数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	int32 ActiveLayers = 0;

	/** 止めている途中（Release 中）か。 */
	UPROPERTY(BlueprintReadOnly, Category = "Effect")
	bool bStopping = false;
};

/** エフェクトの層1つがこのフレームに作ったもの（Weight を掛ける前）。 */
struct FACFCameraEffectOutput
{
	/** 書いた成分。 */
	EACFCameraEffectChannel Channels = EACFCameraEffectChannel::None;
	/** Additive: オフセット（LocationSpace で）。Override: ワールドの絶対位置。 */
	FVector Location = FVector::ZeroVector;
	/** Location の空間。 */
	EACFCameraEffectSpace LocationSpace = EACFCameraEffectSpace::Camera;
	/** Additive: Pitch / Yaw / Roll のオフセット（degree）。Override: 絶対的な回転。 */
	FRotator Rotation = FRotator::ZeroRotator;
	/** Additive: degree。Override: 絶対的な FOV。Multiply: 倍率。 */
	float FOV = 0.f;

	void Reset() { *this = FACFCameraEffectOutput(); }
};
