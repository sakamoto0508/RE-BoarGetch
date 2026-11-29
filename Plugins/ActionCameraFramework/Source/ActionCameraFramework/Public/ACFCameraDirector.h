#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACFCameraTypes.h"
#include "ACFCameraRigInstance.h"
#include "ACFCameraNode.h"
#include "Effects/ACFCameraEffectStack.h"
#include "ACFCameraSequencePlayer.h"
#include "ACFCameraProfiler.h"
#include "ACFCameraHealth.h"
#include "ACFCameraTuning.h"
#include "ACFCameraDirector.generated.h"

class UACFCameraPreset;

/** 最後の評価の時点での、要求の間のトランジションと出力のフェード（読み取り専用。ツール用）。 */
struct FACFCameraTransitionInfo
{
	/** トランジション中か。 */
	bool bActive = false;
	/** ブレンドの経過秒数（カットなら 0）。 */
	float Elapsed = 0.f;
	/** ブレンドの長さ（秒。カットなら 0）。 */
	float Duration = 0.f;
	/** ブレンドの形。 */
	EACFCameraBlendCurve Curve = EACFCameraBlendCurve::Cut;
	/** 生きている元の要求（無効なら、スナップショットの姿勢か UE のカメラからのブレンド）。 */
	FACFCameraRequestHandle From;
	/** ブレンドの元の ACF の Weight（1 = ACF、0 = UE のカメラ）。 */
	float FromWeight = 0.f;
	/** ブレンドの先の ACF の Weight（1 = ACF、0 = UE のカメラ）。 */
	float ToWeight = 0.f;
	/** 出力の抑制のフェードの今の値（1 = 抑制していない）。 */
	float SuppressionValue = 1.f;
	/** 出力の抑制のフェードの目標の値。 */
	float SuppressionTarget = 1.f;
	/** 出力の抑制のフェードの長さ（秒）。 */
	float SuppressionDuration = 0.f;
};

/**
 * 複数のシステムが同時に持てる、プレイヤーごとの要求の止め元の集まり（出力の抑制、カメラの補助の抑制）。弱参照で持つ:
 * 止め元は何回追加しても1回だけ数え、破棄された（または Garbage の）止め元はもう数えない。破棄されたものと同じアドレスに
 * 作られた新しいオブジェクトは別の止め元になる（TWeakObjectPtr はアドレスだけでなくオブジェクトのシリアル番号で比べる）。
 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSourceSet
{
	/** null、または既に集まりにある止め元なら false。 */
	bool Add(const UObject* Source)
	{
		if (!Source || Contains(Source))
		{
			return false;
		}
		Sources.Emplace(Source);
		return true;
	}
	/** 止め元が集まりに無ければ false。 */
	bool Remove(const UObject* Source)
	{
		return Source && Sources.RemoveAll([Source](const TWeakObjectPtr<const UObject>& Entry) { return Entry.Get(/*bEvenIfGarbage*/ true) == Source; }) > 0;
	}
	bool Contains(const UObject* Source) const
	{
		return Source && Sources.ContainsByPredicate([Source](const TWeakObjectPtr<const UObject>& Entry) { return Entry.Get(/*bEvenIfGarbage*/ true) == Source; });
	}
	/** 破棄された（または Garbage の）止め元を外す。何か外したら true。 */
	bool Prune()
	{
		return Sources.RemoveAll([](const TWeakObjectPtr<const UObject>& Entry) { return !Entry.IsValid(); }) > 0;
	}
	/**
	 * Prune() に加えて、後片付け中・終了中の World（破棄、PIE の終了、マップの移動。GC で無効になる前）に属する止め元と、
	 * World を渡したときはそれ以外の World に属する止め元も外す。何か外したら true。
	 */
	bool PruneWorld(const UWorld* World);
	int32 Num() const { return Sources.Num(); }
	bool IsEmpty() const { return Sources.IsEmpty(); }
	void Reset() { Sources.Reset(); }

private:
	/** 止め元。寿命は延ばさない。 */
	TArray<TWeakObjectPtr<const UObject>, TInlineAllocator<2>> Sources;
};

