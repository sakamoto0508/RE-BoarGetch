#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "ACFCameraTypes.generated.h"

class AActor;
class APlayerController;
class UCurveFloat;
class USceneComponent;
class UWorld;

ACTIONCAMERAFRAMEWORK_API DECLARE_LOG_CATEGORY_EXTERN(LogActionCamera, Log, All);

/**
 * /ActionCameraFramework/Samples のサンプルを動かす ACF.Sample.* のコンソールコマンド（Core と Sequencer のモジュール。README のサンプルの章）。
 * Shipping には入らない。ACF_WITH_SAMPLE_COMMANDS=0 を定義すれば（例: ゲームの Target.cs の GlobalDefinitions）、他のビルドからも外せる。
 */
#ifndef ACF_WITH_SAMPLE_COMMANDS
#define ACF_WITH_SAMPLE_COMMANDS (!UE_BUILD_SHIPPING)
#endif

/**
 * ACF の Rig が作る最小限のカメラの姿勢。
 *
 * Director を通した毎フレームのコピーを軽く保つため、あえて FMinimalViewInfo（ポストプロセスの設定も持つ）より小さくしている。
 * ACF はレンズやポストプロセスの設定は動かさない。それらは PlayerCameraManager とカメラの Component に任せる
 * （レンズ・ポストプロセスへの対応は保留中。README のロードマップ）。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraPose
{
	GENERATED_BODY()

	/** カメラのワールドでの位置（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FVector Location = FVector::ZeroVector;

	/** カメラのワールドでの回転。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FRotator Rotation = FRotator::ZeroRotator;

	/** 水平の視野角（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (UIMin = "5.0", UIMax = "170", ClampMin = "0.001", ClampMax = "360.0", Units = deg))
	float FieldOfView = 90.f;

	/** A → B を補間する。回転はクォータニオンの Slerp を使い、ブレンドが最短の道を通るようにする。 */
	static FACFCameraPose Blend(const FACFCameraPose& A, const FACFCameraPose& B, float Alpha);
};

/** 2つのカメラの間のブレンドの形。 */
UENUM(BlueprintType)
enum class EACFCameraBlendCurve : uint8
{
	/** すぐに切り替える（Duration は無視する）。 */
	Cut,
	Linear,
	EaseIn,
	EaseOut,
	EaseInOut,
	/** CustomCurve（時間 0..1 → アルファ 0..1）を使う。Curve が設定されていなければ Linear になる。 */
	Custom,
};

/** ブレンドの間、出ていく側が何を見せるか。 */
UENUM(BlueprintType)
enum class EACFCameraBlendSource : uint8
{
	/** 出ていくカメラを評価し続ける（対象・Damping・状態は更新され続ける）。 */
	Live,
	/** 出ていくカメラを、ブレンドが始まったときの姿勢で止める。 */
	Snapshot,
};

/** ブレンドのしかた（形・時間・出ていく側の扱い）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraBlendSettings
{
	GENERATED_BODY()

	/** 切り替え中の補間方法です。Cut は即時切り替え、Ease In Out は開始と終了をゆるやかにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend")
	EACFCameraBlendCurve Curve = EACFCameraBlendCurve::EaseInOut;

	/** 切り替え元の扱いです。Live は切り替え元のカメラも更新し続けます。進行中のブレンドへ割り込む場合は、画面に出ている姿勢から開始します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend", meta = (EditCondition = "Curve != EACFCameraBlendCurve::Cut"))
	EACFCameraBlendSource Source = EACFCameraBlendSource::Live;

	/** 切り替えにかかる秒数です。長いほどゆっくり移行します。0 は即時切り替えです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend", meta = (ClampMin = "0.0", Units = s, EditCondition = "Curve != EACFCameraBlendCurve::Cut"))
	float Duration = 0.5f;

	/** EaseIn / EaseOut / EaseInOut の指数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend", meta = (ClampMin = "0.1", EditCondition = "Curve == EACFCameraBlendCurve::EaseIn || Curve == EACFCameraBlendCurve::EaseOut || Curve == EACFCameraBlendCurve::EaseInOut"))
	float Exponent = 2.f;

	/** Curve が Custom のときに使用します。横軸は正規化した経過時間、縦軸は新しいカメラへの補間割合です。両方とも0〜1です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend", meta = (EditCondition = "Curve == EACFCameraBlendCurve::Custom"))
	TObjectPtr<UCurveFloat> CustomCurve = nullptr;

	/** 有限でない時間（NaN / Inf）もカットとして扱う: そのようなブレンドは終わらないため。 */
	bool IsCut() const { return Curve == EACFCameraBlendCurve::Cut || !(Duration > 0.f) || !FMath::IsFinite(Duration); }

	/** 正規化した時間 [0,1] をブレンドのアルファ [0,1] に変換する。 */
	float EvaluateAlpha(float NormalizedTime) const;

	static FACFCameraBlendSettings MakeCut();
};

