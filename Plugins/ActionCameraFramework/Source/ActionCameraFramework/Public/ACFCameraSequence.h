#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ACFCameraTypes.h"
#include "ACFCameraSequence.generated.h"

class AActor;
class UACFCameraPreset;
class UACFCameraEffectPreset;

/**
 * 演出のカメラのシーケンス・フィニッシャーのカメラ。
 *
 * シーケンスはショットの一覧。各ショットは、シーケンスの再生が持つ普通のカメラの要求（自分のプリセット、優先度、Blend In、対象）
 * として再生するので、優先度・ブレンド・Collision・出力のガード・エフェクトは、ゲームプレイのカメラとまったく同じように働く。
 * ここではアニメーションを再生せず、ゲームプレイにも触れない: 再生の開始・操作・終了は、ゲームがハンドルを通して行う
 * （Blueprint、C++、ACF の Anim Notify）。
 */

/** ショットがカメラの対象に、再生のどの Actor を使うか。 */
UENUM(BlueprintType)
enum class EACFCameraShotRole : uint8
{
	None,
	/** フィニッシャーを行う Actor（ふつうはプレイヤーの Pawn）。 */
	Attacker,
	/** それを受ける Actor（敵・ボス）。 */
	Target,
};

/** ショットが自分で終わるのはいつか。イベント（Advance / Jump / Anim Notify）はいつでもショットを早く終えられる。 */
UENUM(BlueprintType)
enum class EACFCameraShotAdvanceMode : uint8
{
	/** Duration（シーケンスの時間）がたったら終わる。 */
	Duration,
	/**
	 * Advance のイベント（Anim Notify、ゲームプレイ）を待つ。Duration は安全のためのタイムアウト（0 = ずっと待つ）なので、Notify が
	 * 来なくても（モンタージュが中断された、LOD で Notify が除かれた）カメラが動かなくなることはない。
	 */
	WaitForEvent,
};

/** より優先度の高いカメラが画面を握っている間、再生がどうするか。 */
UENUM(BlueprintType)
enum class EACFCameraSequenceInterruptPolicy : uint8
{
	/** ショットの時間は進み続ける（アニメーションも再生し続ける）。中断が終わるとショットがまた映る。 */
	Continue,
	/** 画面を握っていない間、ショットの時間を止める。 */
	Pause,
	/** 再生を終える（理由は Interrupted）。 */
	Cancel,
};

/** 攻撃側か対象が破棄されたとき、再生がどうするか。 */
UENUM(BlueprintType)
enum class EACFCameraSequenceActorLostPolicy : uint8
{
	/** 終えて、Return Blend で前のカメラに戻る（既定で、安全）。 */
	Finish,
	/** 終えて、Cancel Blend で戻る。 */
	Cancel,
	/** 再生し続ける。ノードは最後に分かっている対象の位置を保つ（Target Lost Behavior）。 */
	Continue,
};

/** ショット・再生が終わった理由（通知と状態）。 */
UENUM(BlueprintType)
enum class EACFCameraSequenceEndReason : uint8
{
	None,
	/** ショット: その時間（Duration / タイムアウト）が切れた。再生: 最後のショットが終わった。 */
	Completed,
	/** ショット: Advance のイベント。再生: Finish が呼ばれた。 */
	Advanced,
	/** ショット: Jump で飛ばされた。 */
	Skipped,
	/** ショット: ここでは再生できない（代わりの試しに失敗し、Skip If Infeasible）。 */
	Infeasible,
	Cancelled,
	/** より優先度の高いカメラが引き継いだ（Interrupt Policy = Cancel）。 */
	Interrupted,
	/** 攻撃側か対象が破棄された。 */
	ActorLost,
	/** ショットのカメラの要求が消えた（誰か他が解放した、Instigator が破棄された、Release All Cameras）。 */
	RequestLost,
	/** Stop Other Sequences で別の再生が始まった。 */
	Replaced,
};

UENUM(BlueprintType)
enum class EACFCameraSequenceEventType : uint8
{
	ShotStarted,
	ShotEnded,
	SequenceEnded,
};

