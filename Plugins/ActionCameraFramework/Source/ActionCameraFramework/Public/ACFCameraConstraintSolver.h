#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"
#include "Nodes/ACFCameraTargetGroup.h"
#include "UObject/ObjectKey.h"
#include "ACFCameraConstraintSolver.generated.h"

/**
 * Deoccluder: ピボットの周りでカメラを動かし、プレイヤーと重要な対象を見えるように保つ。
 * Collision ノードの Constraint Solver の一部（FACFCameraConstraintSolver を参照）。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraDeoccluderSettings
{
	GENERATED_BODY()

	/** オンにすると、障害物で隠れた対象が見えるカメラ位置を探します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder")
	bool bEnabled = false;

	/**
	 * 確かめる被写体: カメラの Group Framing の被写体（プレイヤーが先、次に重みの順）。無ければ、これがオンのときは
	 * プレイヤーのピボットと Look At の対象（Lock-On の点）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled"))
	bool bCheckLookAtTarget = true;

	/** 評価あたりの見通しの確認の数の上限（プレイヤーを含む）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "1", ClampMax = "8"))
	int32 MaxCheckedSubjects = 3;

	/** 見通しの確認の球のトレースの半径（0 = ライントレース）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = cm))
	float TraceRadius = 6.f;

	/** カメラが反応するまでに、被写体が隠れ続けていなければならない時間（通り過ぎる柱は無視する）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float OccludedDelay = 0.25f;

	/** 補正を戻すまでに、元の位置が見通せ続けていなければならない時間。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float ClearDelay = 0.5f;

	/** 補正の上限: ピボットの周りの軌道の Yaw・上向きの Pitch と、カメラを引き寄せる量（アームに対する割合）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "120.0", Units = deg))
	float MaxYawOffset = 50.f;

	/** 遮蔽物を避けるために上方向へ回り込む最大角度（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "60.0", Units = deg))
	float MaxPitchOffset = 25.f;

	/** 遮蔽物の手前までカメラを寄せられる、元の距離に対する割合です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "0.95"))
	float MaxPullIn = 0.6f;

	/** 時定数: 補正へ動く・補正を戻す。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float CorrectionDampingTime = 0.3f;

	/** 遮蔽物が解消したあと、元の構図へ戻るときの時定数（秒）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float ReturnDampingTime = 0.7f;

	/** 解決できない間、新しい探索はこれより頻繁には行わない（トレースの数を抑える）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deoccluder", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float RetryInterval = 0.3f;
};

/**
 * 構図の回復: Collision がカメラを縮めた後、Group Framing の被写体が画面に残るよう（上限の中で）FOV を広げ、最後の手段として
 * プレイヤーを画面に残すために少し回す。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraFramingRecoverySettings
{
	GENERATED_BODY()

	/** オンにすると、壁判定でカメラが寄ったあとに画角を広げて構図を補います。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery")
	bool bEnabled = false;

	/** 回復での FOV の絶対的な上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled", ClampMin = "5.0", ClampMax = "170.0", Units = deg))
	float MaxFieldOfView = 100.f;

	/** 回復が入ってくる FOV に足すのは、最大でこの値まで。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "90.0", Units = deg))
	float MaxFieldOfViewIncrease = 25.f;

	/** FOV の上限でもプレイヤーが画面から出るなら、プレイヤーの方へ回す（最大 MaxPlayerRotation）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled"))
	bool bKeepPlayerOnScreen = true;

	/** 画面外に出たプレイヤーを収めるためにカメラを回せる最大角度（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "60.0", Units = deg))
	float MaxPlayerRotation = 20.f;

	/** 画角を広げるときの時定数（秒）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float WidenDampingTime = 0.1f;

	/** 画角を元へ狭めるときの時定数（秒）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Framing Recovery", meta = (EditCondition = "bEnabled", ClampMin = "0.0", Units = s))
	float NarrowDampingTime = 0.6f;
};

/** Deoccluder の、要求ごとの実行時の状態（大きさは固定: フレームごとに確保しない）。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraDeoccluderState
{
	/** 確かめる被写体の最大数。 */
	static constexpr int32 MaxSubjects = 8;

	/** 被写体1つの見え方の状態。 */
	struct FSubjectVisibility
	{
		/**
		 * 被写体の識別情報。参照外しはしない: 被写体が持っていれば（FACFCameraFramingSubject::SetActor）、Actor のオブジェクトキー
		 * （インデックス + シリアル番号）。生のアドレスと違い、破棄された Actor のアドレスに作られた新しい Actor は別のキーになるので、
		 * 遮られの状態を引き継がない。キーが無ければ、Actor のアドレスを中身を見ない識別情報として使い、Actor が無ければ枠の位置を使う。
		 */
		FObjectKey Object;
		/** キーが無いときに識別に使う Actor のアドレス（参照外しはしない）。 */
		const void* Address = nullptr;
		/** Actor も無いときに識別に使う枠の位置。 */
		int32 Slot = INDEX_NONE;
		/** 被写体が隠れ続けている秒数。 */
		float BlockedTime = 0.f;
		/** 隠れていると確かめたか。 */
		bool bOccluded = false;

		bool SameSubject(const FSubjectVisibility& Other) const { return Object == Other.Object && Address == Other.Address && Slot == Other.Slot; }
	};
	/** 被写体ごとの見え方の状態。 */
	FSubjectVisibility Subjects[MaxSubjects];
	/** 記録している被写体の数。 */
	int32 NumSubjects = 0;

	/** 今の（Damping 後の）補正: ピボットの周りの軌道の Yaw / Pitch（degree）、引き寄せる割合。 */
	FVector Current = FVector::ZeroVector;
	/** 目標の補正（Current と同じ成分）。 */
	FVector Goal = FVector::ZeroVector;
	/** 元の位置が見通せ続けている秒数。 */
	float BaseClearTime = 0.f;
	/** 最後の探索からの秒数。 */
	float TimeSinceSearch = 1000.f;
	/** 見せられなかった被写体の数。 */
	int32 Unresolved = 0;
	/** プレイヤーを見せられなかったか。 */
	bool bPlayerUnresolved = false;

	void Reset() { *this = FACFCameraDeoccluderState(); }
};

