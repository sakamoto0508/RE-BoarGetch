#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/BoarPresentationDirector.h"
#include "Presentation/Transfer/PlayerMaterialization.h"
#include "Presentation/StageFlow/StageIntroductionTimeline.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"
#include "StageIntroductionPresentationDirector.generated.h"

class ACameraActor;
class AStageIntroductionCameraRig;
class UBoarStageIntroductionTitleWidget;
class UBoarPlayerTransferProfile;
struct FStageIntroductionCameraPose;

// ステージ開始演出（全景 → 特徴的な場所 → プレイヤーの転送と実体化 → TPSカメラ復帰）の見た目を担当します。
// 段階の並びと時間はFStageIntroductionTimelineで決め、このActorは実時間で進めながらカメラ・VFX・Material・タイトルUIを操作します。
// TPSへのブレンド完了または復帰区間を通過した時点で1回だけFinishPresentationを呼び、所有Componentが
// GameModeのCompleteStageIntroductionへ伝えます。中断（Level遷移・PIE終了・タイムアウト）ではEndPlayで見た目とカメラを戻すだけです。
// Level遷移の画面効果（ACF Transitions）が残っている間は時間を進めず、最初のカットで待ちます。
// Playerは新しく生成せず、既存のPawnのMesh表示・Overlayだけを一時的に変えます（ロビー到着と共通のFBoarPlayerMaterialization）。
/** ステージ開始演出のカメラ・転送VFX・実体化・タイトル表示を制御する。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API AStageIntroductionPresentationDirector : public ABoarPresentationDirector
{
	GENERATED_BODY()

public:
	AStageIntroductionPresentationDirector();

	/** BeginPresentationの前に、所有Componentが再生モードを渡します。 */
	void SetIntroductionMode(EStageIntroductionMode InMode) { Mode = InMode; }

	/**
	 * 残りの演出を省き、プレイヤーを通常の見た目へ戻してから短いブレンドでTPSへ戻します。完了の通知は通常と同じ経路で1回だけです。
	 * 遷移の画面効果の間・開始直後（MinSkipAge未満）・TPS復帰中以降はfalseで何もしません。
	 */
	bool RequestSkip();

	UFUNCTION(BlueprintPure, Category = "Stage Introduction")
	EStageIntroductionPhase GetIntroductionPhase() const { return Phase; }

	UFUNCTION(BlueprintPure, Category = "Stage Introduction")
	EStageIntroductionMode GetIntroductionMode() const { return Mode; }

	// ---- モード ----
	/** 未クリアStageへの入場（全景・特徴的な場所・転送・TPS復帰）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Mode")
	FStageIntroductionModeSettings FirstVisitSettings;

	/** クリア済みStageへの再入場（全景を短く、転送が中心）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Mode")
	FStageIntroductionModeSettings ReplaySettings;

	/** GameOverからのRetry（転送からTPS復帰まで）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Mode")
	FStageIntroductionModeSettings RetrySettings;

	// ---- 転送カメラ ----
	/** 転送カメラの注視点のプレイヤー足元からの高さ（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera")
	float TransferFocusHeight = 95.f;

	/** 転送開始時のカメラと注視点の距離（cm）。プレイヤーの後方を基準にします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera", meta = (ClampMin = "100"))
	float TransferCameraDistance = 460.f;

	/** 転送の終わりまでに寄る距離（cm）。TPSの位置へ近づけてから戻すことで、復帰のブレンドを短く見せます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera", meta = (ClampMin = "0"))
	float TransferCameraPushIn = 80.f;

	/** 転送カメラの注視点からの高さ（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera")
	float TransferCameraHeight = 70.f;

	/** プレイヤー後方から横へずらす角度（度）。正で右側です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera", meta = (ClampMin = "-90", ClampMax = "90"))
	float TransferCameraYawOffset = 25.f;

	/** 転送カメラの水平FOV（度）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera", meta = (ClampMin = "20", ClampMax = "120"))
	float TransferCameraFOV = 70.f;

	/** 転送カメラを壁から離すためのSweep球の半径（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer Camera", meta = (ClampMin = "0.1", Units = "cm"))
	float CameraProbeRadius = 12.f;

	// ---- 転送・実体化 ----
	/** 転送VFX・ホログラム・発光・SE・区間の中の割合（DA_PlayerTransfer。ロビー到着と共有）。未設定なら隠したPlayerを転送の終わりで表示するだけです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Transfer")
	TObjectPtr<UBoarPlayerTransferProfile> TransferProfile;

	// ---- Audio ----
	/** 遷移の画面効果が終わり演出の時間が進み始めた時点でStage BGMを始めるか。OFFなら従来どおりGameplay開始時に始めます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Audio")
	bool bStartStageBGMWithIntroduction = true;

	// ---- UI ----
	/** Stage名と捕獲目標を出すWidget（WBP_StageIntroductionTitle）。未設定なら出しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|UI")
	TSubclassOf<UBoarStageIntroductionTitleWidget> TitleWidgetClass;

	/** Gameplay開始の後もタイトルを残す時間（秒）。操作の開始は待たせません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|UI", meta = (ClampMin = "0"))
	float TitleLingerSeconds = 1.2f;

	/** タイトルのフェードアウト時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|UI", meta = (ClampMin = "0"))
	float TitleFadeOutTime = .4f;

	// ---- Skip ----
	/** 演出の時間が進み始めてからスキップを受け付けるまでの時間（秒）。前のLevelで押したままの入力で飛ばないようにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Skip", meta = (ClampMin = "0"))
	float MinSkipAge = .4f;

	/** スキップ時のTPSへのブレンド時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Introduction|Skip", meta = (ClampMin = "0.05"))
	float SkipReturnDuration = .3f;

protected:
	/** 段階が変わったときにBPへ通知します（BPでSEや追加の演出を足すため）。順序や完了の判定には使いません。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Stage Introduction")
	void OnIntroductionPhaseChanged(EStageIntroductionPhase NewPhase);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void NativePresentationStarted() override;
	virtual void TickPresentation(float RealDeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FStageIntroductionDirectorHitchTest;
#endif

	/** モードに応じた設定。 */
	const FStageIntroductionModeSettings& GetModeSettings() const;
	/** Level遷移の画面効果がまだ画面を覆っているか。 */
	bool IsLevelTransitionActive() const;
	/** 遷移が終わり、演出の時間を進め始めます。 */
	void StartTimeline();
	/** 段階を変え、BPへ通知します。 */
	void SetPhase(EStageIntroductionPhase NewPhase);
	/** タイムラインの区間に入ったときの処理（カメラのカット・転送の開始・TPS復帰の開始）。 */
	void EnterSegment(const FStageIntroductionSegment& Segment);

	// ---- カメラ ----
	/** 演出カメラを生成し、ACFの外部ViewTargetとして登録してから切り替えます（ブレンドなし）。 */
	void SpawnIntroCamera(const FStageIntroductionCameraPose& Pose);
	/** 演出カメラの姿勢を変えます。 */
	void ApplyCameraPose(const FStageIntroductionCameraPose& Pose);
	/** 転送中のカメラ姿勢（Alpha=転送の進み）。 */
	FStageIntroductionCameraPose ComputeTransferCameraPose(float Alpha) const;
	/** 演出カメラからPawnへBlendTime秒でブレンドを始めます（ACFの通常カメラが裏で評価済みの姿勢へ戻る）。 */
	void BeginCameraReturn(float BlendTime);
	/** 演出カメラから現在のPawnへのPCMブレンドがまだ続いているか。 */
	bool IsReturnBlendActive() const;
	/** 演出カメラの外部ViewTarget登録を外して破棄します。画面に出ていればPawnへカットで戻します。 */
	void RestoreCamera();

	// ---- 転送・実体化 ----
	/** 転送区間の長さ（秒）に合わせ、開始SEと転送VFXを一度だけ再生します。 */
	void BeginTransfer(float Duration);
	/** 転送の進みに合わせてホログラム形成・実体化を進め、実体化の瞬間にSEを鳴らします。 */
	void UpdateTransfer(float Alpha);

	// ---- 完了 ----
	/** Stage名と捕獲目標を出します（1回だけ）。 */
	void ShowTitle();
	/** HUDを隠した状態を解除します。繰り返し呼んでも後続の画面に影響しません。 */
	void RestoreHUD();
	/** TPS復帰の完了時または区間の通過時に表示を復元し、完了を1回だけ通知します。 */
	void CompleteIntroduction();

	/** 再生モード。 */
	EStageIntroductionMode Mode = EStageIntroductionMode::FirstVisit;
	/** 現在の段階。 */
	EStageIntroductionPhase Phase = EStageIntroductionPhase::WaitingTransition;
	/** モードとCameraRigから組んだ区間の並び。 */
	FStageIntroductionTimeline Timeline;
	/** 遷移終了後、Tickごとに上限つきの実時間差を積算した演出時刻（秒）。 */
	float TimelineTime = 0.f;
	/** 現在の区間の番号（未開始はINDEX_NONE）。 */
	int32 CurrentSegmentIndex = INDEX_NONE;
	/** TPS復帰を始めた演出時刻（秒）。残留の発光を引く進みの基準。 */
	float ReturnStartTime = 0.f;
	/** TPS復帰中に最低限待つ演出時刻（秒）。PCMの実際のブレンドはゲーム時間で進みます。 */
	float ReturnEndTime = -1.f;
	/** 完了通知の後、タイトルを残している時間（秒）。 */
	float LingerAge = 0.f;
	/** HUDを隠したか（EndPlayで戻すため）。 */
	bool bHUDHidden = false;
	/** 転送カメラの基準にするプレイヤー足元のワールド座標（cm、演出開始時に固定）。 */
	FVector PlayerFoot = FVector::ZeroVector;
	/** 転送カメラの基準にする向き（演出開始時のControl RotationのYaw、度）。 */
	float PlayerYaw = 0.f;

	/** Mapが所有するCameraRigへの弱参照。無ければ全景・特徴的な場所を省きます。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AStageIntroductionCameraRig> CameraRig;

	/** Directorが生成し、復帰またはEndPlayでACFから登録解除して破棄するカメラ。 */
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> IntroCamera;

	/** Playerの隠し・ホログラム形成・実体化・転送VFX。TPS復帰・スキップ・EndPlayで必ず元の見た目へ戻します。 */
	UPROPERTY(Transient)
	FBoarPlayerMaterialization Materialization;

	/** Stage名と捕獲目標の表示。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarStageIntroductionTitleWidget> TitleWidget;
};
