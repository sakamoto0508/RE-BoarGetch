#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraNode_OrbitalFollow.generated.h"

/** Orbital Follow ノードが Yaw / Pitch をどこから取るか。 */
UENUM(BlueprintType)
enum class EACFCameraOrbitInputSource : uint8
{
	/** ACF 自身のカメラの入力（UACFCameraSubsystem::AddCameraInput / SetCameraInputRate）。Engine の入力に依存しない。 */
	CameraInput,
	/** PlayerController の Control Rotation（bUsePawnControlRotation の SpringArm と同じ動き）。 */
	ControlRotation,
	/** 入力なし: 軌道は最初の回転のまま（Recenter・対象の Yaw への追従は足される）。 */
	None,
};

/** カメラが有効になったときの、軌道の最初の回転。 */
UENUM(BlueprintType)
enum class EACFCameraOrbitInitialRotation : uint8
{
	/** 追従の対象の後ろ: 対象の Yaw + InitialYaw、InitialPitch。 */
	BehindTarget,
	/** PlayerController の Control Rotation。 */
	ControlRotation,
	/** 画面に出ていたカメラから続ける（有効になったときに回転が目に見えて飛ばない）。 */
	UpstreamCamera,
	/** ワールドの Yaw が InitialYaw、Pitch が InitialPitch。 */
	Fixed,
};

/** Orbital Follow ノードの、要求ごとの実行時の状態。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraOrbitState
{
	GENERATED_BODY()

	/** 追従の対象の追跡の状態（Damping・先読み）。 */
	FACFCameraTargetTrackingState Tracking;

	/** 目標の軌道の Yaw（degree）。bFollowTargetYaw のときは対象の向きからの相対値。 */
	float GoalYaw = 0.f;
	/** 目標の軌道の Pitch（degree）。 */
	float GoalPitch = 0.f;
	/** 実際に使う、Damping 後の絶対的な軌道の Yaw（degree）。 */
	float Yaw = 0.f;
	/** 実際に使う、Damping 後の絶対的な軌道の Pitch（degree）。 */
	float Pitch = 0.f;
	/** 前回の評価での対象の Yaw（degree）。 */
	float LastTargetYaw = 0.f;
	/** 最後のカメラの入力からの秒数（Recenter の待ちに使う）。 */
	float TimeSinceInput = 0.f;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
	/** 次の評価で、Damping 後の角度を一気に目標に合わせるか（有効化、テレポート）。 */
	bool bSnapRotation = true;

	/** 予約された SetOrbitRotation の要求があるか（対象の Yaw が分かる次の評価で適用する）。 */
	bool bHasPendingRotation = false;
	/** 予約された回転を、Damping なしで一気に適用するか。 */
	bool bPendingInstant = false;
	/** 予約された回転（ワールド）。 */
	FRotator PendingRotation = FRotator::ZeroRotator;

	// --- 移動の補助（Enable Movement Assistance のときだけ使う） ------------------------------
	/** 止めるもの（入力、明示的な回転、抑制、視点が表示されていない、画面を握っていない、有効化）が無い秒数。 */
	float AssistIdleTime = 0.f;
	/** 対象が移動し続けている秒数（下の速さのヒステリシスによる）。AssistIdleTime と同時に進む。 */
	float MovementTime = 0.f;
	/** 速さのヒステリシス: Start Speed Threshold から、速さが Stop Speed Threshold より下がるまで true。 */
	bool bMoving = false;
	/** 最後の評価の水平の速さ（cm/s。追跡している対象のなめらかにした速度から）。 */
	float MovementSpeed = 0.f;
	/** 移動の向きがあるか。 */
	bool bHasHeading = false;
	/** 移動の向きの Yaw（degree）。 */
	float HeadingYaw = 0.f;
	/** 補助の状態。 */
	EACFCameraAssistanceState AssistanceState = EACFCameraAssistanceState::Disabled;
	/** 補助が回さない理由。 */
	EACFCameraAssistanceReason AssistanceReason = EACFCameraAssistanceReason::NotEnabled;
	/**
	 * 手動の入力の強さ。ためたマウスの回転量（degree。InputActivityWindow で減衰する）。入力は移動ではないので、ResetAssistance は
	 * これを保つ（プレイヤーが回している最中のテレポートも、やはり手動の入力）。
	 */
	float InputActivityAccum = 0.f;
	/** 最後の入力の強さ（degree/s。スティックの速さと、ためたマウスの量 / 窓の大きいほう）。 */
	float InputActivity = 0.f;

	/** 移動の履歴を忘れ、待ちをやり直す（有効化、テレポート、補間のリセット）。 */
	void ResetAssistance()
	{
		AssistIdleTime = 0.f;
		MovementTime = 0.f;
		bMoving = false;
		MovementSpeed = 0.f;
		bHasHeading = false;
	}
};