/**
 * カメラの要求1つを識別する、中身を見せない ID。RequestCamera が返し、要求した側が自分の要求だけを解放するのに使う。
 * ID はプロセスの寿命の間一意なので、古いハンドルで誰かの新しい要求を解放してしまうことはない。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraRequestHandle
{
	GENERATED_BODY()

	FACFCameraRequestHandle() = default;
	explicit FACFCameraRequestHandle(int32 InId) : Id(InId) {}

	bool IsValid() const { return Id != INDEX_NONE; }
	void Invalidate() { Id = INDEX_NONE; }
	int32 GetId() const { return Id; }

	bool operator==(const FACFCameraRequestHandle& Other) const { return Id == Other.Id; }
	bool operator!=(const FACFCameraRequestHandle& Other) const { return Id != Other.Id; }
	friend uint32 GetTypeHash(const FACFCameraRequestHandle& Handle) { return ::GetTypeHash(Handle.Id); }

	FString ToString() const { return IsValid() ? FString::Printf(TEXT("ACFRequest#%d"), Id) : TEXT("ACFRequest#None"); }

private:
	/** 要求の ID（INDEX_NONE なら無効）。 */
	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/**
 * 実行時のカメラの対象（追従・注視）。共有のプリセットはレベルの Actor を参照できないので、要求ごとに渡す。
 * 弱参照: 破棄された対象が Actor を生かし続けることも、クラッシュすることもない。対象を失ったときの動きはノードが決める
 * （EACFCameraTargetLostBehavior）。
 *
 * 解決の順序: Component（Socket は任意）、次に Actor（その Root Component の Socket）。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTarget
{
	GENERATED_BODY()

	/** 対象の Actor。寿命は延ばさない。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	TWeakObjectPtr<AActor> Actor;

	/** 任意。Actor より優先する（例: 特定の Mesh や、頭の Socket を持つもの）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	TWeakObjectPtr<USceneComponent> Component;

	/** Component（または Actor の Root Component）の任意の Socket・ボーン。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	FName SocketName;

	/** 対象が設定されたことがあれば true（その後破棄されていても）。 */
	bool IsSet() const { return !Actor.IsExplicitlyNull() || !Component.IsExplicitlyNull(); }

	/** 設定した Actor・Component が存在する間は true（Transform に関係なく）。「対象を失った」かの判断にはこれを使う。 */
	bool IsAlive() const { return Component.IsValid() || Actor.IsValid(); }

	/**
	 * 生きている対象のワールドの Transform。未設定・破棄済みなら false。Transform が有限でない、またはその回転を正規化できない
	 * フレームも false になる: そのときカメラは対象を解決できなかったものとして扱い（Hold Last Known は最後の有効な Transform を保つ）、
	 * Damping の状態に NaN を入れない。健全性の問題として報告する。どちらの場合も OutObject が対象を示す。
	 */
	bool Resolve(FTransform& OutTransform, const UObject*& OutObject) const;
};