/** ゲームや Anim Notify が再生に送る命令。 */
UENUM(BlueprintType)
enum class EACFCameraSequenceCommand : uint8
{
	/** 今のショットを終えて次のショットを始める（最後のショットなら再生を終える）。 */
	AdvanceShot,
	/** ShotName という名前のショットへ飛ぶ（間のショットは飛ばす）。 */
	JumpToShot,
	/** ショットの時間を止める（数を数える: Hold ごとに Release が必要）。 */
	HoldShot,
	ReleaseShot,
	/** 通常の終了: Return Blend で前のカメラに戻る。 */
	Finish,
	/** 中断: Cancel Blend で戻り、エフェクトはすぐにカットする。 */
	Cancel,
};

/** ショットが始めたエフェクトがどれだけ生きるか。再生が終わるときは必ず止める。 */
UENUM(BlueprintType)
enum class EACFCameraShotEffectLifetime : uint8
{
	/** ショットが終わるときに解放する。 */
	Shot,
	/** 再生が終わるときに解放する。 */
	Sequence,
	/** 自分の終わりまで再生する（単発の衝撃）。再生が Cancel されたときはやはりカットする。 */
	FireAndForget,
};

/** ショットの開始時に始めるカメラのエフェクト1つ（再生が持つ）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraShotEffect
{
	GENERATED_BODY()

	/** ショット開始時に再生するカメラ効果プリセットです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<UACFCameraEffectPreset> Preset = nullptr;

	/** このショットから再生する効果全体の倍率です。1 は設定どおり、0 は効果なしです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect", meta = (ClampMin = "0.0"))
	float Scale = 1.f;

	/** 効果をショット終了時、シーケンス終了時、効果自身の終了時のどこまで再生するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	EACFCameraShotEffectLifetime Lifetime = EACFCameraShotEffectLifetime::Shot;
};

/** ショットが再生のどの Actor を対象にするか。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraShotTargets
{
	GENERATED_BODY()

	/** 要求の Follow Target（Follow / Orbital Follow / Shot Anchor のピボット）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets")
	EACFCameraShotRole Follow = EACFCameraShotRole::Attacker;

	/** 追従対象に指定するソケット名です。None はActorの位置を使用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets")
	FName FollowSocket;

	/** 要求の Look At Target（Look At / Lock-On / Shot Anchor の動きの軸）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets")
	EACFCameraShotRole LookAt = EACFCameraShotRole::Target;

	/** 注視対象に指定するソケット名です。None はActorの位置を使用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets")
	FName LookAtSocket;

	/** 構図に収める対象としてカウントする Attacker の重みです。0 はグループに追加しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets", meta = (ClampMin = "0.0"))
	float AttackerGroupWeight = 0.f;

	/** 構図に収める対象としてカウントする Target の重みです。0 はグループに追加しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets", meta = (ClampMin = "0.0"))
	float TargetGroupWeight = 0.f;

	/** グループ構図で各対象を収めるときに見込む半径（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets", meta = (ClampMin = "0.0", Units = cm))
	float GroupRadius = 80.f;
};

/**
 * 狭い場所での代わりの処理。ショットの開始時に1回だけ確かめる（ショットの途中では確かめないので、ショットの中で画面が飛ぶことは
 * ない）。ショットのカメラを時間なしで1回評価し（「試し」）、Collision が意図した距離の MinDistanceRatio より近くまで引き寄せなければ
 * ならないとき、または（bRequireLineOfSight）攻撃側・対象がそこから隠れているとき、そのショットは「収まらない」とし、代わりに
 * Fallback Preset を使う（それが無ければショットを飛ばし、それも無ければそのまま再生する: Collision はやはり壁の外に保つ）。
 * 負荷はショットの開始ごとに、Rig の評価1回と最大3回のトレース。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraShotFallback
{
	GENERATED_BODY()

	/** ショットが収まらないときに使う。null なら、bSkipIfInfeasible でない限り試しをしない。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	TObjectPtr<UACFCameraPreset> FallbackPreset = nullptr;

	/** 代わりのプリセットが無いとき: 収まらないショットを、詰まった状態で再生する代わりに飛ばす。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	bool bSkipIfInfeasible = false;

	/** Collision 後の距離 / 意図した距離（Collision のピボットから）がこれより小さいと、ショットは収まらない。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinDistanceRatio = 0.6f;

	/** 試したカメラから攻撃側・対象へのライントレースが、先に他のものに当たっても収まらないとする。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fallback")
	bool bRequireLineOfSight = true;

	bool NeedsProbe() const { return FallbackPreset != nullptr || bSkipIfInfeasible; }
};

/** カメラのシーケンスのショット1つ（デザイナーのデータ。実行時は共有され、変わらない）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraShot
{
	GENERATED_BODY()

	/** Jump To Shot・通知・デバッグに使う名前。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	FName Name;

	/** ショットが使うカメラ: 動的なもの（攻撃側・対象に追従）か、固定のもの（Freeze At Shot Start の Shot Anchor）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	TObjectPtr<UACFCameraPreset> Preset = nullptr;

	/** ショットを終了する条件です。Duration は設定秒数で進み、Wait For Event はイベントかタイムアウトで進みます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing")
	EACFCameraShotAdvanceMode AdvanceMode = EACFCameraShotAdvanceMode::Duration;

	/** シーケンスの時間の秒数（Duration モード）・安全のためのタイムアウト（Wait For Event。0 = なし）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0.0", Units = s))
	float Duration = 1.f;

	/** このショットへのトランジション（前のショットから、最初のショットならゲームプレイのカメラから、カットかブレンド）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing")
	FACFCameraBlendSettings BlendIn;

	/** 再生の優先度に足す値（1つのショットを他より上・下に置ける。例: ボスの登場の演出の下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	int32 PriorityOffset = 0;

	/** 追従と注視に使うActorの役割、ソケット、グループ構図の重みを指定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Targets")
	FACFCameraShotTargets Targets;

	/** このショットでの Collision ノードの Deoccluder（プリセットにあれば）。オフなら、作り込んだ構図をそのまま保つ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision")
	bool bEnableDeoccluder = false;

	/** 壁際などで構図を作れない場合に、別プリセットを再生するかショットを飛ばすかを設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Collision")
	FACFCameraShotFallback Fallback;

	/** ショット開始と同時に再生するカメラ効果です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TArray<FACFCameraShotEffect> Effects;

	FACFCameraShot()
	{
		BlendIn = FACFCameraBlendSettings::MakeCut();
	}
};

/**
 * Data Asset: ショットの順番付きの一覧と、再生の始まり方・終わり方。実行時は共有され、変わらない。各再生は自分の状態
 * （FACFCameraSequencePlayback）を持つので、複数のローカルプレイヤーが同時に再生できる。
 */
