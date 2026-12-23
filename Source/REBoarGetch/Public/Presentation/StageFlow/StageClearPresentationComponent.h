#pragma once
#include "CoreMinimal.h"
#include "Presentation/Common/BoarPresentationComponentBase.h"
#include "StageClearPresentationComponent.generated.h"

class AStageClearPresentationDirector;

UENUM(BlueprintType)
enum class EStageClearPresentationPhase : uint8
{
 Idle,
 /** 最後の捕獲演出の完了を待っています（Gameplay側の進行制御）。 */
 WaitingCapture,
 /** 演出BP（DirectorClass）が再生中です。 */
 Playing,
 /** 完了通知済み。Result表示へ進みました。 */
 Finished
};

// ステージクリア確定後、Result表示までの勝利演出の進行制御です（演出の内容はBP）。
// 捕獲演出の完了待ち → DirectorClass（BP_StageClearPresentation）を生成して開始 → 完了報告またはSafetyTimeoutで
// GameModeのCompleteStageEndPresentationへ戻します。演出BPが未設定・生成失敗の場合は開始せず、従来どおり即時Resultへ進みます。
// Clear判定・保存・Result表示の可否はGameModeが所有し、このComponentとBPは関与しません。GameOverでは使用しません。
/** クリア確定からResult表示まで、捕獲待ちと勝利演出の進行を管理する。 */
UCLASS(ClassGroup=(Presentation), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UStageClearPresentationComponent : public UBoarPresentationComponentBase
{
 GENERATED_BODY()

public:
 UStageClearPresentationComponent();
 /**
  * GameModeから1回だけ呼びます。開始できない場合はfalseを返し、呼び出し側は従来どおり即時完了します。
  * FirstClearRewardCoinIdはGameModeがClear確定時に付与済みの初回Clear報酬（無ければNone）。演出は見た目だけを担当し、付与・保存には関与しません。
  */
 bool StartPresentation(FName FirstClearRewardCoinId = NAME_None);
 /** 再生中の演出を中断し、演出BPを破棄します（見た目はBP側EndPlayで復元されます）。 */
 virtual void CancelPresentation() override;
 /** Result表示時にControllerから呼び、演出BPへ通知します（Result BGMなど）。 */
 void NotifyResultShown();

 UFUNCTION(BlueprintPure, Category="Stage Clear Presentation")
 bool IsPresentationActive() const { return Phase == EStageClearPresentationPhase::WaitingCapture || Phase == EStageClearPresentationPhase::Playing; }

 UFUNCTION(BlueprintPure, Category="Stage Clear Presentation")
 EStageClearPresentationPhase GetPhase() const { return Phase; }

 UFUNCTION(BlueprintPure, Category="Stage Clear Presentation")
 AStageClearPresentationDirector* GetDirector() const { return Director; }

 /** OFFの場合は演出を行わず、従来どおりClear確定後すぐResultへ進みます。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stage Clear Presentation")
 bool bEnabled = true;

 /** 演出の内容（順序・タイミング・Montage・VFX・SE・カメラ）を持つBP。未設定なら演出なしで即Resultへ進みます。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stage Clear Presentation")
 TSubclassOf<AStageClearPresentationDirector> DirectorClass;

 /** 最後の捕獲演出の完了を待つ最大時間（秒）。超えた場合は捕獲演出を中断して勝利演出へ進みます。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stage Clear Presentation", meta=(ClampMin="0"))
 float CaptureWaitTimeout = 2.f;

 /** 演出BPが完了報告しない場合でもResultへ進む上限時間（秒）。無限待機を防ぎます。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stage Clear Presentation", meta=(ClampMin="3"))
 float SafetyTimeout = 14.f;

protected:
 virtual void BeginPlay() override;
 virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	friend class FBoarPresentationLifecycleTest;
 friend class FStagePresentationReentryTest;
 void BeginDirector();
 void Finish();
 /** 現在のDirectorからの完了報告だけを受理します。 */
 void FinishFromDirector(TWeakObjectPtr<AStageClearPresentationDirector> Source);
 /** 捕獲待ち・勝利演出・完了を区別する現在の段階。 */
 EStageClearPresentationPhase Phase = EStageClearPresentationPhase::Idle;
 /** 現在の段階と演出全体の経過時間（PhaseAge／TotalAge、ゲーム時間の秒）。 */
 float PhaseAge = 0.f, TotalAge = 0.f;

 /** 開始時に受け取った、確定済みの初回Clear報酬ID（Directorへ渡す）。 */
 FName FirstClearRewardCoinId;

 /** 現在の勝利演出を担当するDirector。 */
 UPROPERTY(Transient)
 TObjectPtr<AStageClearPresentationDirector> Director;
};