/** カメラの対象グループの1人: 対象と、構図にとっての重要度。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTargetGroupMember
{
	GENERATED_BODY()

	/** メンバーの対象。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Group")
	FACFCameraTarget Target;

	/** 解決した対象からのワールド空間でのオフセット（例: 胸の高さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Group")
	FVector Offset = FVector::ZeroVector;

	/**
	 * 重要度。グループの中心をこのメンバーへ引き寄せ、どれだけ強く画面に残すべきかを（一番重いメンバーに対して）決める。
	 * 0 = 無視する（グループには残る。例: 後でフェードインさせる）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Group", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float Weight = 1.f;

	/** 構図の範囲の中に残さなければならない、メンバーの周りの球の半径（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Group", meta = (ClampMin = "0.0", Units = cm))
	float Radius = 60.f;

	/** どちらも同じ Actor・Component・Socket を指していれば true。 */
	bool RefersTo(const FACFCameraTarget& Other) const
	{
		return Target.Actor == Other.Actor && Target.Component == Other.Component && Target.SocketName == Other.SocketName;
	}
};

/**
 * まとめて構図に入れる複数の Actor・Component（パーティ、ボスと取り巻き、プレイヤーと Lock-On の対象）。
 * 要求のパラメータに入るので、要求ごと・ローカルプレイヤーごと。破棄されたメンバーは Director が自動で外す。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTargetGroup
{
	GENERATED_BODY()

	/** グループのメンバー。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Group")
	TArray<FACFCameraTargetGroupMember> Members;

	/** メンバーを追加する。同じ対象が既にいれば Weight / Radius / Offset を更新する。 */
	void AddOrUpdate(const FACFCameraTargetGroupMember& Member);

	/** Target を指すメンバーを外す。グループにいなければ false。 */
	bool Remove(const FACFCameraTarget& Target);

	/** 対象が破棄されたメンバーを外す。外した数を返す（メモリは確保しない）。 */
	int32 RemoveLostMembers();
};

