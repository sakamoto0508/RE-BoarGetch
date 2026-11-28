#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "ACFCameraTypes.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "ACFCameraSequence.h"
#include "ACFCameraSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FACFCameraSequenceEventSignature, const FACFCameraSequenceEvent&, Event);

class AActor;
class APlayerCameraManager;
class APlayerController;
class UACFCameraDirector;
class UACFCameraOutputModifier;
class UACFCameraModifierBase;
class UACFCameraPreset;
class UACFCameraEffectPreset;
class UCameraShakeBase;
struct FMinimalViewInfo;

/**
 * Action Camera Framework の、ローカルプレイヤーごとの入口。
 *
 * 寿命は ULocalPlayer に従う（マップの移動をまたいで生きる）。Director（カメラの要求とブレンドの状態）を持ち、そのときこの
 * プレイヤーを担当している PlayerCameraManager に出力の Modifier を付けておく。最初の要求までは何も付けないので、ACF を
 * 使わないプロジェクトのカメラのパイプラインは変わらない。
 *
 * Blueprint: 「Get ACF Camera Subsystem」（UACFCameraBlueprintLibrary）か、Engine の Get LocalPlayerSubsystem ノード。
 */
UCLASS()
class ACTIONCAMERAFRAMEWORK_API UACFCameraSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	//~ USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ ULocalPlayerSubsystem
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	/**
	 * カメラの要求を積む。Preset が null なら無効なハンドルを返す。
	 * ハンドルを持っておき、終わったら ReleaseCamera に渡す。Params.Instigator を設定すると、そのオブジェクトが消えたときに
	 * 要求が自動で解放される。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	FACFCameraRequestHandle RequestCamera(UACFCameraPreset* Preset, const FACFCameraRequestParams& Params);

	/** RequestCamera で作った要求を解放し、ハンドルを無効にする。2回呼んでも安全。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	bool ReleaseCamera(UPARAM(ref) FACFCameraRequestHandle& Handle);

	/** ReleaseCamera と同じだが、画面が UE のカメラに戻るときのブレンドを明示する。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	bool ReleaseCameraWithBlend(UPARAM(ref) FACFCameraRequestHandle& Handle, const FACFCameraBlendSettings& BlendOut);

	/** 全ての要求を捨てる（例: レベルのリセット時）。bImmediate なら、カットで UE のカメラに戻る。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	void ReleaseAllCameras(bool bImmediate = false);

	/** 要求が存在する間は true（より優先度の高い要求のために有効ではないこともある）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	bool IsCameraRequestAlive(FACFCameraRequestHandle Handle) const;

	/** この要求が今画面を握っていれば true。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	bool IsActiveCamera(FACFCameraRequestHandle Handle) const;

	/** 最新の評価の結果（UI・デバッグ用）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	FACFCameraEvaluationResult GetLastEvaluationResult() const;

	/** 既存の要求の追従・注視の対象を変える（例: Lock-On の切り替え）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	bool SetCameraTargets(FACFCameraRequestHandle Handle, const FACFCameraTarget& FollowTarget, const FACFCameraTarget& LookAtTarget);

	// --- Lock-On・対象グループ（カメラ側だけ。対象を選んだり切り替えたりするのはゲームプレイ） --------------

	/**
	 * Lock-On の要求のロックしている対象（その Look At Target）を変える。Follow Target は保つ。
	 * Lock-On ノードは新しい対象へなめらかに向きを変える。空の対象は「何もロックしていない」（プレイヤーの後ろ）を意味する。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Lock-On", meta = (DisplayName = "Set ACF Camera Lock-On Target"))
	bool SetCameraLockOnTarget(FACFCameraRequestHandle Handle, const FACFCameraTarget& LockTarget);

	/** 上と同じものを Actor で指定する（null ならロックを外す）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Lock-On", meta = (DisplayName = "Set ACF Camera Lock-On Actor"))
	bool SetCameraLockOnActor(FACFCameraRequestHandle Handle, AActor* LockTarget);

	/** 要求の対象グループにメンバーを追加する。既にいれば Weight / Radius / Offset を更新する。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Target Group", meta = (DisplayName = "Add ACF Camera Group Member"))
	bool AddCameraGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTargetGroupMember& Member);

	/** 要求の対象グループに Actor を追加する（または更新する）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Target Group", meta = (DisplayName = "Add ACF Camera Group Actor"))
	bool AddCameraGroupActor(FACFCameraRequestHandle Handle, AActor* Actor, float Weight = 1.f, float Radius = 60.f);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Target Group", meta = (DisplayName = "Remove ACF Camera Group Member"))
	bool RemoveCameraGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTarget& Target);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Target Group", meta = (DisplayName = "Remove ACF Camera Group Actor"))
	bool RemoveCameraGroupActor(FACFCameraRequestHandle Handle, AActor* Actor);

	/** 全てのメンバーを置き換える（空の配列ならグループを空にする）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Target Group", meta = (DisplayName = "Set ACF Camera Group Members"))
	bool SetCameraGroupMembers(FACFCameraRequestHandle Handle, const TArray<FACFCameraTargetGroupMember>& Members);

	/** 今のメンバー（破棄されたものは既に外れている）。分からないハンドルなら空。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Target Group", meta = (DisplayName = "Get ACF Camera Group Members"))
	TArray<FACFCameraTargetGroupMember> GetCameraGroupMembers(FACFCameraRequestHandle Handle) const;

	// --- 戦闘のカメラ・制約（戦闘の状態はゲームが決める。ACF はそれに反応するだけ） --------------

	/** このプレイヤーのカメラの全ての Combat Camera ノードに渡す戦闘の状態。変化はノードがブレンドする。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Combat", meta = (DisplayName = "Set ACF Camera Combat State"))
	void SetCombatState(const FACFCameraCombatState& State);

	/** 便利関数: Intensity で戦闘中にする。距離の規則に使う敵も任意で渡せる。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Combat", meta = (DisplayName = "Enter ACF Camera Combat"))
	void EnterCombat(float Intensity = 1.f, AActor* FocusEnemy = nullptr);

	/** 便利関数: 戦闘を終える（プロファイルはノードの Exit Time でフェードアウトする）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Combat", meta = (DisplayName = "Exit ACF Camera Combat"))
	void ExitCombat();

	UFUNCTION(BlueprintPure, Category = "Action Camera|Combat", meta = (DisplayName = "Get ACF Camera Combat State"))
	FACFCameraCombatState GetCombatState() const;

	/** 要求1つの Collision ノードの Deoccluder をオン・オフする（プリセットで有効になっている必要がある）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Constraints", meta = (DisplayName = "Set ACF Camera Deoccluder Enabled"))
	bool SetCameraDeoccluderEnabled(FACFCameraRequestHandle Handle, bool bEnabled);

	// --- フィニッシャー・演出のカメラのシーケンス（ACF はモンタージュを再生しない。再生はゲームが動かす） ----------

	/**
	 * カメラのシーケンスを再生する（ショットは再生が持つ普通のカメラの要求）。最初のショットは次のカメラ更新（ふつうは同じフレーム）
	 * で始まる。動かしたり終えたりするためにハンドルを持っておく。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Play ACF Camera Sequence"))
	FACFCameraSequenceHandle PlayCameraSequence(UACFCameraSequence* Sequence, const FACFCameraSequenceParams& Params);

	/** フィニッシャー: Attacker / Target で Sequence を再生する（このプレイヤーの他の再生は置き換える）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Start ACF Finisher Camera"))
	FACFCameraSequenceHandle StartFinisherCamera(UACFCameraSequence* Sequence, AActor* Attacker, AActor* Target, float PlayRate = 1.f);

	/**
	 * 専用のプリセット1つのフィニッシャー（Priority で要求する）。Duration 0 なら Finish / Cancel（Anim Notify かゲームプレイ）まで、
	 * それ以外はシーケンスの時間で Duration 秒たったら自分で終わる。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Start ACF Finisher Camera (Preset)"))
	FACFCameraSequenceHandle StartFinisherCameraWithPreset(UACFCameraPreset* Preset, AActor* Attacker, AActor* Target, float Duration,
		FACFCameraBlendSettings BlendIn, FACFCameraBlendSettings ReturnBlend, int32 Priority = 1000);

	/** 今のショットを終えて次のショットを始める（次のカメラ更新で適用する。1フレームに何回呼んでも1回と数える）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Advance ACF Camera Shot"))
	bool AdvanceCameraShot(FACFCameraSequenceHandle Handle);

	/** 名前を指定したショットへ飛ぶ（次のカメラ更新で適用する）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Jump To ACF Camera Shot"))
	bool JumpToCameraShot(FACFCameraSequenceHandle Handle, FName ShotName);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Jump To ACF Camera Shot (Index)"))
	bool JumpToCameraShotIndex(FACFCameraSequenceHandle Handle, int32 ShotIndex);

	/** ショットの時間を止める（例: 攻撃のためている間）。数を数えるので、Hold 1回につき Release を1回呼ぶ。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Hold ACF Camera Shot"))
	bool HoldCameraShot(FACFCameraSequenceHandle Handle);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Release ACF Camera Shot"))
	bool ReleaseCameraShot(FACFCameraSequenceHandle Handle);

	/** 通常の終了: シーケンスの Return Blend で前のカメラに戻る。ハンドルは無効になる。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Finish ACF Camera Sequence"))
	bool FinishCameraSequence(UPARAM(ref) FACFCameraSequenceHandle& Handle);

	/** 中断: Cancel Blend（既定はカット）で戻り、持っているエフェクトはカットする。ハンドルは無効になる。2回呼んでも安全。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Cancel ACF Camera Sequence"))
	bool CancelCameraSequence(UPARAM(ref) FACFCameraSequenceHandle& Handle);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Send ACF Camera Sequence Command"))
	bool SendCameraSequenceCommand(FACFCameraSequenceHandle Handle, EACFCameraSequenceCommand Command, FName ShotName);

	/** このプレイヤーの、攻撃側か対象が Actor である全ての再生に Command を送る（null なら全て）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Send ACF Camera Sequence Command To Actor"))
	int32 SendCameraSequenceCommandToActor(AActor* Actor, EACFCameraSequenceCommand Command, FName ShotName);

	/** シーケンスの時間の倍率（Duration で時間を決めるショットでは、モンタージュの再生速度に合わせる）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Set ACF Camera Sequence Play Rate"))
	bool SetCameraSequencePlayRate(FACFCameraSequenceHandle Handle, float PlayRate);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Sequence", meta = (DisplayName = "Get ACF Camera Sequence State"))
	FACFCameraSequenceState GetCameraSequenceState(FACFCameraSequenceHandle Handle) const;

	UFUNCTION(BlueprintPure, Category = "Action Camera|Sequence", meta = (DisplayName = "Is ACF Camera Sequence Playing"))
	bool IsCameraSequencePlaying(FACFCameraSequenceHandle Handle) const;

	/**
	 * ショットの開始・終了と、再生の終了（README「イベントの配信」の章）。イベントは起きた順に1つずつ、それぞれ1回送る:
	 *  - カメラの評価が起こしたもの（ショットが時間で終わり、次が始まる）: そのフレームのカメラ更新の後（OnWorldPostActorTick）に
	 *    送る。PlayerCameraManager の更新の中では送らない。
	 *  - ゲームプレイのコードの呼び出し（Play / Finish / Cancel / コマンド）が起こしたもの: その呼び出しが戻る前に送る
	 *    （まだ待っているイベントがあれば、その後で）。
	 * ハンドラは ACF のどの関数を呼んでもよい。その呼び出しが起こしたイベントは今のものの後ろに並び、同じ配信で送る（入れ子の
	 * Broadcast はしない）。1回の配信で最大 1024 件で、残りは次の安全な時点で送る。サブシステムが Deinitialize された後は何も
	 * 送らない（待っているイベントは捨てる）。
	 */
	UPROPERTY(BlueprintAssignable, Category = "Action Camera|Sequence")
	FACFCameraSequenceEventSignature OnCameraSequenceEvent;

	/**
	 * 出力の権限: 抑制している間、ACF は評価を続けるが、出力の Weight が 0 へフェードし、別のシステム（デバッグ用のカメラ、ゲームの
	 * カットシーンの仕組みなど）が視点を持つ。Source（弱参照）で管理する: 止め元を破棄すると解除され、複数の止め元は積み重なり、
	 * 最後の止め元が解除されると出力が戻る。
	 * Level Sequencer の Camera Cut はこれを使わない: Sequencer のモジュールは、カットのカメラを外部の ViewTarget として登録する
	 * （AddExternalViewTarget / SetExternalViewTargets）。そのため、PCM の ViewTarget のブレンドが唯一のブレンドのまま保たれる。
	 * 出力を抑制するのは bSuppressOutputWhilePlaying のシーケンスだけ（README の Sequencer の章）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Authority", meta = (DefaultToSelf = "Source"))
	void SuppressOutput(UObject* Source, float BlendTime = 0.f);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Authority", meta = (DefaultToSelf = "Source"))
	bool ReleaseOutputSuppression(UObject* Source, float BlendTime = 0.f);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Authority")
	bool IsOutputSuppressed() const;

	/** 現在の出力抑制要求の数（Source ごとに 1 つ）。0 になったときにだけ出力が戻る。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Authority", meta = (DisplayName = "Get Num ACF Output Suppressions"))
	int32 GetNumOutputSuppressions() const;

	/**
	 * 持っている間、このプレイヤーのカメラの補助（Orbital Follow の Movement Assistance）を止める（README のカメラ補助の章）。例: 照準中、
	 * メニュー、スクリプトの場面。手動のカメラの入力は効き続ける。Suppress Output と同じく Source で管理する: 止め元は1回だけ数え、
	 * 破棄すると解除され、複数の止め元は積み重なる。カメラが新しい World へ移ると、別の World の止め元は外す。最後の解除の後、
	 * 補助は待ち時間を経てから再び始まる。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Assistance", meta = (DefaultToSelf = "Source", DisplayName = "Suppress ACF Camera Assistance"))
	void SuppressCameraAssistance(UObject* Source);

	/** Source が補助を止めていなければ false。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Assistance", meta = (DefaultToSelf = "Source", DisplayName = "Release ACF Camera Assistance Suppression"))
	bool ReleaseCameraAssistanceSuppression(UObject* Source);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Assistance", meta = (DisplayName = "Is ACF Camera Assistance Suppressed"))
	bool IsCameraAssistanceSuppressed() const;

	/**
	 * 現在の ViewTarget が Camera Modifier を通さないため、ACF の結果が画面に出ていないか
	 * （Sequencer の Camera Cut が Camera Actor を映している間など）。この間も ACF は裏で評価を続ける。
	 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Authority", meta = (DisplayName = "Is ACF Output Bypassed"))
	bool IsOutputBypassed() const;

	/**
	 * 外部カメラの姿勢（Sequencer の最終フレームなど）から、いま有効な ACF カメラへ Blend で戻る。
	 * 要求や Rig の状態は変えない。要求が無い / Blend が Cut のときは何もせず false。
	 * PCM が ViewTarget Blend で戻している最中には呼ばないこと（二重ブレンドになる）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Authority", meta = (DisplayName = "Blend ACF Camera From Pose"))
	bool BlendFromPose(const FACFCameraPose& FromPose, const FACFCameraBlendSettings& Blend);

	/**
	 * 条件を確かめ、理由を報告する BlendFromPose（Blueprint: Blend ACF Camera From Pose For Player）。Director の同じ戻りブレンドに
	 * 任せるので、新しく補間したり保存したりするものは無い。PCM が ViewTarget をブレンドしているとき（Sequencer との連携が使う規則:
	 * 2つのブレンドを同時にしない）、外部の ViewTarget が画面に出ているとき、PCM か ACF のカメラの要求が無いとき、姿勢・ブレンドの
	 * 時間が無効なときは拒否する（何もしない）。戻りブレンド中にもう一度呼ぶと、新しい姿勢からやり直す。
	 */
	EACFCameraReturnBlendResult TryBlendFromPose(const FACFCameraPose& FromPose, float BlendTime, EACFCameraBlendCurve Curve = EACFCameraBlendCurve::EaseInOut);

	/** 最後に描画されたもの（PCM のカメラのキャッシュ）からの TryBlendFromPose。ゲームプレイの ViewTarget へカットで戻すフレームで呼ぶ。 */
	EACFCameraReturnBlendResult TryBlendFromCurrentView(float BlendTime, EACFCameraBlendCurve Curve = EACFCameraBlendCurve::EaseInOut);

	/**
	 * 要求を解放する。それが画面のカメラなら、どのカメラが引き継いでも（下の要求でも UE のカメラでも）ReturnBlend を使う。
	 * Release Camera With Blend は、UE のカメラへ戻るときだけそのブレンドを使う。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera", meta = (DisplayName = "Release ACF Camera With Return Blend"))
	bool ReleaseCameraWithReturnBlend(UPARAM(ref) FACFCameraRequestHandle& Handle, const FACFCameraBlendSettings& ReturnBlend);

	/** すべての要求の Orbital Follow の向きを設定する（Input Source = Camera Input の Preset を外部カメラの向きに揃える）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera", meta = (DisplayName = "Set All ACF Orbit Rotations"))
	int32 SetAllOrbitRotations(FRotator Rotation, bool bInstant = true);

	/**
	 * Director の評価の直前に、ローカルプレイヤー（Subsystem）ごとに 1 フレーム 1 回呼ばれる（Modifier 経由でも裏評価でも）。
	 * 外部の所有権管理（ActionCameraFrameworkSequencer モジュール）が、カメラ更新と同じフレームで状態を確定するために使う。
	 * ハンドラの中で SuppressOutput / BlendFromPose などを呼んでよい。
	 */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPreEvaluate, UACFCameraSubsystem& /*Subsystem*/, float /*DeltaTime*/);
	/** Director の評価の直前に、ローカルプレイヤーごとに1フレーム1回呼ばれる通知（上の説明を参照）。 */
	static FOnPreEvaluate OnPreEvaluate;

	// --- 外部 ViewTarget（ACF を乗せないカメラ）-----------------------------------------------------------------
	//
	// UE 5.8 の PCM は、ViewTarget が Camera Actor でも Camera Modifier を適用する。そのままだと Sequencer や
	// ゲーム独自のカットシーンカメラの上に ACF が乗ってしまうので、「この Actor が ViewTarget の間は ACF を出力しない」
	// という登録を持つ。判定は ViewTarget 単位: PCM の ViewTarget Blend 中は、ゲームプレイ側の ViewTarget には
	// ACF が 100%、外部 ViewTarget には 0% で乗り、両者を混ぜるのは PCM のブレンドだけになる（ACF の Weight は動かない
	// = 二重ブレンドにならない）。外部 ViewTarget だけが映っている間、ACF は裏で評価を続ける（Is ACF Output Bypassed）。

	/** ViewTarget を「ACF を乗せないカメラ」として登録する。Source（登録者）か ViewTarget が破棄されると自動で無効になる。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Authority", meta = (DisplayName = "Add ACF External View Target", DefaultToSelf = "Source"))
	void AddExternalViewTarget(AActor* ViewTarget, UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Authority", meta = (DisplayName = "Remove ACF External View Target", DefaultToSelf = "Source"))
	void RemoveExternalViewTarget(AActor* ViewTarget, UObject* Source);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Authority", meta = (DisplayName = "Is ACF External View Target"))
	bool IsExternalViewTarget(const AActor* ViewTarget) const;

	/** Source が登録している外部 ViewTarget を Targets で置き換える（空でクリア）。 */
	void SetExternalViewTargets(const UObject* Source, TConstArrayView<AActor*> Targets);

	/**
	 * ViewTarget が分かっている呼び出し元用。OnPreEvaluate を（1 フレーム 1 回）発行してから、この ViewTarget に ACF を
	 * 出力してよいかを返す（外部 ViewTarget なら false）。null は「外部ではない」として扱う。
	 * Output Modifier は BeginOutputForModifierPass を使う。
	 */
	bool BeginOutputForViewTarget(AActor* ViewTarget, float DeltaTime);

	// --- PlayerCameraManager の互換性 -------------------------------------------------------------
	//
	// ACF は Camera Modifier として PCM に乗るので、Modifier の呼び出しが「どの ViewTarget の POV か」を知る必要がある
	// （外部 ViewTarget に書かないため）。判定の順序:
	//   1. PCM が FACFScopedOutputViewTarget で明示した ViewTarget（Explicit）
	//   2. POV が ViewTarget.POV / PendingViewTarget.POV そのもの（標準 PCM。POVAddress）
	//   3. POV がコピーで、PCM の ViewTarget が 1 つだけ（PendingViewTarget なし）: その ViewTarget（SingleViewTarget）
	//   4. POV がコピーで ViewTarget Blend 中: 両方が外部 / 両方が外部でないなら、どちらの呼び出しでも結論は同じ（SameDecision）
	//   5. それ以外（外部とゲームプレイの間のブレンドで POV がコピー）: 判定できない。外部カメラを上書きしないよう
	//      ACF はその呼び出しに書かない（Unresolved）。PCM ごとに 1 回だけ警告を出す。

	/** Output Modifier が呼び出しごとに最初に呼ぶ。OnPreEvaluate を発行し、ViewTarget を判定して、ACF を書いてよいかを返す。 */
	bool BeginOutputForModifierPass(const APlayerCameraManager* CameraManager, const FMinimalViewInfo& POV, float DeltaTime);

	/** Output Modifier が実際に ACF の姿勢を書き込んだときに呼ぶ（診断用）。 */
	void NoteOutputWritten();

	/** Output Modifier 用: ACF がブレンドする PCM の姿勢が無効だったので、ACF は自分の姿勢を Weight 1 で書いた（健全性の診断）。 */
	void NoteInvalidOutputUpstream();

	/** Collision Guard Modifier 用: この呼び出しの POV に ACF の出力位置の補正をしてよいか（Begin と同じ判定。状態は変えない）。 */
	bool ShouldGuardModifierPass(const APlayerCameraManager* CameraManager, const FMinimalViewInfo& POV) const;

	/** いまの PCM での互換性の診断（判定方法、最後のフレームの呼び出し・書き込み回数、判定できなかった回数）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Authority", meta = (DisplayName = "Get ACF Camera Output Diagnostics"))
	FACFCameraOutputDiagnostics GetOutputDiagnostics() const { return OutputDiagnostics; }

	/** 見つけて、このプレイヤーのカメラの状態と出力に入れなかった無効な値（NaN / Inf / 無効な FOV など）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Debug", meta = (DisplayName = "Get ACF Camera Health Diagnostics"))
	FACFCameraHealthDiagnostics GetHealthDiagnostics() const;

	/** FACFScopedOutputViewTarget が使う。 */
	void PushExplicitOutputViewTarget(const APlayerCameraManager* CameraManager, AActor* ViewTarget);
	void PopExplicitOutputViewTarget();

	/**
	 * ゲームプレイ用のカメラの姿勢（照準・トレース用）: UE のカメラと Collision 後の ACF。UE の Camera Shake と ACF の回転・FOV の
	 * エフェクトは含まない（ACF の位置のエフェクトは含む。FACFCameraEvaluationResult::AimPose を参照）。
	 * ACF はカメラのデータをサーバーに送らない。ゲームプレイの照準は明示的にレプリケートする。
	 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	FACFCameraPose GetAimCameraPose() const;

	/** 実際に描画されているもの（PlayerCameraManager のカメラのキャッシュ。Shake を含む）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	FACFCameraPose GetVisualCameraPose() const;

	/**
	 * Orbital Follow（Input Source = Camera Input）へのカメラの入力。Engine の入力に依存しないので、Enhanced Input・旧来の入力・AI・
	 * UI のどこから呼んでもよい。X = Yaw、Y = Pitch、入力の単位（感度・反転はノードが掛ける）。差分は、次のカメラ更新が1回で
	 * 使うまでたまる。マウスのような差分にはこれを使う。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Input")
	void AddCameraInput(FVector2D YawPitchDelta);

	/** 1秒あたりの入力（ゲームパッドのスティック）。カメラの DeltaTime を掛けて使う。毎フレーム設定する。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Input")
	void SetCameraInputRate(FVector2D YawPitchRate);

	/** 要求の Orbital Follow ノードの軌道の回転（ワールドの Yaw / Pitch）を設定する。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	bool SetOrbitRotation(FACFCameraRequestHandle Handle, FRotator Rotation, bool bInstant = true);

	/**
	 * 対象がテレポートしたことを ACF に伝える（リスポーン、レベルストリーミングでの移動）。Damping・先読みの履歴を全て捨て、
	 * カメラが飛んでいかずにカットするようにする。大きな移動はノードごとにも自動で検出する（Target Motion > Teleport Distance）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera")
	void NotifyTeleport(bool bCutBlend = true);

	// --- カメラのエフェクト（Blueprint の名前には UE の Camera Shake のノードと区別するため "ACF" を付ける） ---------

	/**
	 * このプレイヤーの ACF のカメラにエフェクトのプリセットを再生する。このエフェクトだけを止めるためにハンドルを持っておく。
	 * エフェクトは ACF のカメラの上にだけ存在する。ACF のカメラが無いとき（Can Play ACF Camera Effects が false: カメラの要求も、
	 * まだフェードアウト中の ACF のカメラも無い）はエフェクトを拒否し、返すハンドルは無効（Is Valid (ACF Camera Effect Handle) = false）。
	 * 後のために残すことはしないので、数秒後に突然始まることはない。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Play ACF Camera Effect", AutoCreateRefTerm = "Params"))
	FACFCameraEffectHandle PlayCameraEffect(UACFCameraEffectPreset* Preset, const FACFCameraEffectParams& Params);

	/** エフェクトを再生できる間は true: カメラの要求がある、または ACF のカメラがまだ画面にある（ブレンドアウト中）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Effects", meta = (DisplayName = "Can Play ACF Camera Effects"))
	bool CanPlayCameraEffects() const;

	/** ACF のカメラが無かったために拒否したエフェクトの数（このサブシステムが作られてから）。 */
	int32 GetNumRejectedCameraEffects() const { return NumRejectedEffects; }

	/** エフェクト1つを解放（またはカット）し、ハンドルを無効にする。2回呼んでも安全。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Stop ACF Camera Effect"))
	bool StopCameraEffect(UPARAM(ref) FACFCameraEffectHandle& Handle, bool bImmediate = false);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Stop All ACF Camera Effects"))
	void StopAllCameraEffects(bool bImmediate = false);

	/** ワールドの位置からの爆発・着地・ヒットの衝撃（Preset: Project Settings の既定、無ければ組み込み）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Play ACF Camera Impulse"))
	FACFCameraEffectHandle PlayCameraImpulse(FVector SourceLocation, float Scale = 1.f, UACFCameraEffectPreset* Preset = nullptr);

	/** 攻撃の反動（Preset: Project Settings の既定、無ければ組み込み）。発射ごとに重なる。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Play ACF Camera Recoil"))
	FACFCameraEffectHandle PlayCameraRecoil(float Scale = 1.f, UACFCameraEffectPreset* Preset = nullptr);

	/**
	 * UE の標準の Camera Shake のクラスを ACF を通して再生する（位置は Collision を通し、回転・FOV は Collision の後）。
	 * Shake を PlayerCameraManager でも始めることはしないので、ちょうど1回だけ適用される。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Effects", meta = (DisplayName = "Play ACF Camera Shake"))
	FACFCameraEffectHandle PlayCameraShake(TSubclassOf<UCameraShakeBase> ShakeClass, float Scale = 1.f);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Effects", meta = (DisplayName = "Get Active ACF Camera Effects"))
	TArray<FACFCameraEffectInfo> GetActiveCameraEffects() const;

	UFUNCTION(BlueprintPure, Category = "Action Camera|Effects", meta = (DisplayName = "Is ACF Camera Effect Active"))
	bool IsCameraEffectActive(FACFCameraEffectHandle Handle) const;

	/** このサブシステムが持つ一時的なエフェクトのプリセット。キーごとに1回だけ作る（サンプル・便利関数用）。 */
	UACFCameraEffectPreset* GetOrCreateTransientEffectPreset(FName Key, TFunctionRef<void(UACFCameraEffectPreset*)> Build);

	UACFCameraDirector* GetDirector() const { return Director; }

	/**
	 * 出力の処理から呼ばれる。状況を集め（1段目）、1フレームに1回 Director を動かす。
	 */
	const FACFCameraEvaluationResult& EvaluateForOutput(float DeltaTime, const FMinimalViewInfo& UpstreamPOV);

	/**
	 * 最後のガードの Modifier から呼ばれる。画面を握っているカメラのピボットから最終の位置まで（Weight のブレンドと Camera Shake の後）
	 * Sweep し直し、そこまでに収める。カメラを動かしたら true。
	 */
	bool ApplyOutputCollisionGuard(FVector& InOutLocation);

	/** 指定したフレームでガードがカメラを動かした距離（動かしていなければ 0）。テスト・デバッグ用。 */
	float GetGuardCorrection(uint64 Frame) const { return Frame == LastGuardFrame ? LastGuardCorrection : 0.f; }

	/**
	 * Director の新しいシーケンスのイベントを受け取り、待っているものを送る（OnCameraSequenceEvent を参照）。カメラ更新の中や、
	 * 実行中の配信の中ではキューに入れるだけ。
	 */
	void FlushSequenceEvents();

	/** PlayerCameraManager の更新のために ACF が評価している間は true（シーケンスのイベントは待つ）。テスト・デバッグ用。 */
	bool IsInCameraUpdate() const { return CameraUpdateDepth > 0; }