/** 画面を握っているカメラの位置の固い制約。最後の出力のガードのために、フレームをまたいで持つ。 */
struct FACFCameraOutputConstraint
{
	/** 制約が有効か（画面を握っているカメラに Collision ノードがあるか）。 */
	bool bValid = false;
	/** カメラが近づけるピボット（ワールド座標）。 */
	FVector Pivot = FVector::ZeroVector;
	/** 確認に使う球の半径（cm）。 */
	float ProbeRadius = 0.f;
	/** 確認に使う Collision のチャンネル。 */
	TEnumAsByte<ECollisionChannel> Channel = ECC_Camera;
	/** 確認で無視する Actor。寿命は延ばさない。 */
	TArray<TWeakObjectPtr<const AActor>> IgnoredActors;
};

/** 要求1つの内部の記録。 */
USTRUCT()
struct FACFCameraRequestEntry
{
	GENERATED_BODY()

	/** この要求のハンドル。 */
	FACFCameraRequestHandle Handle;

	/** 要求した側が渡したパラメータ。 */
	UPROPERTY()
	FACFCameraRequestParams Params;

	/** この要求のカメラの Rig とその状態。 */
	UPROPERTY()
	FACFCameraRigInstance Rig;

	/** 単調に増える追加の順番。優先度の同点を決める（新しいものが勝つ）。 */
	uint64 Sequence = 0;

	/** Instigator が渡されたか。渡されていれば、それを失うことは「自動で解放する」を意味する。 */
	bool bTracksInstigator = false;
};

/**
 * どのカメラが画面を握るか、画面の握り方がどう変わるか（優先度とブレンド）を決める。
 *
 * Director は1人のローカルプレイヤーのカメラの要求を持ち、Engine の1フレームにつき FACFCameraEvaluationResult を1つ作る。
 * PlayerCameraManager とは直接やり取りしない。それは出力の処理（UACFCameraOutputModifier）の仕事で、そのおかげで Director は
 * World なしでテストできる。
 *
 * トランジションの考え方（README.md の「ルール」を参照）:
 *  - 一番優先度の高い要求が有効になる。同点なら一番新しいもの。
 *  - カメラの切り替えは、新しいカメラの Blend In でブレンドする。出ていく側は、その場で評価し続ける（解放されていても Rig は
 *    更新され続ける）か、止める（Snapshot）かのどちらか。
 *  - 別のトランジションを中断するトランジションは、必ず今作っている姿勢のスナップショットから始める。そのため画面が飛ばない。
 *  - UE のカメラは暗黙の一番下の層: ACF が画面を握るときに RequestWeight が 0 → 1 にブレンドし、最後の要求が無くなると
 *    1 → 0（解放した要求の Blend Out）にブレンドする。
 *  - 出力の抑制（ゲームやデバッグのシステムが視点を持つ）は、評価を止めずに最終の Weight をフェードさせる。そのため ACF は最新の
 *    状態から再開できる。Level Sequencer の Camera Cut は抑制しない: そのカメラは外部の ViewTarget で、出力の Modifier は
 *    それに手を出さない（bOutputBypassed の評価）。
 */
UCLASS(BlueprintType)
class ACTIONCAMERAFRAMEWORK_API UACFCameraDirector : public UObject
{
	GENERATED_BODY()

public:
	/** プリセットが null なら無効なハンドルを返す（ログも出す）。 */
	FACFCameraRequestHandle AddRequest(const UACFCameraPreset* Preset, const FACFCameraRequestParams& Params);

	/**
	 * 要求を外す。分からない・既に解放されたハンドルは無視する（false を返す）。
	 * @param BlendOutOverride    この解放で画面を UE のカメラに返すときに使う、任意のブレンド。
	 * @param bOverrideAnyReturn  どのカメラが引き継いでも BlendOutOverride を使う（下の要求が引き継ぐときも、その Blend In の代わりに）。
	 *                            外す要求が有効な要求のときだけ。シーケンスは、フィニッシャーから Lock-On・ゲームプレイのカメラへ
	 *                            シーケンスの Return Blend で戻るときにこれを使う。
	 */
	bool RemoveRequest(FACFCameraRequestHandle Handle, const FACFCameraBlendSettings* BlendOutOverride = nullptr, bool bOverrideAnyReturn = false);

	/** 全ての要求を外す。bImmediate なら、すぐにカットで UE のカメラへ戻る。 */
	void RemoveAllRequests(bool bImmediate);

	/** 生きている要求の追従・注視の対象を置き換える。分からないハンドルなら false。 */
	bool SetRequestTargets(FACFCameraRequestHandle Handle, const FACFCameraTarget& FollowTarget, const FACFCameraTarget& LookAtTarget);

	/** 注視の対象（= Lock-On ノードがロックしている対象）だけを置き換える。ノードは新しい対象へなめらかに移る。 */
	bool SetRequestLookAtTarget(FACFCameraRequestHandle Handle, const FACFCameraTarget& LookAtTarget);