/** 要求した側が渡す、要求ごとのパラメータ（共有のプリセットには保存しない）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraRequestParams
{
	GENERATED_BODY()

	/** 高いほうが勝つ。同じ優先度なら一番新しい要求が勝つ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	int32 Priority = 0;

	/**
	 * 任意の持ち主。設定すると、このオブジェクトが破棄・GC されたときに要求を自動で外す（Blend Out つき）。
	 * ハンドルで明示的に解放するだけの要求なら空のままにする。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	TWeakObjectPtr<UObject> Instigator;

	/** true なら、この要求では BlendIn がプリセットの DefaultBlendIn を上書きする。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request", meta = (InlineEditConditionToggle))
	bool bOverrideBlendIn = false;

	/** bOverrideBlendIn のときに使う Blend In。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request", meta = (EditCondition = "bOverrideBlendIn"))
	FACFCameraBlendSettings BlendIn;

	/** Follow ノードが使う。後で UACFCameraSubsystem::SetCameraTargets で変えられる。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	FACFCameraTarget FollowTarget;

	/** LookAt ノードが使う（FollowTarget とは別）。Lock-On ノードはこの対象をロックする。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	FACFCameraTarget LookAtTarget;

	/**
	 * true なら、LookAtTarget を設定した後でそれが破棄されたら、要求を自動で解放する（Blend Out つき）。Lock-On のカメラによくある使い方:
	 * 敵が倒れたらカメラが戻る。Instigator と違い、SetCameraTargets / SetCameraLockOnTarget に従う（対象を切り替えても安全）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	bool bReleaseWhenLookAtTargetLost = false;

	/** Collision ノードの Deoccluder を要求ごとに切り替える（Deoccluder があるかはプリセットが決める）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	bool bEnableDeoccluder = true;

	/** Group Framing がまとめて構図に入れ、Look At や Rotation Composer が向く対象（Target Source = Target Group のとき）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	FACFCameraTargetGroup TargetGroup;

	/**
	 * Collision ノードが無視する追加の Actor（追従・注視の対象の Actor は、ノードの設定に従って自動で無視する）。破棄された Actor は飛ばす。
	 * これは入力（Blueprint / C++）。ACF はこれらの Actor を持たない: Director は要求を受け取ると、これらを IgnoredActorRefs
	 * （弱参照）へ移し、強参照は残さない。そのため GC の設定に関係なく、この一覧が Actor やその World を生かし続けることはない
	 * （Blueprint は弱参照の配列に対応していないため、入力は強参照の配列になっている）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	TArray<TObjectPtr<AActor>> CollisionIgnoredActors;

	/** Director が持つ CollisionIgnoredActors の弱参照のコピー。MoveIgnoredActorsToWeak が埋める。Blueprint 用ではない。 */
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AActor>> IgnoredActorRefs;

	/** CollisionIgnoredActors を IgnoredActorRefs へ移す（パラメータを呼び出しより長く持つ側、つまり Director が呼ぶ）。 */
	void MoveIgnoredActorsToWeak()
	{
		for (const TObjectPtr<AActor>& Actor : CollisionIgnoredActors)
		{
			if (Actor)
			{
				IgnoredActorRefs.AddUnique(Actor.Get());
			}
		}
		CollisionIgnoredActors.Empty();
	}

	/** ログとデバッグの表示に出す名前。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Request")
	FName DebugName;
};

/** 戦闘中に Combat Camera ノードがカメラをどう変えるか（入ってくるカメラからの差分）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraCombatProfile
{
	GENERATED_BODY()

	/** Near / Far の値が使われる、プレイヤーと敵の距離（その間は線形）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0", Units = cm))
	float NearRange = 300.f;

	/** Far の値が使われる距離（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0", Units = cm))
	float FarRange = 1500.f;

	/** 敵が近いとき・遠いときのアームの長さ（ピボット → カメラの距離）の倍率。敵がいなければ Far。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float NearDistanceScale = 1.25f;

	/** 敵が遠いときのアームの長さの倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float FarDistanceScale = 1.05f;

	/** 視野角に足す角度（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "-60.0", ClampMax = "60.0", Units = deg))
	float FieldOfViewOffset = 5.f;

	/** カメラ空間で足す、肩越しのオフセット（Y = 右、Z = 上）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	FVector ShoulderOffset = FVector(0.f, 25.f, 10.f);
};

/**
 * ゲームが決めた戦闘の状況（ACF は戦闘を検出しない）。ローカルプレイヤーごとに UACFCameraSubsystem::SetCombatState で設定し、
 * そのプレイヤーのカメラの全ての Combat Camera ノードがそれに反応する。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraCombatState
{
	GENERATED_BODY()

	/** 戦闘中か。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	bool bInCombat = false;

	/** 0..1: 戦闘のプロファイルをどれだけ強く適用するか（例: 敵の数、危険度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Intensity = 1.f;

	/** 距離の規則に使う任意の敵。無ければ要求の Look At の対象、それも無ければ Target Group の一番近いメンバー。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	FACFCameraTarget FocusTarget;

	/** ノード自身のプロファイルの代わりに Profile を使う（ゲームプレイからの実行時の調整）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (InlineEditConditionToggle))
	bool bOverrideProfile = false;

	/** bOverrideProfile のときに使うプロファイル。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (EditCondition = "bOverrideProfile"))
	FACFCameraCombatProfile Profile;
};

/** Orbital Follow の Recenter が、カメラをどちらへ向けるか（README のカメラ補助の章）。 */
UENUM(BlueprintType)
enum class EACFCameraRecenterHeading : uint8
{
	/** 追従の対象の後ろ（その向き + Initial Yaw）。従来の Recenter で、既定。 */
	TargetFacing,
	/** 追従の対象の水平の移動方向（+ Initial Yaw）。Movement Assistance が必要。 */
	MovementDirection,
};