private:
	void EnsureOutputAttached();
	/** Director のキューを受け取るための作業用のバッファ（Broadcast 中には反復しない）。 */
	TArray<FACFCameraSequenceEvent> SequenceEventScratch;
	/** 送るのを待っているイベント（先入れ先出し）。配信は位置で読み、Broadcast の前に各イベントをコピーする。 */
	TArray<FACFCameraSequenceEvent> PendingSequenceEvents;
	/** カメラ更新の入れ子の深さ（0 より大きい間はイベントを送らない）。 */
	int32 CameraUpdateDepth = 0;
	/** シーケンスのイベントを配信している最中か（再入しても入れ子で送らないため）。 */
	bool bDispatchingSequenceEvents = false;
	/** Deinitialize され、もうイベントを送らないか。 */
	bool bSequenceEventsClosed = false;
	bool AttachModifier(APlayerCameraManager* CameraManager, TSubclassOf<UACFCameraModifierBase> ModifierClass, TWeakObjectPtr<UACFCameraModifierBase>& InOutModifier);
	void DetachOutput();
	APlayerCameraManager* GetCurrentCameraManager() const;

	/**
	 * World の Tick の初めごとに（その Tick のカメラ更新の前に）動き、PlayerCameraManager が作り直された・Modifier が外されたら、
	 * 出力の Modifier を付け直す。何もしていない間の負荷はポインタの確認1回、ACF を使っている間は PCM の Modifier の一覧の短い走査。
	 */
	void HandleWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaSeconds);

	/**
	 * 裏評価。カメラ更新の直後に呼ばれ、このフレームに Director が 1 度も評価されなかった場合
	 * （映っているのが外部 ViewTarget だけ = Sequencer の Camera Cut など）に Director を評価する。
	 * これにより、外部カメラが映っている間も Damping・ブレンド・Finisher の時間・要求の自動解除が進み、
	 * 復帰した最初のフレームから最新の構図を出せる。
	 */
	void HandleWorldPostActorTick(UWorld* World, ELevelTick TickType, float DeltaSeconds);

	const FACFCameraEvaluationResult& EvaluateInternal(float DeltaTime, const FMinimalViewInfo& UpstreamPOV, bool bOutputBypassed);
	/**
	 * このプレイヤーの視点の、レンダラの水平の FOV の倍率（FACFCameraEvaluationContext::HorizontalFovScale）と投影の縦横比。
	 * このフレームの上流のカメラの設定と Viewport に対する Engine の投影のコードから求める（最後に描画したフレームは使わない）。
	 * Viewport が無い（NullRHI、ゲームの Viewport が無い）とき、または正投影のときは false（既定値のまま）。
	 */
	bool ComputeViewProjection(const FMinimalViewInfo& UpstreamPOV, float& OutHorizontalFovScale, float& OutAspectRatio);
	/** 使い回す投影の入力（大きな View Info を毎フレーム作らないため）。 */
	FMinimalViewInfo ProjectionProbe;

	/** カメラ更新の後の裏評価・イベントの配信のための登録。Deinitialize で外す。 */
	FDelegateHandle WorldPostActorTickHandle;

	void BroadcastPreEvaluate(float DeltaTime);

	/** ACF を出力した最後の ViewTarget（= 戻り先のゲームプレイカメラ）。裏評価の Upstream（UE カメラ）をここから求める。 */
	TWeakObjectPtr<AActor> LastOutputViewTarget;

	/** Modifier の 1 回の呼び出しの判定結果。 */
	struct FModifierPassTarget
	{
		/** この呼び出しの ViewTarget（分からなければ null）。 */
		AActor* ViewTarget = nullptr;
		/** ViewTarget をどう判断したか。 */
		EACFViewTargetResolution Resolution = EACFViewTargetResolution::None;
		/** この呼び出しに ACF を書いてよいか。 */
		bool bWrite = true;
		/** PCM が POV のコピーを渡したか。 */
		bool bPOVCopied = false;
	};
	FModifierPassTarget ResolveModifierPass(const APlayerCameraManager* CameraManager, const FMinimalViewInfo& POV) const;

	/** 今の PlayerCameraManager での、ACF の出力の互換性の診断。 */
	FACFCameraOutputDiagnostics OutputDiagnostics;
	/** 診断の対象の PlayerCameraManager（変わったら診断をやり直す）。 */
	TWeakObjectPtr<const APlayerCameraManager> DiagnosedCameraManager;
	/** 最後の正常な姿勢の ViewTarget（変わったら、最後の正常な姿勢を忘れる）。 */
	TWeakObjectPtr<const AActor> HealthViewTarget;
	/** ACF のカメラが無かったために拒否したエフェクトの数。 */
	int32 NumRejectedEffects = 0;
	/** 互換性の警告を出したか（PCM ごとに1回だけ出すため）。 */
	bool bCompatibilityWarned = false;
	/** PCM が FACFScopedOutputViewTarget で明示した、今の呼び出しの ViewTarget。 */
	struct FExplicitOutputViewTarget
	{
		/** 明示した PlayerCameraManager。 */
		TWeakObjectPtr<const APlayerCameraManager> CameraManager;
		/** 明示した ViewTarget。 */
		TWeakObjectPtr<AActor> ViewTarget;
	};
	/** 入れ子になりうる、明示された ViewTarget の積み重ね。 */
	TArray<FExplicitOutputViewTarget, TInlineAllocator<2>> ExplicitOutputViewTargets;

	/** 外部の ViewTarget（ACF を乗せないカメラ）とその登録元。 */
	struct FExternalViewTarget
	{
		/** 外部の ViewTarget。 */
		TWeakObjectPtr<const AActor> Target;
		/** 登録した元（SetExternalViewTargets がこれ単位で置き換える）。 */
		TWeakObjectPtr<const UObject> Source;
	};
	/** 登録された外部の ViewTarget。破棄されたものは外れる。 */
	TArray<FExternalViewTarget> ExternalViewTargets;
	/** 最後に OnPreEvaluate を発行した Engine のフレーム（1フレーム1回にするため）。 */
	uint64 LastPreEvaluateFrame = MAX_uint64;

	/** このプレイヤーのカメラの要求とブレンドの状態を持つ Director。 */
	UPROPERTY(Transient)
	TObjectPtr<UACFCameraDirector> Director;

	/** 設定から一度だけ解決する出力の Modifier のクラス（付け直しの確認のたびにソフトクラスを読み込まないため）。 */
	UPROPERTY(Transient)
	TSubclassOf<UACFCameraOutputModifier> OutputModifierClass;

	/** World の Tick の初めに出力の Modifier を確かめるための登録。Deinitialize で外す。 */
	FDelegateHandle WorldTickStartHandle;

	/** 便利関数のための、必要になったときに作るプリセット（一時的なもので、種類・Shake のクラスごとに1つ）。 */
	UACFCameraEffectPreset* GetDefaultEffectPreset(bool bImpulse);
	/** 組み込みの衝撃のプリセット。 */
	UPROPERTY(Transient)
	TObjectPtr<UACFCameraEffectPreset> BuiltinImpulsePreset;
	/** 組み込みの反動のプリセット。 */
	UPROPERTY(Transient)
	TObjectPtr<UACFCameraEffectPreset> BuiltinRecoilPreset;
	/** 一度読み込んだ設定の既定の衝撃のプリセット。サブシステムの寿命の間持ち続ける（GC で解放されないので、戦闘中の後の
	 *  衝撃で読み込み直さない）。 */
	UPROPERTY(Transient)
	TObjectPtr<UACFCameraEffectPreset> LoadedImpulsePreset;
	/** 一度読み込んだ設定の既定の反動のプリセット（衝撃と同じく持ち続ける）。 */
	UPROPERTY(Transient)
	TObjectPtr<UACFCameraEffectPreset> LoadedRecoilPreset;
	/** LoadedImpulsePreset を読み込んだパス（設定が変わったら読み込み直す）。 */
	FSoftObjectPath LoadedImpulsePath;
	/** LoadedRecoilPreset を読み込んだパス（設定が変わったら読み込み直す）。 */
	FSoftObjectPath LoadedRecoilPath;
	/** Camera Shake のクラスごとのプリセット。 */
	UPROPERTY(Transient)
	TMap<TObjectPtr<UClass>, TObjectPtr<UACFCameraEffectPreset>> ShakePresets;
	/** キーごとの一時的なエフェクトのプリセット。 */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UACFCameraEffectPreset>> TransientEffectPresets;

