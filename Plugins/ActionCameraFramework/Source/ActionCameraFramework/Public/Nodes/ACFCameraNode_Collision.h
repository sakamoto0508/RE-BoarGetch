#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Engine/EngineTypes.h"
#include "ACFCameraConstraintSolver.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "ACFCameraNode_Collision.generated.h"

/** Collision ノードの実行時の状態。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraCollisionState
{
	GENERATED_BODY()

	/** 今許されている、ピボットからの距離（戻るときはなめらかにする）。 */
	float CurrentDistance = 0.f;
	/** 前回の評価の遮られていない距離（「当たりから戻っている」のか「ズームアウトしている」のかを見分ける）。 */
	float LastFullDistance = 0.f;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;

	/** Constraint Solver の Deoccluder の状態（ただの C++ の状態で、構造体と一緒にコピーされる。大きさは固定）。 */
	FACFCameraDeoccluderState Deoccluder;
	/** Constraint Solver の構図の回復の状態。 */
	FACFCameraFramingRecoveryState Recovery;
};

/**
 * PostBlend: USpringArmComponent の確認のように、Rig のピボット（追従・軌道の対象）からカメラへの球の Sweep で、最終のカメラを
 * 壁の外に保つ。
 *
 * 要求のブレンドの後に1フレーム1回動き（ノードの一覧のどこにあっても）、ブレンドしているカメラのピボットを使うので、2つのカメラの
 * 間のブレンドがジオメトリを横切ることはない。UE の Camera Shake より前に動く（それは ACF の後に PlayerCameraManager が適用する）:
 * 壁から離れているには、ProbeRadius を Shake の移動の振幅より大きくする。
 *
 * 引き寄せは既定ですぐに行う（カメラが壁の中に入ることはない）。障害物が無くなった後に戻るのは ReturnDampingTime でなめらかにする。
 */
UCLASS(meta = (DisplayName = "Collision"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_Collision : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 壁や地面を調べる球の半径（cm）です。大きくするとカメラが障害物から離れやすくなります。0 は線で調べます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Probe", meta = (ClampMin = "0.0", Units = cm))
	float ProbeRadius = 12.f;

	/** 障害物として扱うトレースチャンネルです。Camera を使う場合、対象メッシュの Camera 応答を Block にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Probe")
	TEnumAsByte<ECollisionChannel> ProbeChannel = ECC_Camera;

	/** 障害物で押し込まれる際に、公転中心から保つ最小距離（cm）です。元のカメラ位置がそれより近い場合は元の距離を優先します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Probe", meta = (ClampMin = "0.0", Units = cm))
	float MinDistance = 20.f;

	/** 壁が迫ったときにカメラを手前へ寄せる時定数（秒）です。0 は即座に寄せます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damping", meta = (ClampMin = "0.0", UIMax = "0.5", Units = s))
	float PullInDampingTime = 0.f;

	/** 障害物がなくなりカメラが本来の距離に戻るときの時定数（秒）です。大きいほどゆっくり離れます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damping", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s))
	float ReturnDampingTime = 0.35f;

	/** ピボットの持ち主の Actor（追従の対象）を無視し、キャラクターが自分のカメラを遮らないようにする。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ignored Actors")
	bool bIgnorePivotActor = true;

	/** オンにすると注視対象のActorを壁判定から外します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ignored Actors")
	bool bIgnoreLookAtTargetActor = false;

	/** このプレイヤーが操作している Pawn（と、それに付いた Actor）を無視する。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ignored Actors")
	bool bIgnoreControlledPawn = true;

	/** Rig がピボットを公開しないとき（例: Fixed Pose だけ）の Sweep の始点: 追従の対象 + このオフセット。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Probe")
	FVector FallbackOriginOffset = FVector(0.f, 0.f, 60.f);

	/**
	 * Constraint Solver の1段目（Sweep の前に動く）: ピボットの周りでカメラを回したり引き寄せたりして、プレイヤーと重要な対象を
	 * 見えるように保つ。下の Sweep がやはり最後の決定権を持つ（壁にめり込まない）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraint Solver")
	FACFCameraDeoccluderSettings Deoccluder;

	/** Constraint Solver の3段目（Sweep の後）: カメラが押し込まれたとき、上限の中で FOV を広げる。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraint Solver")
	FACFCameraFramingRecoverySettings FramingRecovery;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::PostBlend; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraCollisionState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};

namespace ACFCameraCollision
{
	/**
	 * Origin から Desired への球の Sweep。Sweep がジオメトリの中から始まったら（ピボットが壁に押し付けられている）、始まった場所の
	 * Component を無視して1回だけやり直す。遮るものに当たれば true。そのとき OutHit.Location は接したときの球の中心。
	 */
	ACTIONCAMERAFRAMEWORK_API bool SweepCamera(const UWorld& World, const FVector& Origin, const FVector& Desired, float Radius,
		ECollisionChannel Channel, FCollisionQueryParams& Params, FHitResult& OutHit);

	/** デバッグ用の CVar ACF.Debug.Solver が 0 の間は false（見えなくなるのを防ぐ処理と構図の回復を迂回する）。 */
	ACTIONCAMERAFRAMEWORK_API bool IsSolverEnabled();

	inline const AActor* ActorOf(const UObject* Object)
	{
		if (const AActor* Actor = Cast<AActor>(Object))
		{
			return Actor;
		}
		const UActorComponent* Component = Cast<UActorComponent>(Object);
		return Component ? Component->GetOwner() : nullptr;
	}
}