/** Orbital Follow の移動の補助の状態（Debugger・テスト用）。 */
UENUM(BlueprintType)
enum class EACFCameraAssistanceState : uint8
{
	/** オフ、またはこの設定では動けない（理由を参照）。 */
	Disabled,
	/** 許されているが、開始の条件（待ち時間、速さ、時間、方向）をまだ満たしていない。 */
	Waiting,
	/** カメラを回している（または向きに合わせて保っている）。 */
	Assisting,
	/** より優先するものに止められている: 明示的な回転、手動の入力、Suppress Camera Assistance、視点が表示されていない、別の要求が画面を握っている。 */
	Suppressed,
};

/** このフレームに移動の補助がカメラを回さない理由（回しているときは None）。 */
UENUM(BlueprintType)
enum class EACFCameraAssistanceReason : uint8
{
	None,
	/** Enable Movement Assistance がオフ。 */
	NotEnabled,
	/** Input Source = Control Rotation: 回転は PlayerController が持つ（ACF は書かない）。 */
	ControlRotationInput,
	/** Heading が Movement Direction で Follow Target Yaw がある: Follow Target Yaw が優先する。 */
	FollowTargetYaw,
	/** 設定が有限でない、または Max Assistance Yaw Speed <= 0。 */
	InvalidSettings,
	/** このフレームに Set Orbit Rotation があった。 */
	ExplicitRotation,
	/** このフレームにカメラの入力があった。 */
	ManualInput,
	/** 1つ以上の止め元が Suppress Camera Assistance している。 */
	SuppressedBySource,
	/** ACF のカメラが画面に出ていない: 外部の ViewTarget（Sequencer の Camera Cut）か Suppress Output。 */
	ViewNotShown,
	/** この Rig は画面を握っている要求ではない（ブレンドの出ていくカメラ、または解放されたもの）。 */
	NotInControl,
	/** 止めるものが無くなってから、まだ Recenter Delay 秒たっていない。 */
	RecenterDelay,
	/** 水平の速さがしきい値より小さい（開始時、または移動中の停止）。 */
	BelowSpeed,
	/** 移動しているが、まだ Required Movement Duration 秒たっていない。 */
	MovementDuration,
	/** 移動の向きがカメラの方を向いている（Backward Exclusion Angle の中）。 */
	MovingTowardCamera,
	/** 向きとの差が Angular Dead Zone の中: 回すものが無い。 */
	Aligned,
};