	/** 生きている要求の対象グループ。AddOrUpdate / Remove / Set は、分からないハンドルなら false。 */
	bool AddGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTargetGroupMember& Member);
	bool RemoveGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTarget& Target);
	bool SetGroupMembers(FACFCameraRequestHandle Handle, const TArray<FACFCameraTargetGroupMember>& Members);
	bool SetRequestDeoccluderEnabled(FACFCameraRequestHandle Handle, bool bEnabled);
	const FACFCameraTargetGroup* GetGroup(FACFCameraRequestHandle Handle) const;

	bool HasRequest(FACFCameraRequestHandle Handle) const;
	int32 GetNumRequests() const { return Requests.Num(); }
	FACFCameraRequestHandle GetActiveRequest() const { return ActiveHandle; }

	/** 進行中のトランジション・出力のフェード（Debugger 用）。読み取り専用のコピーで、これを通して何も変えられない。 */
	FACFCameraTransitionInfo GetTransitionInfo() const
	{
		FACFCameraTransitionInfo Info;
		Info.bActive = Transition.bActive;
		Info.Elapsed = Transition.Elapsed;
		Info.Duration = TransitionBlend.IsCut() ? 0.f : TransitionBlend.Duration;
		Info.Curve = TransitionBlend.Curve;
		Info.From = Transition.LiveSource;
		Info.FromWeight = Transition.FromWeight;
		Info.ToWeight = Transition.ToWeight;
		Info.SuppressionValue = SuppressionFade.Value;
		Info.SuppressionTarget = SuppressionFade.To;
		Info.SuppressionDuration = SuppressionFade.Duration;
		return Info;
	}

	/** 今画面を握るはずの要求（一番高い優先度で、一番新しいもの）。有効な要求は次の Evaluate で変わる。 */
	FACFCameraRequestHandle GetBestRequest() const;

	/**
	 * 時間を進めず、生きている要求にも触れずに Preset を1回評価する（新しい Rig、DeltaTime 0、Body → Aim → Framing → PostBlend）。
	 * ショットが始まる前に、収まるかを試すのに使う。Preset が null なら false。
	 * 一時的な Rig の状態を確保するので、毎フレームではなくイベント（ショットの開始）で呼ぶ。
	 */
	bool ProbeCamera(const UACFCameraPreset* Preset, const FACFCameraRequestParams& Params, const FACFCameraEvaluationContext& Context, FACFCameraProbeResult& OutResult) const;

	// --- カメラのシーケンス・フィニッシャーのカメラ（FACFCameraSequencePlayer を参照） -----------------------------------

	FACFCameraSequenceHandle PlaySequence(const UACFCameraSequence* Sequence, const FACFCameraSequenceParams& Params) { return Sequences.Play(*this, Sequence, Params); }

	/**
	 * プリセット1つのフィニッシャー: 1回だけのシーケンスを再生する（一時的な Asset をここで作る）。Duration 0 なら
	 * Finish / Cancel まで（タイムアウトなしの Wait For Event）。
	 */
	FACFCameraSequenceHandle PlayFinisherPreset(const UACFCameraPreset* Preset, AActor* Attacker, AActor* Target, float Duration,
		const FACFCameraBlendSettings& BlendIn, const FACFCameraBlendSettings& ReturnBlend, int32 Priority);

	bool SendSequenceCommand(FACFCameraSequenceHandle Handle, EACFCameraSequenceCommand Command, FName ShotName = NAME_None) { return Sequences.SendCommand(*this, Handle, Command, ShotName); }
	bool JumpToShot(FACFCameraSequenceHandle Handle, int32 ShotIndex) { return Sequences.JumpToShot(Handle, ShotIndex); }
	int32 SendSequenceCommandToActor(const AActor* Actor, EACFCameraSequenceCommand Command, FName ShotName = NAME_None) { return Sequences.SendCommandToActor(*this, Actor, Command, ShotName); }
	bool SetSequencePlayRate(FACFCameraSequenceHandle Handle, float PlayRate) { return Sequences.SetPlayRate(Handle, PlayRate); }
	bool GetSequenceState(FACFCameraSequenceHandle Handle, FACFCameraSequenceState& OutState) const { return Sequences.GetState(*this, Handle, OutState); }
	bool IsSequencePlaying(FACFCameraSequenceHandle Handle) const { return Sequences.IsPlaying(Handle); }
	int32 GetNumSequences() const { return Sequences.Num(); }
	void GetActiveSequences(TArray<FACFCameraSequenceHandle>& Out) const { Sequences.GetHandles(Out); }
	void StopAllSequences(bool bImmediate) { Sequences.StopAll(*this, bImmediate); }
	void ConsumeSequenceEvents(TArray<FACFCameraSequenceEvent>& Out) { Sequences.ConsumeEvents(Out); }
	bool HasSequenceEvents() const { return Sequences.HasEvents(); }

	/**
	 * 出力の権限: 1つ以上の止め元が出力を止めている間、最終の Weight は 0 へフェードする（UE のカメラがそのまま映る。
	 * Sequencer の Camera Cut は代わりに外部の ViewTarget を使う）。弱参照の止め元のオブジェクトで管理し、破棄された止め元は
	 * 自動で抑制を解除する。同じ止め元で2回呼んでも害は無い。
	 */
	void SuppressOutput(const UObject* Source, float BlendTime);
	bool ReleaseOutputSuppression(const UObject* Source, float BlendTime);
	bool IsOutputSuppressed() const { return SuppressionSources.Num() > 0; }

	/** 現在の抑制要求の数（Source ごとに 1 つ。同じ Source の重複は数えない）。 */
	int32 GetNumOutputSuppressions() const { return SuppressionSources.Num(); }

	/**
	 * 1つ以上の止め元が持っている間、このプレイヤーのカメラの補助（Orbital Follow の Movement Assistance）を止める。手動の
	 * カメラの入力には影響しない。止め元の規則は SuppressOutput と同じ: 弱参照（破棄された止め元は解除する）、止め元は1回だけ数える、
	 * プレイヤーのカメラが新しい World へ移ると別の World の止め元は外す。最後の止め元が解除されると、補助はその待ち時間
	 * （Recenter Delay、Required Movement Duration）から再開する。
	 */
	void SuppressAssistance(const UObject* Source);
	bool ReleaseAssistanceSuppression(const UObject* Source);
	bool IsAssistanceSuppressed() const { return AssistanceSuppressionSources.Num() > 0; }
	int32 GetNumAssistanceSuppressions() const { return AssistanceSuppressionSources.Num(); }

	/**
	 * 画面を ACF 以外が握っているか（出力抑制中、または直前の評価が出力バイパス）。
	 * Camera Sequence の Interrupt Policy はこれを「割り込み」として扱う。
	 */
	bool IsViewOwnedExternally() const { return IsOutputSuppressed() || LastResult.bOutputBypassed; }

	/**
	 * 外部カメラ（Sequencer の最終姿勢など）から、いま有効な ACF カメラへブレンドして戻る。
	 * 次の Evaluate で「FromPose のスナップショット → 有効な要求」の遷移を開始する。要求の優先度・Rig の状態は
	 * 変えない（ゲームプレイカメラを破棄しない）。要求が 1 つも無い、または Blend が Cut なら false。
	 * PCM が ViewTarget Blend で戻している間は呼ばないこと（二重ブレンドになる）。
	 */
	bool BlendFromPose(const FACFCameraPose& FromPose, const FACFCameraBlendSettings& Blend);

	/** すべての要求の Orbital Follow Node の向きを設定する（Sequencer 復帰時に ControlRotation と揃える用途）。 */
	int32 SetAllOrbitRotations(const FRotator& Rotation, bool bInstant);

	/** 最後に評価したフレーム（GFrameCounter）。未評価なら MAX_uint64。 */
	uint64 GetLastEvaluatedFrame() const { return LastEvaluatedFrame; }

	/**
	 * Engine に依存しないカメラの入力（X = Yaw、Y = Pitch、入力の単位。感度はノードが掛ける）。
	 * AddCameraInput は差分をためる（マウス）。SetCameraInputRate は1秒あたりの速さを持ち（スティック）、DeltaTime を掛けて使う。
	 * どちらも時間の進む次の評価でだけ使うので、1フレームに PCM が何回呼んでも入力を2回適用することはない。速さは毎フレーム設定する。
	 */
	void AddCameraInput(const FVector2D& Delta);
	void SetCameraInputRate(const FVector2D& Rate);

	/** カメラのエフェクト（FACFCameraEffectStack を参照）。要求のブレンドの後で ACF のカメラに適用する。 */
	FACFCameraEffectHandle PlayEffect(const UACFCameraEffectPreset* Preset, const FACFCameraEffectParams& Params) { return Effects.Play(Preset, Params); }
	bool StopEffect(FACFCameraEffectHandle Handle, bool bImmediate) { return Effects.Stop(Handle, bImmediate); }
	void StopAllEffects(bool bImmediate) { Effects.StopAll(bImmediate); }
	bool IsEffectActive(FACFCameraEffectHandle Handle) const { return Effects.IsActive(Handle); }
	int32 GetNumActiveEffects() const { return Effects.Num(); }
	void GetActiveEffects(TArray<FACFCameraEffectInfo>& Out) const { Effects.GetInfos(Out); }

	/** ゲームプレイが決めた戦闘の状況（Combat Camera ノードが読む）。Director ごと = ローカルプレイヤーごと。 */
	void SetCombatState(const FACFCameraCombatState& State) { CombatState = State; }
	const FACFCameraCombatState& GetCombatState() const { return CombatState; }

	/** 全ての Rig の補間の履歴を捨てる（次のフレームは一気に合わせる）。bCutBlend なら進行中のブレンドも終える。 */
	void NotifyTeleport(bool bCutBlend);

	/**
	 * （読み取り専用）この Director で NotifyTeleport が呼ばれた回数。Director の外のシステム（カメラゾーンのサブシステム）が
	 * フレームの間で比べ、ゲームがプレイヤーをテレポートさせたことを知るのに使う。他は何もこれに依存しない。
	 */
	uint32 GetNumTeleportNotifications() const { return NumTeleportNotifications; }

	/** 要求の Orbital Follow ノードの軌道の回転（ワールド）を設定する。そのノードが無ければ false。 */
	bool SetOrbitRotation(FACFCameraRequestHandle Handle, const FRotator& Rotation, bool bInstant);

	// --- 実行時の調整（ACFCameraTuning.h、README の調整の章） ------------------------------------------------------
	// Handle = このプレイヤーの生きている要求。無効なハンドルは有効な要求を意味する。調整中の要求は、プリセットの一時的なコピーを
	// 評価する。共有の Asset には書き込まない。Development ビルドのみ（それ以外は NotAvailable）。

	/** 要求にプリセットの自分専用のコピー（ノードも含む）を持たせ、Rig をそれに切り替える。Rig の状態は保つ。 */
	EACFCameraTuningResult StartTuning(FACFCameraRequestHandle Handle);
	/** 要求を共有のプリセットに戻し（Rig の状態は保つ）、コピーを捨てる。 */
	EACFCameraTuningResult StopTuning(FACFCameraRequestHandle Handle);
	void StopAllTuning();
	/** 今の値（調整中ならコピー、それ以外は共有のプリセット）と Asset の値。 */
	EACFCameraTuningResult GetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, int32 NodeIndex, FACFCameraTuningValue& Out);
	/** コピーに書く（StartTuning が必要）。無効な値は拒否し、何も変えない。 */
	EACFCameraTuningResult SetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, const FVector& Value, int32 NodeIndex = INDEX_NONE);
	EACFCameraTuningResult ResetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, int32 NodeIndex = INDEX_NONE);
	EACFCameraTuningResult ResetAllTuningValues(FACFCameraRequestHandle Handle);
	FACFCameraTuningStatus GetTuningStatus(FACFCameraRequestHandle Handle);
	/** 要求が今評価しているプリセット（調整中ならその調整用のコピー）。そのような要求が無ければ null。 */
	const UACFCameraPreset* GetRequestPreset(FACFCameraRequestHandle Handle);
	int32 GetNumTunedRequests() const { return TuningSessions.Num(); }
	/** （ツール用・読み取り専用）このプレイヤーの生きている要求、要求のノード、パラメータを調整できない理由。 */
	void GetRequestInfos(TArray<FACFCameraRequestInfo>& Out);
	EACFCameraTuningResult GetRequestNodes(FACFCameraRequestHandle Handle, TArray<FACFCameraTuningNodeInfo>& Out);
	FString GetTuningUnavailableReason(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter);

	/** ACF が出力に何か影響している間は true（要求があるか、フェードが進行中）。 */
	bool IsInfluencingOutput() const { return Requests.Num() > 0 || LastResult.RequestWeight > 0.f; }

	/**
	 * ACF のカメラが画面に出ている間、またはしばらく出続ける間は true（要求がある、または最後の要求が UE のカメラへブレンドアウトして
	 * いる）。エフェクトを掛ける ACF のものが何も残っていなければ false。最後の要求をカットで解放した直後も false（LastResult は
	 * まだ前のフレームを示している）。
	 */
	bool CanHostEffects() const
	{
		if (Requests.Num() > 0)
		{
			return true;
		}
		if (LastResult.RequestWeight <= 0.f)
		{
			return false;
		}
		if (ActiveHandle.IsValid())
		{
			// 前回の評価の後で解放された: Blend Out は次の評価から始まる。
			return !(bHasPendingReturnBlend ? PendingReturnBlend : PendingBlendOut).IsCut();
		}
		return Transition.bActive; // 今 UE のカメラへブレンドアウトしている
	}

	/**
	 * パイプラインの2〜6段目を実行する（時間はここでだけ進む）。Context.FrameNumber ごとに最大1回だけ評価する: 同じフレームの
	 * 2回目以降の呼び出しはキャッシュした結果を返すので、PCM が今の ViewTarget と次の ViewTarget の両方を評価しても、Damping や
	 * ブレンドを2回進めることはない。
	 * 例外: キャッシュした評価の DeltaTime が 0（例: APlayerCameraManager::InitializeFor）で、同じフレームの後の呼び出しに実際の時間が
	 * あれば、評価し直す。ノードは差分 0 では進まないので、時間はやはりちょうど1回だけ進む。
	 * 結果を UE のカメラと合わせるのは、出力の処理の仕事（呼び出しごと）。
	 */
	const FACFCameraEvaluationResult& Evaluate(const FACFCameraEvaluationContext& InContext);

	const FACFCameraEvaluationResult& GetLastResult() const { return LastResult; }

	/** 画面を握っているカメラの Collision の制約（Collision ノードが無ければ無効）。 */
	const FACFCameraOutputConstraint& GetOutputConstraint() const { return OutputConstraint; }

	/** 最後の評価で、Collision ノードの Constraint Solver がしたこと（動かなかったら空）。 */
	const FACFCameraSolverReport& GetLastSolverReport() const { return LastSolverReport; }

	/** 最後の Evaluate で行った Rig の評価の回数（テスト・デバッグ用）。 */
	int32 GetLastRigEvaluationCount() const { return LastRigEvaluationCount; }

