#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"
#include "ACFCameraTargetTracking.generated.h"

/** 対象に動かされるノードが、割り当てた対象が破棄された後にどうするか。 */
UENUM(BlueprintType)
enum class EACFCameraTargetLostBehavior : uint8
{
	/** 最後に分かっている対象の Transform を使い続ける（カメラはそこに落ち着き、飛ばない）。 */
	HoldLastKnown,
	/** 姿勢に影響しなくなる。前のノード・UE のカメラの値がそのまま出る（飛ぶことがある）。 */
	PassThrough,
};

/** 対象からの相対的なオフセットを表す空間。 */
UENUM(BlueprintType)
enum class EACFCameraOffsetSpace : uint8
{
	/** オフセットをワールドの軸で足す（対象の回転は無視する）。 */
	World,
	/** オフセットを対象の回転で回す（例: 「キャラクターの後ろ上」）。 */
	TargetLocal,
};

/** 軸ごとの位置の Damping を掛ける軸。X = 前、Y = 右、Z = その空間の上。 */
UENUM(BlueprintType)
enum class EACFCameraDampingSpace : uint8
{
	World,
	/** 対象の回転（例: キャラクターには、前より横の Damping を小さくする）。 */
	TargetLocal,
	/** カメラの Yaw（前 = カメラの視線を地面に投影した方向）。 */
	CameraYaw,
};

/** 軸ごとの位置の Damping（時定数の秒数。0 = その軸は固い）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraPositionDamping
{
	GENERATED_BODY()

	/** 各軸の追従の時定数（秒）です。0 は即時追従し、大きいほどゆっくり追従します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damping", meta = (ClampMin = "0.0", UIMax = "2.0"))
	FVector Time = FVector::ZeroVector;

	/** XYZ の追従をどの座標軸で計算するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damping")
	EACFCameraDampingSpace Space = EACFCameraDampingSpace::World;

	bool IsRigid() const { return Time.GetMax() <= UE_KINDA_SMALL_NUMBER; }
	static FACFCameraPositionDamping Uniform(float Seconds, EACFCameraDampingSpace InSpace = EACFCameraDampingSpace::World)
	{
		FACFCameraPositionDamping D;
		D.Time = FVector(Seconds);
		D.Space = InSpace;
		return D;
	}
};

/** 対象の向かう先を予測し、カメラが先回りできるようにする。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraLookaheadSettings
{
	GENERATED_BODY()

	/** 各軸の追従の時定数（秒）です。0 は即時追従し、大きいほどゆっくり追従します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lookahead", meta = (ClampMin = "0.0", UIMax = "1.0", Units = s))
	float Time = 0.f;

	/** 測った速度をなめらかにする時定数（大きいほど落ち着き、反応が遅い）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lookahead", meta = (ClampMin = "0.0", UIMax = "1.0", Units = s))
	float Smoothing = 0.25f;

	/**
	 * 対象が予測と逆の方向へ動いている間（急な曲がり、反転）の、なめらかにする時定数の倍率。小さいほど古い予測を早く捨て、
	 * カメラが古い方向へ先に走り続けないようにする。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lookahead", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float DirectionChangeSmoothingScale = 0.5f;

	/** 予測したオフセットの上限（0 = 制限なし）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lookahead", meta = (ClampMin = "0.0", Units = cm))
	float MaxDistance = 300.f;

	/** 縦の動きを無視する（ジャンプでカメラが先へ揺れないように）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lookahead")
	bool bIgnoreVertical = true;
};

/** ノードが時間とともに対象をどう扱うか: 失ったとき、テレポート、予測。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTargetMotionSettings
{
	GENERATED_BODY()

	/** 追従・注視する対象を取得できなくなったときの処理です。Hold Last Known は最後の位置を使用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	EACFCameraTargetLostBehavior LostBehavior = EACFCameraTargetLostBehavior::HoldLastKnown;

	/**
	 * 2回の評価の間にこれより大きく飛んだら、テレポートとして扱う: Damping と先読みの履歴を捨て、カメラがレベルを飛んでいかずに
	 * カットするようにする（0 = しない）。分かっているテレポートには UACFCameraSubsystem::NotifyTeleport を呼ぶ。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target", meta = (ClampMin = "0.0", Units = cm))
	float TeleportDistance = 1000.f;

	/** 対象の移動から将来の位置を予測し、カメラの追従・注視を先回りさせる設定です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	FACFCameraLookaheadSettings Lookahead;
};

/** 1回の評価で対象を追跡した結果。 */
struct FACFCameraTrackedTarget
{
	/** 対象の Transform。 */
	FTransform Transform = FTransform::Identity;
	/** 対象の実際の位置。 */
	FVector Location = FVector::ZeroVector;
	/** 位置 + 先読み（先読みがオフなら Location と同じ）。構図はこれを使う。 */
	FVector Predicted = FVector::ZeroVector;
	/** この評価でテレポートを見つけたか。 */
	bool bTeleported = false;
	/** 対象の Actor（この評価の間だけ有効）。 */
	const AActor* Actor = nullptr;
};