/**
 * Body（+ 回転）: 追従の対象の周りを回る三人称・フリールックの軌道。
 *
 *   pivot  = target + PivotOffset                 （軸ごとに Damping し、先読みを掛ける）
 *   camera = pivot - Rotation.Vector() * Distance + Rotation.RotateVector(ShoulderOffset)
 *
 * USpringArmComponent と同じ形（TargetOffset = World 空間の PivotOffset、TargetArmLength = Distance、SocketOffset = ShoulderOffset）。
 * Spring Arm の確認にあたるものは Collision ノードを使う。リングを有効にすると、距離が Pitch によって変わる
 * （Cinemachine の FreeLook の上・中・下の Rig）。
 */
UCLASS(meta = (DisplayName = "Orbital Follow"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_OrbitalFollow : public UACFCameraNode
{
	GENERATED_BODY()

public:
	// --- Pivot ---------------------------------------------------------------------------------
	/** 追従対象から公転中心までのオフセット（cm）です。Zを上げると公転の中心が高くなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot")
	FVector PivotOffset = FVector(0.f, 0.f, 60.f);

	/** Pivot Offset の基準です。World はワールド軸、Target Local は対象の向きに合わせた軸です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot")
	EACFCameraOffsetSpace PivotOffsetSpace = EACFCameraOffsetSpace::World;

	/** 軸ごとのピボットの Damping（CameraYaw の空間: X = 視線の方向、Y = 横、Z = 縦）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot")
	FACFCameraPositionDamping PivotDamping = FACFCameraPositionDamping::Uniform(0.f, EACFCameraDampingSpace::CameraYaw);

	/** 追従対象を見失ったときの処理、テレポートの判定、進行方向の先読みを設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot")
	FACFCameraTargetMotionSettings TargetMotion;

	// --- Orbit ---------------------------------------------------------------------------------
	/** 公転中心からカメラまでの基準距離（cm）です。大きくすると引きの画になります。Rings 使用時は Pitch 0° の距離です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.0", Units = cm))
	float Distance = 400.f;

	/** 公転するカメラの軸に沿った追加オフセット（cm）です。X は前後、Y は肩越しの左右、Z は上下です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	FVector ShoulderOffset = FVector::ZeroVector;

	/** 見下ろし側の Pitch 上限（度）です。小さい値ほど上から見下ろせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = deg))
	float PitchMin = -70.f;

	/** 見上げ側の Pitch 上限（度）です。大きい値ほど下から見上げられます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = deg))
	float PitchMax = 60.f;

	/** フリールックのリング: Distance は Pitch 0、TopDistance は PitchMin、BottomDistance は PitchMax で使う。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (InlineEditConditionToggle))
	bool bUseRings = false;

	/** Rings 使用時の見下ろし端（Pitch Min）での距離（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (EditCondition = "bUseRings", ClampMin = "0.0", Units = cm))
	float TopDistance = 500.f;

	/** Rings 使用時の見上げ端（Pitch Max）での距離（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (EditCondition = "bUseRings", ClampMin = "0.0", Units = cm))
	float BottomDistance = 250.f;

	/** true なら軌道の Yaw は対象の向きからの相対値: Actor の向きを変えるとカメラも回る。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	bool bFollowTargetYaw = false;

	/** 軌道の回転をカメラに書くか（Aim のノードが回転を全て持つときはオフにする）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	bool bControlRotation = true;

	/** 回転の Damping の時定数（X = Yaw、Y = Pitch）。全ての回転の変化に掛かる。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.0", UIMax = "1.0"))
	FVector2D RotationDamping = FVector2D::ZeroVector;

	// --- Input ---------------------------------------------------------------------------------
	/** 公転角の入力元です。Camera Input はACF入力、Control Rotation はプレイヤーコントローラーの回転、None は手動入力なしです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	EACFCameraOrbitInputSource InputSource = EACFCameraOrbitInputSource::CameraInput;

	/** 入力の単位あたりの角度（degree。X = Yaw、Y = Pitch）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (EditCondition = "InputSource == EACFCameraOrbitInputSource::CameraInput"))
	FVector2D Sensitivity = FVector2D(1.f, 1.f);

	/** Camera Input を使用するとき、左右の入力方向を反転します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (EditCondition = "InputSource == EACFCameraOrbitInputSource::CameraInput"))
	bool bInvertYaw = false;

	/** 反転していなければ、正の入力でカメラが上を向く。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (EditCondition = "InputSource == EACFCameraOrbitInputSource::CameraInput"))
	bool bInvertPitch = false;

	/**
	 * Set Camera Input Rate（スティック）の1秒あたりの入力で、カメラを実時間で回す。スローモーション（Set Global Time Dilation）でも
	 * プレイヤーのカメラ操作が遅くならない。オフならゲーム時間（他の全てのカメラの動きと同じく、スローモーションではゆっくり回る）。
	 * Add Camera Input の差分（マウス）は移動量なので、時間で拡大縮小しない。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (EditCondition = "InputSource == EACFCameraOrbitInputSource::CameraInput"))
	bool bInputRateIgnoresTimeDilation = false;

	// --- 最初の回転・入力の無いとき ------------------------------------------------------------------------
	/** 有効化時のカメラ角を、対象の背後、コントローラー、直前のカメラ、固定角のどれから決めるかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Initial")
	EACFCameraOrbitInitialRotation InitialRotation = EACFCameraOrbitInitialRotation::BehindTarget;

	/** Fixed ではワールドの水平角、Behind Target では対象の向きからの水平オフセット（度）です。正面へ戻るときのオフセットにも使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Initial", meta = (Units = deg))
	float InitialYaw = 0.f;

	/** Fixed または Behind Target で使う初期の上下角（度）です。負の値で見下ろします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Initial", meta = (Units = deg))
	float InitialPitch = -15.f;

	/** RecenterDelay 秒入力が無いと、対象の後ろ（Yaw + InitialYaw）へゆっくり戻る。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle")
	bool bRecenterWhenIdle = false;

	/** Recenter を始めるまでの、入力の無い秒数。Movement Assistance があるときは、止めるものが何も無い秒数（README のカメラ補助の章）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (EditCondition = "bRecenterWhenIdle || bEnableMovementAssistance", ClampMin = "0.0", Units = s))
	float RecenterDelay = 2.f;

	/** Recenter の動きの時定数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (EditCondition = "bRecenterWhenIdle || bEnableMovementAssistance", ClampMin = "0.01", Units = s))
	float RecenterTime = 0.5f;

	/** 自動復帰時に左右角に加え、上下角も Initial Pitch へ戻します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (EditCondition = "bRecenterWhenIdle || bEnableMovementAssistance"))
	bool bRecenterPitch = true;

	// --- 移動の補助（README のカメラ補助の章） ---------------------------------------------------------------
	/**
	 * 追従の対象が移動している間だけ、Recenter Heading の方へ、最大 Max Assistance Yaw Speed で、ACF が画面に出ているときの画面を
	 * 握っている要求だけを Recenter する。手動の入力ですぐに止まる。Recenter When Idle があってもなくても動く（補助がオンなら、
	 * 立ち止まっていても Recenter しない）。オフなら従来の Recenter のまま。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance")
	bool bEnableMovementAssistance = false;

	/** Recenter がどちらへ向けるか。Movement Direction には Enable Movement Assistance が必要（無ければ Target Facing）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bRecenterWhenIdle || bEnableMovementAssistance"))
	EACFCameraRecenterHeading RecenterHeading = EACFCameraRecenterHeading::TargetFacing;

	/** 対象が移動しているとみなす水平の速さ（ワールドの上方向に垂直な成分）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.0", Units = CentimetersPerSecond))
	float StartSpeedThreshold = 150.f;

	/** 移動し始めた後、この速さより下になると移動していないとみなす（ヒステリシス: 最大で Start Speed Threshold）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.0", Units = CentimetersPerSecond))
	float StopSpeedThreshold = 75.f;

	/** 補助が始まる前に、対象がこの時間移動し続けていなければならない（Recenter Delay と同時に数える）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.0", Units = s))
	float RequiredMovementDuration = 0.3f;

	/**
	 * 移動の向きが真後ろからこの角度の中でカメラの方を向いている間は補助しない（カメラに向かって走っても 180 度回さない）。
	 * 45 = カメラの方向から 135 度より離れた向きは無視する。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.0", ClampMax = "180.0", Units = deg))
	float BackwardExclusionAngle = 45.f;

	/** カメラは、Yaw の差のうちこの角度を超えた分だけ回す（小さな差でじわじわ動かない）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.0", ClampMax = "180.0", Units = deg))
	float AngularDeadZone = 5.f;

	/** 補助が1秒に足す Yaw の上限（Rotation Damping の前。Damping はさらに遅くするだけ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance", ClampMin = "0.01", Units = DegreesPerSecond))
	float MaxAssistanceYawSpeed = 90.f;

	/**
	 * この回転の速さ（Sensitivity を掛けた後の degree/s）から、カメラの入力を手動の入力とみなす（補助を止め、その待ちをやり直す）。
	 * それより小さい入力（スティックのドリフト、マウスの揺れ）もカメラは回すが、補助は止めない。両方のデバイスで同じ単位: スティックは
	 * 速さをそのまま比べ、マウスの差分は短い窓（0.1 秒）で比べるので、1回の揺れの重みはどのフレームレートでも同じ。0 = どんな入力でも。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle|Movement Assistance", meta = (EditCondition = "bEnableMovementAssistance && InputSource == EACFCameraOrbitInputSource::CameraInput", ClampMin = "0.0", Units = DegreesPerSecond))
	float InputActivityThreshold = 5.f;

	/** マウス（Add Camera Input）の入力の強さを計る窓（秒）。 */
	static constexpr float InputActivityWindow = 0.1f;

	/** 指定した絶対的な Pitch での距離（リング、または一定）。 */
	float GetDistanceForPitch(float Pitch) const;

	/** 次の評価のための新しい軌道の回転（絶対値、ワールド空間）を要求する。 */
	void SetOrbitRotation(FInstancedStruct* RuntimeState, const FRotator& Rotation, bool bInstant) const;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraOrbitState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override;
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;

private:
	/**
	 * Movement Assistance つきの Recenter（DeltaTime > 0 の評価1回分）。補助が無いときと同じ Recenter の1歩（Recenter Time で
	 * ホームの Yaw へ指数的に近づく）で、補助は、いつ動くか・向き・Dead Zone・Yaw の速さの上限を決める。
	 */
	void UpdateMovementAssistance(const FACFCameraNodeContext& Context, FACFCameraOrbitState& State, float TargetYaw, bool bManualInput, bool bExplicitRotation) const;

	/** この評価のカメラの入力を計る（DeltaTime > 0）。補助にとって手動の入力なら true。 */
	bool UpdateInputActivity(const FACFCameraNodeContext& Context, FACFCameraOrbitState& State, bool bAnyInput) const;
};