#if !UE_BUILD_SHIPPING
	/** UDebugDrawService を通した画面空間のデバッグ（Dead / Soft Zone、文字）。ACF.Debug.Draw で切り替える。 */
	void HandleDebugDraw(class UCanvas* Canvas, APlayerController* PlayerController);
	/** デバッグの描画の登録。Deinitialize で外す。 */
	FDelegateHandle DebugDrawHandle;
	/** 最後にデバッグを描いた Engine のフレーム。 */
	uint64 LastDebugDrawFrame = 0;
#endif

	/** PCM の ModifierList が持つ。弱参照なので、PCM が破棄されれば自然に外れる。 */
	TWeakObjectPtr<UACFCameraModifierBase> OutputModifier;
	/** 最後のガードの Modifier（OutputModifier と同じく PCM が持つ）。 */
	TWeakObjectPtr<UACFCameraModifierBase> GuardModifier;
	/** 最後にガードがカメラを動かした距離（cm）。 */
	float LastGuardCorrection = 0.f;
	/** 最後にガードが動いた Engine のフレーム。 */
	uint64 LastGuardFrame = 0;
};

/**
 * 連携 API: POV のコピーを Camera Modifier に渡す PlayerCameraManager の派生クラス用。
 * ApplyCameraModifiers を呼ぶ間、この呼び出しがどの ViewTarget の POV かを ACF に伝える（ViewTarget Blend 中も正確になる）。
 *
 *   void AMyCameraManager::ApplyCameraModifiers(float DeltaTime, FMinimalViewInfo& InOutPOV)
 *   {
 *       FACFScopedOutputViewTarget Scope(this, ViewTargetOfThisPass);
 *       Super::ApplyCameraModifiers(DeltaTime, InOutPOV);
 *   }
 *
 * PCM の LocalPlayer に ACF のサブシステムが無ければ何もしない。GameplayCameras など他のプラグインへの依存は無い。
 */
class ACTIONCAMERAFRAMEWORK_API FACFScopedOutputViewTarget
{
public:
	FACFScopedOutputViewTarget(const APlayerCameraManager* CameraManager, AActor* ViewTarget);
	~FACFScopedOutputViewTarget();

	FACFScopedOutputViewTarget(const FACFScopedOutputViewTarget&) = delete;
	FACFScopedOutputViewTarget& operator=(const FACFScopedOutputViewTarget&) = delete;

private:
	/** 明示を伝えたサブシステム（破棄時に明示を外す）。寿命は延ばさない。 */
	TWeakObjectPtr<UACFCameraSubsystem> Subsystem;
};