/**
 * 対象に動かされるノード（Follow、LookAt、Orbital Follow、Composer）が共有する、要求ごとの実行時の状態。
 * ノードごと・要求ごとに1つ。共有のノード自身には保存しない。
 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTargetTrackingState
{
	GENERATED_BODY()

	/** 最後に分かっている対象の Transform。 */
	FTransform LastKnownTargetTransform = FTransform::Identity;
	/** LastKnownTargetTransform があるか。 */
	bool bHasLastKnownTarget = false;
	/** 最後に追跡した対象（変わったら Damping をリセットする）。寿命は延ばさない。 */
	TWeakObjectPtr<const UObject> LastTargetObject;

	// Damping
	/** Damping 後の点（ワールド座標）。 */
	FVector DampedPoint = FVector::ZeroVector;
	/** 前回の目標の点（ワールド座標）。 */
	FVector PreviousGoal = FVector::ZeroVector;
	/** Damping の状態が初期化済みか。 */
	bool bDampingInitialized = false;

	// 先読み・テレポートの検出
	/** 前回の対象の位置（ワールド座標）。 */
	FVector PreviousTargetLocation = FVector::ZeroVector;
	/** なめらかにした対象の速度（cm/s）。 */
	FVector SmoothedVelocity = FVector::ZeroVector;
	/** 動きの状態が初期化済みか。 */
	bool bMotionInitialized = false;

	/** 次の更新で一気に合わせる（有効化、対象の切り替え、テレポート）。 */
	void ResetInterpolation()
	{
		bDampingInitialized = false;
		bMotionInitialized = false;
		SmoothedVelocity = FVector::ZeroVector;
	}

	/**
	 * 失ったとき・テレポート・先読みを適用して Target を解決する。ノードが姿勢に触れるべきでないときは false を返す
	 * （対象が割り当てられていない、または PassThrough で失った・一度も生きているのを見ていない）。
	 */
	bool Track(const FACFCameraTarget& Target, const FACFCameraTargetMotionSettings& Settings, float DeltaTime, FACFCameraTrackedTarget& Out);

	/**
	 * 1つの対象ではない計算した点（例: 対象グループの中心）に、同じ動きの扱い（先読み、任意のテレポートの検出）を掛ける。bValid が
	 * false なら最後に分かっている点を保つ（無ければ false）。グループの中心はメンバーの追加・削除で飛ぶので、呼び出し元はふつう
	 * bDetectTeleport = false を渡す。
	 */
	bool TrackPoint(bool bValid, const FTransform& Transform, const FACFCameraTargetMotionSettings& Settings, float DeltaTime, bool bDetectTeleport, FACFCameraTrackedTarget& Out);

	/** Goal へ一様に Damping する。DeltaTime <= 0 では状態を変えない。 */
	FVector UpdateDamped(const FVector& Goal, float DampingTime, float DeltaTime);

	/** Frame の軸ごとに Damping する。DeltaTime <= 0 では状態を変えない。 */
	FVector UpdateDamped(const FVector& Goal, const FVector& AxisTimes, const FQuat& Frame, float DeltaTime);

	/** Damping.Space に対する Damping の座標系を求める。 */
	static FQuat DampingFrame(const FACFCameraPositionDamping& Damping, const FQuat& TargetRotation, const FRotator& CameraRotation);

private:
	void UpdateMotion(const FACFCameraTargetMotionSettings& Settings, float DeltaTime, bool bDetectTeleport, FACFCameraTrackedTarget& Out);
	bool ResolveTarget(const FACFCameraTarget& Target, EACFCameraTargetLostBehavior LostBehavior, FTransform& OutTransform, const UObject*& OutObject);
};

namespace ACFCameraMath
{
	/**
	 * 前回と今回の標本の間で直線的に動くと仮定した目標への、一次遅れ（時定数 DampingTime 秒）。区分的に直線的な目標の動きに対する
	 * dx/dt = (goal(t) - x) / DampingTime の厳密解なので、結果はフレームレートに依存せず（一定速度の対象は常に Velocity * DampingTime
	 * だけ遅れる）、DeltaTime が急に大きくなっても安定する。
	 */
	ACTIONCAMERAFRAMEWORK_API FVector DampTowardsMovingGoal(const FVector& Current, const FVector& PreviousGoal, const FVector& Goal, float DampingTime, float DeltaTime);

	/** 同じ考え方の、1軸版。 */
	ACTIONCAMERAFRAMEWORK_API double DampTowardsMovingGoal1D(double Current, double PreviousGoal, double Goal, float DampingTime, float DeltaTime);

	/** 固定した目標への指数的な接近: 1 - exp(-dt/T)（T <= 0 なら 1、dt <= 0 なら 0）。 */
	ACTIONCAMERAFRAMEWORK_API float ExpAlpha(float DampingTime, float DeltaTime);
}
