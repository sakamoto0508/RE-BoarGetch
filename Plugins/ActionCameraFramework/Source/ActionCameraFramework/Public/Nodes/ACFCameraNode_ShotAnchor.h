#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "ACFCameraNode_ShotAnchor.generated.h"

/** Shot Anchor が構図の中心にする点。 */
UENUM(BlueprintType)
enum class EACFCameraShotAnchorPoint : uint8
{
	FollowTarget,
	LookAtTarget,
	/** 追従の対象と注視の対象の間（Between Alpha: 0 = 追従、1 = 注視）。片方しか無ければそれを使う。 */
	Between,
};

/** カメラのオフセットを表す軸。 */
UENUM(BlueprintType)
enum class EACFCameraShotAnchorBasis : uint8
{
	World,
	/** 追従の対象の Yaw（攻撃側の向き）。 */
	FollowTargetYaw,
	/**
	 * 動きの軸: X = 追従の対象から注視の対象へ（攻撃側 → 対象、地面の平面上）、Y = その右、Z = 上。このように作ったショットは、
	 * レベルのどこで起きても、動きの同じ側を映す。
	 */
	LineOfAction,
};

/** Shot Anchor の実行時の状態（要求ごと）。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraShotAnchorState
{
	GENERATED_BODY()

	/** アンカーと軸が決まっているか。 */
	bool bHasFrame = false;
	/** アンカーの位置（ワールド座標）。 */
	FVector Anchor = FVector::ZeroVector;
	/** カメラのオフセットの軸（Basis）。 */
	FQuat Basis = FQuat::Identity;
	/** ピボットの持ち主の Actor（Collision で無視するため）。寿命は延ばさない。 */
	TWeakObjectPtr<const AActor> PivotActor;
};

/**
 * Body（+ 任意の狙い）: ショット（フィニッシャー・演出）の動きに対してカメラを置く。例: 「攻撃側 → 対象の線の右 350 cm、
 * 少し後ろで、真ん中を見る」。
 *
 * 動的なショット: 毎フレーム計算し直し（任意で Damping）、攻撃側と対象に追従する。
 * 固定のショット（Freeze At Shot Start）: アンカーと軸はショットの要求が有効になったときに1回だけ取り、その後は動かないので、
 * Actor が画面の中で動いてもカメラは止まったまま。
 *
 * アンカーを Rig のピボットとして公開する: Collision はアンカーからカメラへ Sweep するので、壁の後ろに置いたカメラは、壁を抜けずに
 * 動きの方へ引き寄せられる。対象を失ったら、最後のフレームを保つ。
 */
UCLASS(meta = (DisplayName = "Shot Anchor"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_ShotAnchor : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** カメラを置く基準点を、追従対象、注視対象、両者の中間から選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	EACFCameraShotAnchorPoint AnchorPoint = EACFCameraShotAnchorPoint::Between;

	/** Anchor Point が Between のときの基準点です。0 は追従対象、1 は注視対象、0.5 は中央です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "AnchorPoint == EACFCameraShotAnchorPoint::Between"))
	float BetweenAlpha = 0.5f;

	/** アンカーに足すワールドのオフセット（例: 胸の高さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	FVector AnchorOffset = FVector(0.f, 0.f, 80.f);

	/** カメラ位置のオフセットを測る軸を選びます。Line Of Action は追従対象から注視対象に向かう軸です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	EACFCameraShotAnchorBasis Basis = EACFCameraShotAnchorBasis::LineOfAction;

	/** アンカーからのカメラの位置（Basis の軸で。X 前、Y 右、Z 上）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	FVector CameraOffset = FVector(-120.f, 380.f, 40.f);

	/** 固定のショット: ショットの開始時にアンカー + 軸を取り、保つ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	bool bFreezeAtShotStart = false;

	/** 動的なショット: アンカーの時定数（0 = 固い）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s, EditCondition = "!bFreezeAtShotStart"))
	float DampingTime = 0.1f;

	/** アンカーを見る（オフなら、回転は上流のカメラや Look At のような Aim のノードから来る）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor")
	bool bAimAtAnchor = true;

	/** オンにすると下の Field Of View を使用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor", meta = (InlineEditConditionToggle))
	bool bOverrideFieldOfView = true;

	/** このショットの水平画角（度）です。大きいほど広い範囲が映ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shot Anchor", meta = (EditCondition = "bOverrideFieldOfView", UIMin = "5.0", UIMax = "170", ClampMin = "0.001", ClampMax = "360.0", Units = deg))
	float FieldOfView = 60.f;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraShotAnchorState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override;
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;

	/** 今の対象からのアンカー + 軸。どの対象も解決できなければ false。 */
	bool ComputeFrame(const FACFCameraNodeContext& Context, FVector& OutAnchor, FQuat& OutBasis, const AActor*& OutPivotActor) const;
};