/**
 * 1フレーム分のカメラを評価する前に集めるもの全て（パイプラインの1段目）。
 * スタックにだけ置き、保存はしないので、生のポインタでよい。
 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEvaluationContext
{
	/** このフレームのゲーム時間の経過（秒）。 */
	float DeltaTime = 0.f;

	/** 評価の GFrameCounter。Engine の1フレームに最大1回だけ評価するために使う。 */
	uint64 FrameNumber = 0;

	/** null のことがある（例: ユニットテスト）。 */
	APlayerController* PlayerController = nullptr;

	/** プレイヤーの World（Collision の問い合わせ、デバッグの描画）。ユニットテストでは null。 */
	UWorld* World = nullptr;

	/** ACF より前に UE 自身のカメラのパイプラインが作った姿勢（ViewTarget と、それより前の Modifier）。 */
	FACFCameraPose UpstreamPose;

	/** PlayerController の Control Rotation（Controller があれば）。 */
	FRotator ControlRotation = FRotator::ZeroRotator;
	/** ControlRotation が有効か（Controller があるか）。 */
	bool bHasControlRotation = false;

	/** 視点の幅と高さ。画面空間の Composer が使う。 */
	float AspectRatio = 16.f / 9.f;

	/**
	 * 描画される水平の FOV の半分の tan と、姿勢の FOV の半分の tan の比（投影の一致のため）。
	 * 1 = 姿勢の FOV が描画される水平の FOV（MaintainXFOV、またはカメラ自身の縦横比の視点）。MaintainYFOV（UE の既定）では、
	 * カメラの縦横比より横長の視点は広く描画される: サブシステムは、このフレームの Viewport とカメラの設定に対する Engine 自身の
	 * 投影（FMinimalViewInfo::CalculateProjectionMatrixGivenView）からこれを設定する。こうして Composer・Lock-On・Group Framing・
	 * 構図の回復が、実際に描画されるものを構図に入れる。
	 */
	float HorizontalFovScale = 1.f;

	/**
	 * この評価が使うカメラの入力（X = Yaw、Y = Pitch、「入力の単位」）: 時間の進む前回の評価からためた差分と、
	 * 速さの入力 * DeltaTime の和。Director が埋める。時間の進まない評価ではゼロ（入力は次の評価のために残す）。
	 */
	FVector2D CameraInput = FVector2D::ZeroVector;

	/**
	 * CameraInput の2つの部分。単位が違うので分けて持つ（Director が埋め、時間の進まない評価ではゼロ）。
	 * Delta = AddCameraInput の差分（入力の単位で、既に移動量: マウス）。Rate = SetCameraInputRate の値（1秒あたりの入力の単位: スティック）。
	 * CameraInput == Delta + Rate * DeltaTime。
	 */
	FVector2D CameraInputDelta = FVector2D::ZeroVector;
	/** SetCameraInputRate の値（1秒あたりの入力の単位）。 */
	FVector2D CameraInputRate = FVector2D::ZeroVector;

	/**
	 * このフレームの World の実際の Time Dilation（実時間1秒あたりのゲームの秒数）。サブシステムが埋める。
	 * DeltaTime はゲーム時間で、DeltaTime / TimeDilation が実時間。ユニットテストや World が無いときは 1。
	 */
	float TimeDilation = 1.f;

	/** このローカルプレイヤーの戦闘の状態（Director が SetCombatState から埋める）。 */
	FACFCameraCombatState Combat;

	/**
	 * 出力バイパス中の評価。現在の ViewTarget が Camera Modifier を通さない（Sequencer の Camera Cut が
	 * ACameraActor を映している等）ため、この評価結果は画面に出ない。内部状態を最新に保つための裏評価である。
	 */
	bool bOutputBypassed = false;

	/** Director が埋める。カメラの補助を止めている止め元がある（手動の入力は止めない）。 */
	bool bAssistanceSuppressed = false;

	/** Director が埋める。ACF の出力を止めている止め元がある（Suppress Output）: プレイヤーに見えているのは ACF ではない。 */
	bool bOutputSuppressed = false;
};

/**
 * PlayerCameraManager の Camera Modifier の1回の呼び出しが、どの ViewTarget のものかを ACF がどう判断したか。
 * 外部の ViewTarget（Sequencer のカメラ、カットシーンのカメラ）に ACF のカメラを出さないために、ACF はこれを知る必要がある。
 */
UENUM(BlueprintType)
enum class EACFViewTargetResolution : uint8
{
	/** まだ Modifier の呼び出しが無い（または PlayerCameraManager が無い）。 */
	None,
	/** 標準の APlayerCameraManager: POV は ViewTarget.POV / PendingViewTarget.POV そのもの（確実）。 */
	POVAddress,
	/** PlayerCameraManager が、この呼び出しがどの ViewTarget のものかを伝えた（FACFScopedOutputViewTarget）（確実）。 */
	Explicit,
	/** POV はコピーだが、PlayerCameraManager の ViewTarget は1つだけ（PendingViewTarget が無い）: その ViewTarget のもの。 */
	SingleViewTarget,
	/** ViewTarget のブレンド中の POV のコピーで、両方の ViewTarget の判断が同じ（両方が外部か、どちらも外部ではない）。 */
	SameDecision,
	/** 外部の ViewTarget とそうでない ViewTarget のブレンド中の POV のコピー: 分からない。ACF は書かない。 */
	Unresolved,
};

