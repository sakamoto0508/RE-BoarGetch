#pragma once

#include "CoreMinimal.h"
#include "ACFCameraSequence.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "ACFCameraSequencePlayer.generated.h"

class UACFCameraDirector;
struct FACFCameraEvaluationContext;

/**
 * シーケンスの再生1つ（ハンドル1つ）の実行時の状態。1人のローカルプレイヤーの Director が持つ。
 *
 * 所有: 再生はカメラの要求を最大1つ（今のショット）と、そのショットが始めたエフェクトを持つ。ショットの切り替えは、先に次の
 * ショットの要求を追加してから前の要求を外し（Director はブレンドの生きている元としてだけそれを生かしておく）、前のショットの
 * Shot の寿命のエフェクトを解放する。再生を終えると、その要求を外し（戻り・Cancel のブレンドで）、まだ持っている全ての
 * エフェクトを止める。
 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequencePlayback
{
	GENERATED_BODY()

	/** 再生が持つエフェクト1つ。 */
	struct FOwnedEffect
	{
		/** エフェクトのハンドル。 */
		FACFCameraEffectHandle Handle;
		/** エフェクトの寿命。 */
		EACFCameraShotEffectLifetime Lifetime = EACFCameraShotEffectLifetime::Shot;
	};

	/** この再生のハンドル。 */
	FACFCameraSequenceHandle Handle;

	/** 再生しているシーケンス（共有され、変わらない）。 */
	UPROPERTY()
	TObjectPtr<const UACFCameraSequence> Sequence = nullptr;

	/** 再生ごとのパラメータ。 */
	UPROPERTY()
	FACFCameraSequenceParams Params;

	/** 今のショット（開始済み）。最初のカメラ更新の前は INDEX_NONE。 */
	int32 ShotIndex = INDEX_NONE;
	/** 今のショットで過ぎたシーケンスの時間（秒）。 */
	float ShotTime = 0.f;
	/** 再生が始まってからのシーケンスの時間（秒）。 */
	float SequenceTime = 0.f;
	/** シーケンスの時間の倍率。 */
	float PlayRate = 1.f;
	/** Hold の数（0 より大きい間はショットの時間を止める）。 */
	int32 HoldCount = 0;
	/** 最初のショットを始めたか。 */
	bool bStarted = false;
	/** 今のショットが Fallback Preset を使っているか。 */
	bool bUsingFallback = false;
	/** 次のカメラ更新で Advance を適用するか。 */
	bool bPendingAdvance = false;
	/** 次のカメラ更新で飛ぶショットの位置（INDEX_NONE なら無し）。 */
	int32 PendingJump = INDEX_NONE;
	/** 今のショットのカメラの要求。 */
	FACFCameraRequestHandle Request;
	/** 攻撃側が割り当てられていたか（破棄を検出するため）。 */
	bool bTracksAttacker = false;
	/** 対象が割り当てられていたか（破棄を検出するため）。 */
	bool bTracksTarget = false;
	/** Instigator が割り当てられていたか（破棄を検出するため）。 */
	bool bTracksInstigator = false;
	/** 再生が持っているエフェクト。 */
	TArray<FOwnedEffect> Effects;
};

/** カメラを時間なしで1回評価した結果（ショットが収まるかの試し）。 */
struct FACFCameraProbeResult
{
	/** PostBlend の段（Collision）の前の姿勢。 */
	FACFCameraPose DesiredPose;
	/** PostBlend の段（Collision）の後の姿勢。 */
	FACFCameraPose Pose;
	/** Collision の制約があるか。 */
	bool bHasConstraint = false;
	/** Collision のピボット（ワールド座標）。 */
	FVector Pivot = FVector::ZeroVector;
	/** Collision のチャンネル。 */
	ECollisionChannel Channel = ECC_Camera;
	/** Collision で無視する Actor（その試しの間だけ有効）。 */
	TArray<const AActor*, TInlineAllocator<4>> IgnoredActors;
};