UCLASS(BlueprintType, meta = (ToolTip = "複数のカメラショットを順に再生する演出です。各ショットの構図、再生時間、カメラ効果を設定します。"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraSequence : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 配列の上から順に再生します。要素の Name を付けると、一覧や Jump To Shot でショットを識別できます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shots (ショット一覧)", meta = (TitleProperty = "Name"))
	TArray<FACFCameraShot> Shots;

	/** カメラリクエストの基準優先度です。各ショットの Priority Offset を加え、優先度の高いリクエストが表示されます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Playback (再生制御)")
	int32 Priority = 1000;

	/** 最後のショットを終えたときや Finish を呼んだときに、元のカメラへ戻るブレンドです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Return (元のカメラに戻る)")
	FACFCameraBlendSettings ReturnBlend;

	/** Cancel で途中終了したときに、元のカメラへ戻るブレンドです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Return (元のカメラに戻る)")
	FACFCameraBlendSettings CancelBlend;

	/** 優先度の高いカメラに画面を譲った間、再生を進めるか、時間を止めるか、終了するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Playback (再生制御)")
	EACFCameraSequenceInterruptPolicy InterruptPolicy = EACFCameraSequenceInterruptPolicy::Continue;

	/** 攻撃側・被攻撃側のActorが破棄されたときの処理です。Finish は Return Blend、Cancel は Cancel Blend でカメラを戻します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Playback (再生制御)")
	EACFCameraSequenceActorLostPolicy ActorLostPolicy = EACFCameraSequenceActorLostPolicy::Finish;

	/**
	 * シーケンスの時間に攻撃側の Custom Time Dilation を掛ける（攻撃側のヒットストップは、そのモンタージュと同じく、カメラの
	 * タイミングも止める）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Playback (再生制御)")
	bool bUseAttackerTimeDilation = true;

	/** 攻撃側・対象がカメラを押さないようにする（ショットの Collision Ignored Actors に追加する）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Playback (再生制御)")
	bool bCollisionIgnoresRoleActors = true;

	UACFCameraSequence()
	{
		ReturnBlend.Duration = 0.6f;
		CancelBlend = FACFCameraBlendSettings::MakeCut();
	}

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** シーケンスの再生1つの、中身を見せない ID（プロセスの中で一意なので、古いハンドルが新しい再生を操作することはない）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequenceHandle
{
	GENERATED_BODY()

	FACFCameraSequenceHandle() = default;
	explicit FACFCameraSequenceHandle(int32 InId) : Id(InId) {}

	bool IsValid() const { return Id != INDEX_NONE; }
	void Invalidate() { Id = INDEX_NONE; }
	int32 GetId() const { return Id; }
	bool operator==(const FACFCameraSequenceHandle& Other) const { return Id == Other.Id; }
	bool operator!=(const FACFCameraSequenceHandle& Other) const { return Id != Other.Id; }
	friend uint32 GetTypeHash(const FACFCameraSequenceHandle& Handle) { return ::GetTypeHash(Handle.Id); }
	FString ToString() const { return IsValid() ? FString::Printf(TEXT("ACFSequence#%d"), Id) : TEXT("ACFSequence#None"); }

private:
	/** 再生の ID（INDEX_NONE なら無効）。 */
	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/** 再生ごとのパラメータ（シーケンスの Asset は共有のまま）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequenceParams
{
	GENERATED_BODY()

	/** フィニッシャーを行う Actor。寿命は延ばさない。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence")
	TWeakObjectPtr<AActor> Attacker;

	/** それを受ける Actor。寿命は延ばさない。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence")
	TWeakObjectPtr<AActor> Target;

	/** Asset の優先度を上書きするか。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence", meta = (InlineEditConditionToggle))
	bool bOverridePriority = false;

	/** bOverridePriority のときに使う優先度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence", meta = (EditCondition = "bOverridePriority"))
	int32 Priority = 1000;

	/**
	 * シーケンスの時間の倍率。ショットの時間を Duration で決めるときは、モンタージュの再生速度に合わせる（イベントで進むショットには
	 * 要らない）。再生中にも変えられる（Set ACF Camera Sequence Play Rate）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence", meta = (ClampMin = "0.0"))
	float PlayRate = 1.f;

	/** 任意の持ち主: これを破棄すると再生が終わる（その要求はこれを Instigator にする）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence")
	TWeakObjectPtr<UObject> Instigator;

	/** 先にこのプレイヤーの他の全ての再生を終える（理由は Replaced）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence")
	bool bStopOtherSequences = true;

	/** 最初のショット（シーケンスの途中へ直接飛ぶ。例: スキップの後）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence", meta = (ClampMin = "0"))
	int32 StartShot = 0;
};

/** 再生のスナップショット（Blueprint・UI・デバッグ用）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequenceState
{
	GENERATED_BODY()

	/** 再生中か。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bIsPlaying = false;

	/** 今のショットの位置。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	int32 ShotIndex = INDEX_NONE;

	/** ショットの数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	int32 NumShots = 0;

	/** 今のショットの名前。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	FName ShotName;

	/** 今のショットで過ぎたシーケンスの時間（再生速度・Time Dilation が掛かり、Hold の間は止まる）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	float ShotTime = 0.f;

	/** 今のショットの長さ（秒）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	float ShotDuration = 0.f;

	/** 再生が始まってからのシーケンスの時間（秒）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	float SequenceTime = 0.f;

	/** シーケンスの時間の倍率。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	float PlayRate = 1.f;

	/** Hold で止まっているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bHeld = false;

	/** Advance のイベントを待っているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bWaitingForEvent = false;

	/** 今のショットのカメラが画面を握っているか（中断中と、最初のカメラ更新の前は false）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bInControl = false;

	/** 今のショットが Fallback Preset を再生しているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bUsingFallback = false;

	/** 今のショットのカメラの要求。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	FACFCameraRequestHandle ShotRequest;

	/** この再生が持っているエフェクトの数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	int32 NumOwnedEffects = 0;
};

/** 再生の通知（ショットの開始・終了、再生の終了）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequenceEvent
{
	GENERATED_BODY()

	/** 通知した再生。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	FACFCameraSequenceHandle Sequence;

	/** 通知の種類。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	EACFCameraSequenceEventType Type = EACFCameraSequenceEventType::ShotStarted;

	/** ショットの位置。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	int32 ShotIndex = INDEX_NONE;

	/** ショットの名前。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	FName ShotName;

	/** 終わった理由（ShotEnded / SequenceEnded のときだけ）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	EACFCameraSequenceEndReason Reason = EACFCameraSequenceEndReason::None;

	/** ShotStarted で、Fallback Preset を使っているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Sequence")
	bool bFallback = false;
};