#if !UE_BUILD_SHIPPING
	/** 最後の評価で、画面を握っているカメラのノードが公開したデバッグのデータ。 */
	const FACFCameraRigDebug& GetLastDebug() const { return LastDebug; }
#endif

#if ACF_WITH_PROFILER
	/**
	 * このプレイヤーの Profiler。ACF.Profile が 1 の間、または強制されている間（テスト、ツール）記録する。
	 * 記録しても評価の結果は変わらない。
	 */
	FACFCameraProfiler& GetProfiler() { return Profiler; }
	const FACFCameraProfiler& GetProfiler() const { return Profiler; }
	void SetProfilerForced(bool bForced) { bProfilerForced = bForced; }
#endif

	// --- 健全性 ---------------------------------------------------------------------------------------

	/** 見つけて、このプレイヤーのカメラの状態と出力に入れなかった無効な値。 */
	FACFCameraHealthDiagnostics GetHealthDiagnostics() const { return Health.GetDiagnostics(); }
	FACFCameraHealth& GetHealth() { return Health; }

	/**
	 * 最後の正常な姿勢（最終の姿勢が無効なときの代わり）を忘れる。カメラの状況が変わったときに呼ぶ（サブシステム: 出力の
	 * ViewTarget が変わった）。World や PlayerController が変わったときは、Director も自分で忘れる。
	 */
	void InvalidateLastGoodPose() { bHasLastGoodPose = false; bHasLastGoodUpstream = false; }

	/** 今のカメラの状況で、最後の正常な姿勢がある間は true（テスト・デバッグ用）。 */
	bool HasLastGoodPose() const { return bHasLastGoodPose; }