/**
 * 1人のローカルプレイヤーのカメラのシーケンスを、Director のカメラの要求とエフェクトの上で再生する（別の PlayerCameraManager は
 * 使わない）。UACFCameraDirector::Evaluate が、1フレーム1回のガードの中で、有効な要求を選ぶ前に進める。そのためショットの切り替えは
 * 同じフレームに見え、時間はちょうど1フレームに1回進む。
 *
 * 時間: シーケンスの時間 = カメラの DeltaTime（ゲーム時間: 全体の Time Dilation を含み、World の Pause 中は進まない）x PlayRate x
 * 攻撃側の Custom Time Dilation（任意）。モンタージュからは読まない: アニメーションに合わせなければならないショットは、イベント
 * （Anim Notify）で終え、Duration はタイムアウトにする。README の「Camera Sequence / Finisher」の章を参照。
 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSequencePlayer
{
	GENERATED_BODY()

	FACFCameraSequenceHandle Play(UACFCameraDirector& Director, const UACFCameraSequence* Sequence, const FACFCameraSequenceParams& Params);

	/**
	 * 命令を適用する。Advance / Jump は記録しておき、次のカメラ更新で適用する（1フレームに Advance が何回来ても1回だけ進み、
	 * 最後の Jump が勝つ）。Hold / Release / Finish / Cancel はすぐに適用する。
	 */
	bool SendCommand(UACFCameraDirector& Director, FACFCameraSequenceHandle Handle, EACFCameraSequenceCommand Command, FName ShotName = NAME_None);

	/** 位置で飛ぶ（INDEX_NONE・範囲外なら拒否する）。 */
	bool JumpToShot(FACFCameraSequenceHandle Handle, int32 ShotIndex);

	/** 攻撃側か対象が Actor である全ての再生に Command を送る（null なら全て）。受け取った数を返す。 */
	int32 SendCommandToActor(UACFCameraDirector& Director, const AActor* Actor, EACFCameraSequenceCommand Command, FName ShotName = NAME_None);

	bool SetPlayRate(FACFCameraSequenceHandle Handle, float PlayRate);
	bool IsPlaying(FACFCameraSequenceHandle Handle) const { return Find(Handle) != nullptr; }
	bool GetState(const UACFCameraDirector& Director, FACFCameraSequenceHandle Handle, FACFCameraSequenceState& OutState) const;
	int32 Num() const { return Playbacks.Num(); }
	void GetHandles(TArray<FACFCameraSequenceHandle>& Out) const
	{
		Out.Reset();
		for (const FACFCameraSequencePlayback& Playback : Playbacks)
		{
			Out.Add(Playback.Handle);
		}
	}
	const FACFCameraSequencePlayback* FindPlayback(FACFCameraSequenceHandle Handle) const { return Find(Handle); }

	/** 全ての再生を終える（理由は Cancelled）。 */
	void StopAll(UACFCameraDirector& Director, bool bImmediate);

	/** 1フレームに1回、Director の Evaluate から（有効な要求を選ぶ前に）呼ばれる。 */
	void Tick(UACFCameraDirector& Director, const FACFCameraEvaluationContext& Context);

	/** 前回の呼び出しからの通知（サブシステムがカメラ更新の外で Broadcast する）。 */
	void ConsumeEvents(TArray<FACFCameraSequenceEvent>& Out);
	bool HasEvents() const { return Events.Num() > 0; }

private:
	FACFCameraSequencePlayback* Find(FACFCameraSequenceHandle Handle);
	const FACFCameraSequencePlayback* Find(FACFCameraSequenceHandle Handle) const;
	int32 FindIndex(FACFCameraSequenceHandle Handle) const;

	void TickPlayback(UACFCameraDirector& Director, int32 Index, const FACFCameraEvaluationContext& Context);
	/** Index のショットを始める。Carry で完全に覆われるショット・収まらずに飛ばすショットは通り過ぎる。再生が終わったら false。 */
	bool BeginShotChain(UACFCameraDirector& Director, int32 PlaybackIndex, int32 ShotIndex, float Carry, const FACFCameraEvaluationContext& Context);
	bool StartShot(UACFCameraDirector& Director, FACFCameraSequencePlayback& Playback, int32 ShotIndex, float Carry, const FACFCameraEvaluationContext& Context, bool& bOutInfeasible);
	void EndCurrentShot(UACFCameraDirector& Director, FACFCameraSequencePlayback& Playback, EACFCameraSequenceEndReason Reason);
	void EndPlayback(UACFCameraDirector& Director, int32 Index, EACFCameraSequenceEndReason Reason, const FACFCameraBlendSettings* ReturnBlend, bool bCutEffects, bool bShotEnded = false);
	FACFCameraRequestParams MakeShotParams(const FACFCameraSequencePlayback& Playback, const FACFCameraShot& Shot, int32 ShotIndex) const;
	bool IsShotFeasible(UACFCameraDirector& Director, const FACFCameraSequencePlayback& Playback, const FACFCameraShot& Shot, const FACFCameraRequestParams& ShotParams, const FACFCameraEvaluationContext& Context) const;
	void PushEvent(const FACFCameraSequencePlayback& Playback, EACFCameraSequenceEventType Type, int32 ShotIndex, EACFCameraSequenceEndReason Reason, bool bFallback = false);

	/** このプレイヤーの再生。 */
	UPROPERTY()
	TArray<FACFCameraSequencePlayback> Playbacks;

	/** まだ渡していない通知。 */
	TArray<FACFCameraSequenceEvent> Events;
	/** Tick している最中か（再入を防ぐため）。 */
	bool bTicking = false;
};