/** 構図の回復の、要求ごとの実行時の状態。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraFramingRecoveryState
{
	/** 回復で足している FOV（degree）。 */
	float FovDelta = 0.f;
	/** 回復で足している回転（X = Yaw、Y = Pitch。degree）。 */
	FVector2D Rotation = FVector2D::ZeroVector;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;

	void Reset() { *this = FACFCameraFramingRecoveryState(); }
};

/** この評価で Solver がしたこと（デバッグ、テスト、FACFCameraEvaluationResult）。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSolverReport
{
	/** 出したトレースの数。 */
	int32 NumTraces = 0;
	/** 確かめた被写体の数。 */
	int32 NumCheckedSubjects = 0;
	/** 隠れていると確かめたが、補正で見せられなかった被写体の数。 */
	int32 NumOccluded = 0;
	/** プレイヤーが隠れていたか。 */
	bool bPlayerOccluded = false;
	/** 補正の候補を探したか。 */
	bool bSearched = false;
	/** 構図に許されるより大きな FOV が必要だったか（敵が一部画面から出ることがある）。 */
	bool bFramingLimited = false;
	/** プレイヤーを画面に残すために回転を補正したか。 */
	bool bPlayerRotationCorrected = false;
	/** 適用した補正（軌道の Yaw / Pitch、引き寄せる割合）。 */
	FVector Correction = FVector::ZeroVector;
	/** 回復で足した FOV（degree）。 */
	float FovRecovery = 0.f;

#if !UE_BUILD_SHIPPING
	/** 記録するデバッグの線の最大数。 */
	static constexpr int32 MaxDebugLines = 8;
	/** 記録したデバッグの線の数。 */
	int32 NumDebugLines = 0;
	/** デバッグの線の始点。 */
	FVector DebugFrom[MaxDebugLines];
	/** デバッグの線の終点。 */
	FVector DebugTo[MaxDebugLines];
	/** デバッグの線が遮られていたか。 */
	bool DebugBlocked[MaxDebugLines] = {};
#endif
};

/**
 * Solver が使う World への問い合わせ。World なしでテストできるよう、外から渡す。
 *  Collide(Pivot, Desired)  -> Collision の Sweep 後のカメラの位置（すぐに、Damping なし）
 *  IsBlocked(From, Subject) -> カメラから被写体への見通しが遮られていれば true
 */
struct FACFCameraSolverQueries
{
	TFunctionRef<FVector(const FVector& Pivot, const FVector& Desired)> Collide;
	TFunctionRef<bool(const FVector& From, const FACFCameraFramingSubject& Subject)> IsBlocked;
};

/**
 * カメラの Constraint Solver。PostBlend の段で、ブレンド後の最終の姿勢に対して Collision ノードが動かす:
 *
 *   1. Deocclude   （優先度 2 / 3: プレイヤー、次に重要な対象を見えるようにする）  -> 望む位置
 *   2. Collide     （優先度 1: カメラはジオメトリに入らない。常にこれが勝つ）       -> Collision ノード
 *   3. Recover     （優先度 3 / 4: 上限の中で FOV を広げ、次にプレイヤーのための最小限の回転）
 *
 * 候補はカメラを動かす量の順に並べ（優先度 5）、探索の量には上限がある（候補は最大およそ 10、遮られていると確かめたときだけ、
 * 解決できない間は頻度を抑える）。解けない場合: プレイヤーは、遮るものの手前へカメラを引き寄せる（最大 MaxPullIn）。見せられない
 * 対象は隠れたままで、報告され（NumOccluded）、カメラは毎フレーム探索はしない。FOV は回復の上限を超えない。それを超えると対象が
 * 画面から出ることがある。
 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraConstraintSolver
{
	/** Pivot の周りのカメラの固い軌道: Correction = (Yaw degree、上向きの Pitch degree、引き寄せる割合)。 */
	static FACFCameraPose ApplyOrbitCorrection(const FACFCameraPose& Pose, const FVector& Pivot, const FVector& Correction);

	static void Deocclude(const FACFCameraDeoccluderSettings& Settings, const FVector& Pivot, const FACFCameraFramingSubjects& Subjects,
		float DeltaTime, FACFCameraDeoccluderState& State, const FACFCameraSolverQueries& Queries, FACFCameraPose& InOutPose, FACFCameraSolverReport& Report);

	static void RecoverFraming(const FACFCameraFramingRecoverySettings& Settings, const FACFCameraFramingSubjects& Subjects, const FVector2D& FramingSize,
		float AspectRatio, float DeltaTime, FACFCameraFramingRecoveryState& State, FACFCameraPose& InOutPose, FACFCameraSolverReport& Report,
		float HorizontalFovScale = 1.f);
};