/** 姿勢からの、確認つきの戻りブレンドの結果（Blend ACF Camera From Pose / Current View For Player）。 */
UENUM(BlueprintType)
enum class EACFCameraReturnBlendResult : uint8
{
	/** 姿勢から ACF のカメラへのブレンドが、次のカメラ更新から始まる。 */
	Started,
	/** Blend Time が 0（または Cut の Curve）: ブレンドするものが無く、ACF のカメラを直接見せる。成功として数える。 */
	Cut,
	/** 指定したプレイヤーの PlayerController・ACF のサブシステムが無い。 */
	NoPlayer,
	/** プレイヤーにまだ PlayerCameraManager が無い（何も評価されず、ブレンドの開始が遅れてしまう）。 */
	NoCameraManager,
	/** ACF のカメラの要求が無い: ブレンドする先の ACF のカメラが無い。 */
	NoCameraRequest,
	/** PlayerCameraManager が ViewTarget をブレンドしている（SetViewTargetWithBlend / Sequencer の Ease）: ACF は2つ目のブレンドを足さない。 */
	CameraManagerBlending,
	/** 画面の ViewTarget が外部の ViewTarget（ACF はそこに出力しない）: 先にゲームプレイの ViewTarget へ戻す。 */
	ExternalViewTargetActive,
	/** 姿勢が有限でない・その視野角が有効でない（カメラの健全性の診断に数える）。 */
	InvalidPose,
	/** Blend Time が NaN、無限、または負。 */
	InvalidBlendTime,
};

