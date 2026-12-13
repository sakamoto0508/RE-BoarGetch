#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/BoarPresentationComponentBase.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"
#include "StageIntroductionPresentationComponent.generated.h"

class AStageIntroductionPresentationDirector;

/** ステージ開始演出の進行状態。 */
UENUM(BlueprintType)
enum class EStageIntroductionRequestState : uint8
{
	/** 未開始。 */
	Idle,
	/** 演出Directorが再生中です。 */
	Playing,
	/** 完了を通知済みです（Gameplay開始済み）。 */
	Finished
};

// ステージ開始演出の進行制御です（演出の内容はDirectorとそのBP）。
// GameModeのStartPlayから1回だけ開始され、再生モード（初回・再プレイ・Retry）を決めてDirectorを生成し、
// Directorの完了報告を受けてGameModeのCompleteStageIntroductionへ1回だけ伝えます。スキップも同じ経路で完了します。
// 中断（CancelPresentation・Level遷移・PIE終了）では完了を伝えません（Gameplayを開始しない）。
// Gameplayの開始可否・入力ロック・Timer/AIの開始はGameModeが持ち、このComponentはそれらを直接操作しません。
// 無限待機はGameModeのIntroductionTimeoutが防ぎます（Component側に別のタイムアウトは持ちません）。
/** ステージ開始演出の開始・スキップ・中断と、GameModeへの完了通知を管理する。 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UStageIntroductionPresentationComponent : public UBoarPresentationComponentBase
{
	GENERATED_BODY()

public:
	/** GameModeから1回だけ呼びます。開始できない場合はfalseを返し、呼び出し側はすぐGameplayを開始します。 */
	bool StartPresentation();

	/** 再生中の演出を中断し、Directorを破棄します（見た目とカメラはDirectorのEndPlayで戻ります）。完了は伝えません。 */
	virtual void CancelPresentation() override;

	/** スキップ入力。受け付けた場合はtrue（その入力をほかの操作へ流さないため）。 */
	bool RequestSkip();

	UFUNCTION(BlueprintPure, Category = "Stage Introduction")
	bool IsPresentationActive() const { return State == EStageIntroductionRequestState::Playing; }

	UFUNCTION(BlueprintPure, Category = "Stage Introduction")
	EStageIntroductionMode GetMode() const { return Mode; }

	/** OFFの場合は演出を行わず、従来どおりすぐGameplayを開始します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction")
	bool bEnabled = true;

	/** スキップを受け付けるか。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction")
	bool bAllowSkip = true;

	/** 演出の内容（カメラ・VFX・Material・UI・各モードの時間）を持つBP。未設定なら演出なしで開始します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction")
	TSubclassOf<AStageIntroductionPresentationDirector> DirectorClass;

private:
	friend class FBoarPresentationLifecycleTest;
	friend class FStagePresentationReentryTest;
	/** Retryの遷移オプションと進行データ（クリア済みか）から再生モードを決めます。SaveDataは読むだけです。 */
	EStageIntroductionMode ResolveMode() const;
	/** Directorの完了報告。GameModeへ1回だけ伝えます。 */
	void Finish();
	/** 現在のDirectorからの完了報告だけを受理します。 */
	void FinishFromDirector(TWeakObjectPtr<AStageIntroductionPresentationDirector> Source);

	/** 進行状態。 */
	EStageIntroductionRequestState State = EStageIntroductionRequestState::Idle;
	/** 今回の再生モード。 */
	EStageIntroductionMode Mode = EStageIntroductionMode::FirstVisit;

	/** 再生中（または完了後の余韻を出している）Director。 */
	UPROPERTY(Transient)
	TObjectPtr<AStageIntroductionPresentationDirector> Director;
};