private:
	/** このフレームの評価の状況を有効なものにする（経過時間、上流の姿勢、Control Rotation）。 */
	void SanitizeContext(FACFCameraEvaluationContext& Context);
	/** Pose の無効な成分を代わりの値（この状況の最後の正常なもの、無ければ UE のカメラ）で置き換える。代わりが無ければ false。 */
	bool RepairPose(FACFCameraPose& Pose, const FACFCameraEvaluationContext& Context, const TCHAR* Stage);
	bool IsSameCameraContext(const FACFCameraEvaluationContext& Context) const;

	/** このプレイヤーで見つけた無効な値の数。 */
	FACFCameraHealth Health;
	/** この状況での最後の正常な最終の姿勢。 */
	FACFCameraPose LastGoodPose;
	/** LastGoodPose があるか。 */
	bool bHasLastGoodPose = false;
	/** 最後の正常な上流（UE のカメラ）の姿勢。 */
	FACFCameraPose LastGoodUpstream;
	/** LastGoodUpstream があるか。 */
	bool bHasLastGoodUpstream = false;
	/** 最後の正常な Control Rotation。 */
	FRotator LastGoodControlRotation = FRotator::ZeroRotator;
	/** LastGoodControlRotation があるか。 */
	bool bHasLastGoodControlRotation = false;
	/** このフレームの UE のカメラが無効で、代わりも無い: 評価はするが、結果は出力も記憶もしない。 */
	bool bUpstreamUnusable = false;
	/** 最後の評価の World。それが変わったら、まだ動いているエフェクトを止める。 */
	TWeakObjectPtr<const UWorld> EffectsWorld;
	/** EffectsWorld が設定されているか。 */
	bool bHasEffectsWorld = false;
	/** 最後の正常な姿勢を記録した World（変わったら忘れる）。 */
	TWeakObjectPtr<const UWorld> LastGoodWorld;
	/** 最後の正常な姿勢を記録した PlayerController（変わったら忘れる）。 */
	TWeakObjectPtr<const APlayerController> LastGoodController;
	/** 進行中の要求の間のトランジション。 */
	struct FTransition
	{
		/** スナップショットの元の姿勢。 */
		FACFCameraPose FromPose;
		/** 生きている元（割り込まれた要求か、解放された要求）。無効なら FromPose を使う。 */
		FACFCameraRequestHandle LiveSource;
		/** ブレンドの元の ACF の Weight。 */
		float FromWeight = 0.f;
		/** ブレンドの先の ACF の Weight。 */
		float ToWeight = 0.f;
		/** ブレンドの経過秒数。 */
		float Elapsed = 0.f;
		/** 姿勢をブレンドするか（false なら Weight だけをブレンドする）。 */
		bool bBlendPose = false;
		/** トランジション中か。 */
		bool bActive = false;
	};

	/** 出力の抑制のフェード。 */
	struct FFade
	{
		/** フェードの元の値。 */
		float From = 1.f;
		/** フェードの先の値。 */
		float To = 1.f;
		/** フェードの長さ（秒）。 */
		float Duration = 0.f;
		/** フェードの経過秒数。 */
		float Elapsed = 0.f;
		/** フェードの今の値（1 = 抑制していない）。 */
		float Value = 1.f;
	};

	/** Instigator を失った、または bReleaseWhenLookAtTargetLost で注視の対象を失った要求を外す。破棄されたグループのメンバーも外す。 */
	void PruneLostInstigators();
	void PruneLostSuppressionSources();
	int32 FindBestRequestIndex() const;
	int32 FindRequestIndex(FACFCameraRequestHandle Handle) const;
	FACFCameraRequestEntry* FindLiveEntry(FACFCameraRequestHandle Handle);
	void RetireActiveEntry(int32 Index, const FACFCameraBlendSettings* BlendOutOverride);
	void BeginTransition(int32 NewActiveIndex, const FACFCameraEvaluationContext& Context);
	float AdvanceTransition(float DeltaTime);
	void EndTransition();
	FACFCameraPose EvaluateEntry(FACFCameraRequestEntry& Entry, const FACFCameraEvaluationContext& Context, FACFCameraRigScratch& OutScratch, bool bInControl);
	void StartSuppressionFade(float BlendTime);
	FACFCameraRequestHandle ResolveTuningHandle(FACFCameraRequestHandle Handle) const { return Handle.IsValid() ? Handle : ActiveHandle; }
	FACFCameraTuningSession* FindTuningSession(FACFCameraRequestHandle Handle);
	/** セッションがある間、評価ごとに1回: 終わった要求のセッションを捨て、World が変わったら全て終える。 */
	void UpdateTuningSessions(const UWorld* World);
	float AdvanceSuppressionFade(float DeltaTime);

	/** 生きている要求。 */
	UPROPERTY()
	TArray<FACFCameraRequestEntry> Requests;

	/**
	 * 進行中のブレンドの生きている元である間だけ残す、解放された要求（ふつうは0か1つ）。ブレンドが終わるまで Rig の状態は
	 * 更新され続ける。
	 */
	UPROPERTY()
	TArray<FACFCameraRequestEntry> RetiredRequests;

	/** プリセットの調整用のコピーで評価している要求（コピーを持つ）。 */
	UPROPERTY()
	TArray<FACFCameraTuningSession> TuningSessions;

	/** カメラのエフェクト。 */
	UPROPERTY()
	FACFCameraEffectStack Effects;

	/** このプレイヤーのカメラのシーケンス。Evaluate のフレームのガードの中で、有効な要求を選ぶ前に進める。 */
	UPROPERTY()
	FACFCameraSequencePlayer Sequences;

	/** エフェクト・Collision の前の、最後の評価のブレンド後の姿勢（スナップショットの元、保つ姿勢）。 */
	FACFCameraPose LastBlendedPose;

	/** 進行中のトランジションのブレンド（独自の Curve を参照し続けるよう UPROPERTY にする）。 */
	UPROPERTY()
	FACFCameraBlendSettings TransitionBlend;

	/** 一番最近外した有効な要求の Blend Out（画面が UE に戻るときに使う）。 */
	UPROPERTY()
	FACFCameraBlendSettings PendingBlendOut;

	/** RemoveRequest(..., bOverrideAnyReturn) による、どのカメラが引き継いでも使う次のトランジションのブレンド。 */
	UPROPERTY()
	FACFCameraBlendSettings PendingReturnBlend;
	/** PendingReturnBlend が予約されているか。 */
	bool bHasPendingReturnBlend = false;

	/** BlendFromPose の予約（次の Evaluate で消費）。 */
	UPROPERTY()
	FACFCameraBlendSettings PendingEntryBlend;
	/** BlendFromPose の元の姿勢（次の Evaluate で消費）。 */
	FACFCameraPose PendingEntryPose;
	/** BlendFromPose が予約されているか。 */
	bool bHasPendingEntryBlend = false;

	/** 最後の評価の結果（同じフレームの2回目以降の呼び出しはこれを返す）。 */
	UPROPERTY()
	FACFCameraEvaluationResult LastResult;

	/** 出力の抑制の止め元。 */
	FACFCameraSourceSet SuppressionSources;
	/** カメラの補助の抑制（Suppress Camera Assistance）の止め元。 */
	FACFCameraSourceSet AssistanceSuppressionSources;
	/** 次の抑制の変化で使うフェードの秒数。 */
	float PendingSuppressionBlendTime = 0.f;
	/** 抑制の止め元が変わり、フェードの目標を決め直す必要があるか。 */
	bool bSuppressionDirty = false;

	/** 進行中の要求の間のトランジション。 */
	FTransition Transition;
	/** 出力の抑制のフェード。 */
	FFade SuppressionFade;
	/** 今画面を握っている要求。 */
	FACFCameraRequestHandle ActiveHandle;
	/** 次に要求に振る追加の順番。 */
	uint64 NextSequence = 0;
	/** 最後に評価した Engine のフレーム（MAX_uint64 なら未評価）。 */
	uint64 LastEvaluatedFrame = MAX_uint64;

	/** NotifyTeleport が呼ばれた回数（GetNumTeleportNotifications）。 */
	uint32 NumTeleportNotifications = 0;
	/** 最後の評価の経過時間（秒）。 */
	float LastEvaluatedDeltaTime = 0.f;
	/** 最後の Evaluate で行った Rig の評価の回数。 */
	int32 LastRigEvaluationCount = 0;
	/** 画面を握っているカメラの位置の制約。 */
	FACFCameraOutputConstraint OutputConstraint;
	/** ゲームプレイが設定した戦闘の状況。 */
	UPROPERTY()
	FACFCameraCombatState CombatState;
	/** 最後の評価の Constraint Solver の報告。 */
	FACFCameraSolverReport LastSolverReport;
	/** 次の評価で使う、ためたカメラの入力の差分。 */
	FVector2D PendingInputDelta = FVector2D::ZeroVector;
	/** SetCameraInputRate で設定したカメラの入力の速さ（1秒あたり）。 */
	FVector2D InputRate = FVector2D::ZeroVector;
#if !UE_BUILD_SHIPPING
	/** 最後の評価のノードのデバッグのデータ。 */
	FACFCameraRigDebug LastDebug;
#endif
#if ACF_WITH_PROFILER
	/** コンソール変数（または強制の状態）に合わせて記録を開始・停止する。Profiler のスコープの外で呼ぶ。 */
	void SyncProfiler();
	/** このプレイヤーの Profiler。 */
	FACFCameraProfiler Profiler;
	/** ツール・テストが記録を強制しているか。 */
	bool bProfilerForced = false;
#endif
};
