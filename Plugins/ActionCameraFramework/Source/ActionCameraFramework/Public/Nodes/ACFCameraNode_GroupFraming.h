#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraTargetGroup.h"
#include "ACFCameraNode_GroupFraming.generated.h"

/** Group Framing が被写体をどう収めるか。 */
UENUM(BlueprintType)
enum class EACFCameraGroupFramingMode : uint8
{
	/** カメラを視線の軸に沿って動かす（遠近感を保つ。後で Collision で縮められることがある）。 */
	Distance,
	/** 視野角だけを変える（カメラの位置は変えない。狭い場所でも働く）。 */
	FieldOfView,
	/** まず動かし（Max Dolly In / Out の中で）、それで足りなければ FOV も変える。 */
	DistanceThenFieldOfView,
};

/** Group Framing が被写体を画面から出さないだけか、画面を積極的に満たすか。 */
UENUM(BlueprintType)
enum class EACFCameraGroupFramingPolicy : uint8
{
	/** 被写体が構図の範囲から出そうなときだけ引く・広げる。入ってくるカメラを寄せることはしない。 */
	KeepInside,
	/** 被写体が構図の範囲を満たすよう、寄る・引く（ズームイン・ズームアウト）。 */
	Fill,
};

/** Group Framing の実行時の状態: 入ってくるカメラに対する調整。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraGroupFramingState
{
	GENERATED_BODY()

	/** 視線の軸に沿って後ろへ動いた距離（負 = 寄った）。 */
	float Dolly = 0.f;
	/** 入ってくる FOV に足した角度（degree）。 */
	float FovDelta = 0.f;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
};

/**
 * Framing: 複数の被写体（要求の Target Group と、任意でその Follow / Look At の対象）を、それぞれの Radius の球として、画面の
 * FramingSize の中に保つ。
 *
 * Body（位置）と Aim（回転）の後に動く: 回転は確定しているので、被写体の球ごとに、その球が構図の矩形に触れる視線の軸に沿った
 * 正確な距離、または視野角を計算し、一番厳しいものを使う。カメラは回さない: グループを狙うには、Look At / Rotation Composer
 * （Target Source = Target Group）か Lock-On ノードを使う。
 *
 * Weight: この判定では、メンバーを重み付きの中心へ (1 - Weight / 最大の Weight) だけ引き寄せるので、軽いメンバーは少し画面から
 * 出ることがあり、フェードインするメンバー（Weight 0 -> 1）はカメラをなめらかに動かす。
 * 被写体 0: 調整はゆっくり無くなる。被写体 1: その球だけを収める（Radius が効く）。
 * 調整は Damping され（広げるのは速く、狭めるのはゆっくり）、入ってくるカメラに対する相対値なので、たまることはなく、Body / Aim の
 * ノードは自分の Damping を保つ。
 */
UCLASS(meta = (DisplayName = "Group Framing"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_GroupFraming : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 要求の Target Group のメンバーを収める。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Subjects")
	bool bFrameTargetGroup = true;

	/** 要求の Follow Target も収める（例: Lock-On のカメラのプレイヤー）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Subjects")
	FACFCameraFramingSubjectSettings FollowTargetSubject;

	/** 要求の Look At Target も収める（例: Lock-On の敵）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Subjects")
	FACFCameraFramingSubjectSettings LookAtTargetSubject;

	/** 複数の被写体を画面に収めるため、距離と画角のどちらをどう補正するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing")
	EACFCameraGroupFramingMode Mode = EACFCameraGroupFramingMode::DistanceThenFieldOfView;

	/** 被写体が枠から出るときだけ補正するか、枠を満たすようにも補正するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing")
	EACFCameraGroupFramingPolicy Policy = EACFCameraGroupFramingPolicy::KeepInside;

	/** 被写体の球が中に収まらなければならない画面の範囲（1 = 幅・高さ全体、中央）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	FVector2D FramingSize = FVector2D(0.8f, 0.8f);

	/** カメラが被写体へ寄ってよい距離（Fill のときだけ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "0.0", Units = cm))
	float MaxDollyIn = 300.f;

	/** カメラが後ろへ引いてよい距離。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "0.0", Units = cm))
	float MaxDollyOut = 1200.f;

	/** 被写体（その球を含む）はカメラの前に少なくともこの距離離れていなければならない。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "0.0", Units = cm))
	float NearClearance = 30.f;

	/** グループ構図で使用する水平画角の下限（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "5.0", ClampMax = "170.0", Units = deg))
	float MinFieldOfView = 30.f;

	/** グループ構図で使用する水平画角の上限（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Framing", meta = (ClampMin = "5.0", ClampMax = "170.0", Units = deg))
	float MaxFieldOfView = 100.f;

	/** 引く・広げるときの時定数（被写体が出そう: 速く反応する）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damping", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s))
	float WidenDampingTime = 0.15f;

	/** 寄る・狭めるときの時定数（落ち着いて）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damping", meta = (ClampMin = "0.0", UIMax = "3.0", Units = s))
	float NarrowDampingTime = 0.8f;

	/** 全ての被写体が収まるのに必要な、視線の軸に沿ったカメラの移動（正 = 後ろ）。純粋な関数（テスト用）。 */
	static double ComputeRequiredDolly(const FACFCameraFramingSubjects& Subjects, const FVector& CameraLocation, const FRotator& CameraRotation,
		float FieldOfView, float AspectRatio, const FVector2D& FramingSize, float NearClearance, float HorizontalFovScale = 1.f);

	/**
	 * CameraLocation から全ての被写体が収まる姿勢の視野角（被写体がカメラの後ろにあれば MaxFov）。
	 * HorizontalFovScale: 視点の、描画される FOV と姿勢の FOV の tan の比（FACFCameraEvaluationContext。1 = MaintainXFOV）。
	 */
	static double ComputeRequiredFov(const FACFCameraFramingSubjects& Subjects, const FVector& CameraLocation, const FRotator& CameraRotation,
		float AspectRatio, const FVector2D& FramingSize, float NearClearance, float MaxFov, float HorizontalFovScale = 1.f);

	/** Weight の規則を適用する: メンバーを重み付きの中心へ引き寄せる（その場で）。空なら false。 */
	static bool ApplyWeights(FACFCameraFramingSubjects& InOutSubjects, FVector& OutCenter);

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Framing; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraGroupFramingState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