/** ACF が見つけ、状態と出力に入れなかった無効な値（NaN / Inf / 無効な FOV など）。Director が作られてからの数。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraHealthDiagnostics
{
	GENERATED_BODY()

	/** 見つけた問題の合計。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 TotalIssues = 0;

	/** 有限でなかった対象の Transform（そのフレームは解決できなかったものとして扱う）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidTargets = 0;

	/** NaN / Inf / 負だった経過時間（時間 0 として評価する）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidDeltaTimes = 0;

	/** 有効でなかった UE のカメラの姿勢（上流）、Control Rotation、ACF の下の PCM の姿勢。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidUpstreamPoses = 0;

	/** 拒否した実行時の入力（カメラの入力、軌道の回転、Blend From Pose、ブレンド・抑制の時間）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 RejectedInputs = 0;

	/** 無効だったノードの出力（そのノードの無効な成分は捨てた）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidNodeOutputs = 0;

	/** エフェクトの出力が無効だったフレーム（そのフレームはエフェクトを捨てた）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidEffectOutputs = 0;

	/** それでも無効だった最終・ブレンド後の姿勢（代わりの姿勢を使った）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 InvalidFinalPoses = 0;

	/** 最後の問題の説明: 何が、ノード、要求、パラメータ、代わりの値、フレーム。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	FString LastIssue;

	/** 最後の問題が起きた Engine のフレーム番号。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int64 LastIssueFrame = 0;
};

/** 今の PlayerCameraManager での、ACF の出力の互換性の診断。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraOutputDiagnostics
{
	GENERATED_BODY()

	/** 診断の対象の PlayerCameraManager のクラス。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	FName CameraManagerClass;

	/** 最後の出力の Modifier の呼び出しの判断。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	EACFViewTargetResolution LastResolution = EACFViewTargetResolution::None;

	/** 出力の Modifier を動かした最後のカメラ更新の Engine のフレーム。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int64 Frame = 0;

	/** そのフレームの出力の Modifier の呼び出しの回数（標準の PCM なら 1、ViewTarget のブレンド中は 2）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 Passes = 0;

	/** そのフレームの呼び出しのうち、ACF がカメラを書いたものの回数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 Writes = 0;

	/** PlayerCameraManager が POV のコピー（ViewTarget.POV / PendingViewTarget.POV ではない）を渡したことがあれば true。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	bool bPOVCopied = false;

	/** ViewTarget が分からなかったために ACF が飛ばした呼び出しの回数（この PlayerCameraManager が作られてから）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Action Camera")
	int32 UnresolvedPasses = 0;
};

/** 1フレーム分の Director の最終結果（パイプラインの6段目）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEvaluationResult
{
	GENERATED_BODY()

	/** ACF が作ったカメラの姿勢（要求の間のブレンドを含む）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FACFCameraPose Pose;

	/**
	 * ACF が上流の UE のカメラをどれだけ上書きするか。0 = UE のカメラのまま、1 = 全て ACF。
	 * 出力の処理が、受け取る上流の各 POV に対して適用する。
	 * 出力の抑制（Suppress Output。Suppress Output While Playing の Level Sequence も）を含む。
	 * 画面に外部の ViewTarget（例: Sequencer の Camera Cut）が出ていても、この値は変わらない: 出力の Modifier がその ViewTarget に
	 * 何も書かないだけ（bOutputBypassed を参照）。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float Weight = 0.f;

	/** 出力の抑制を掛ける前の、要求とブレンドだけによる Weight。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float RequestWeight = 0.f;

	/** ACF の出力を止めている止め元がある間は true（きれいに再開できるよう、評価は続ける）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	bool bOutputSuppressed = false;

	/**
	 * 現在の ViewTarget が Camera Modifier を通さないため、ACF の結果が画面に出ていない（Sequencer の Camera Cut など）。
	 * Weight は変えない（PCM の ViewTarget Blend と二重にフェードしないため）。評価は裏で続いている。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	bool bOutputBypassed = false;

	/**
	 * ゲームプレイ用のカメラ: 上流の UE の姿勢と、Collision 後の ACF の姿勢を Weight で合わせたもの。つまり ACF の位置のエフェクト
	 * （Collision の前に適用する）は含むが、ACF の回転・FOV のエフェクトと UE の Camera Shake は含まない。照準やインタラクションの
	 * トレースにはこれを使う。見た目のカメラ（描画されるもので、全てのエフェクトと Shake を含む）は PlayerCameraManager の
	 * カメラのキャッシュ。PlayerCameraManager の ViewTarget のブレンド中は、出ていく ViewTarget の姿勢を元にする。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FACFCameraPose AimPose;

	/** このフレームに ACF が受け取った UE のカメラの姿勢（最初の PCM の呼び出し）。デバッグ・比較用。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FACFCameraPose UpstreamPose;

	/** 今画面を握っている要求（UE のカメラへ戻るブレンド中・UE のカメラのままのときは無効）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FACFCameraRequestHandle ActiveRequest;

	/** 要求の間をブレンドしているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	bool bIsBlending = false;

	/** 今のトランジションの進み具合。ブレンドしていなければ 1。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float BlendAlpha = 1.f;

	/** 生きている要求の数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	int32 NumRequests = 0;

	/** Constraint Solver: Deoccluder が見せられなかった対象（ジオメトリの後ろに隠れている）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera|Constraints")
	int32 NumOccludedTargets = 0;

	/** Deoccluder の補正の後も、プレイヤー自身が隠れたまま（解けない）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera|Constraints")
	bool bPlayerOccluded = false;

	/** Group Framing が、回復で許されるより大きな FOV を必要とした: 一部の対象が画面から少しはみ出ることがある。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera|Constraints")
	bool bFramingLimited = false;

	/** 構図を計算した視点（縦横比、描画される水平の FOV と姿勢の FOV の tan の比）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float AspectRatio = 0.f;

	/** 描画される水平の FOV と姿勢の FOV の tan の比。 */
	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float HorizontalFovScale = 1.f;

	/** この結果を作った Engine のフレーム。 */
	uint64 FrameNumber = 0;

	bool HasInfluence() const { return Weight > 0.f; }
};
