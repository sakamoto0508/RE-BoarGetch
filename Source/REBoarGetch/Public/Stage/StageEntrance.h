#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/BoarInteractable.h"
#include "Stage/BoarLevelTransitionLibrary.h"
#include "StageEntrance.generated.h"

class UBoxComponent;
class UBoarLoopingSoundComponent;
class UBoarLobbyWidget;
class UPrimitiveComponent;
class USceneComponent;
class UStageConfig;

// Trigger内のローカルプレイヤーが共通Interactを押すと、StageConfigをLobby Widgetへ渡して表示します。Widgetの決定通知ではStageConfigのSoft World参照を開き、キャンセルまたはTrigger退出時にはUIと入力モードをゲーム状態へ戻します。Level遷移要求は一度だけ受け付けます。
/** @brief ロビー内でステージ選択UIとLevel遷移を仲介する入口Actorです。 */
UCLASS(Blueprintable)
class REBOARGETCH_API AStageEntrance : public AActor, public IBoarInteractable
{
	GENERATED_BODY()

public:
	/** @brief Scene RootとPawn検知用Box Triggerを構築します。 */
	AStageEntrance();
	/** 表示中・遷移中の入口は距離比較の候補から除きます。 */
	virtual bool CanInteract(const APlayerController* Controller) const override;
	virtual void Interact(APlayerController* Controller) override;

    /** Trigger内でステージ選択画面を開く際に共通Interactを必要とするか。 */
    UPROPERTY(EditAnywhere, Category="Interaction")
    bool bRequiresInteraction=true;

	/** オンにすると、この入口から出発するときだけ Transition の演出を使います。オフのときは Project Settings > Game > Boar Level Transitions の Stage Departure。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="REBoarGetch|Stage|Transition", meta=(InlineEditConditionToggle))
	bool bOverrideTransition=false;

	/** この入口からステージへ出発するときの演出（Effect、または長さ・色まで調整したPreset）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="REBoarGetch|Stage|Transition", meta=(EditCondition="bOverrideTransition"))
	FBoarLevelTransitionEntry Transition;

protected:
	/** @brief Level終了時にWidgetと入力状態を後始末します。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** @brief Trigger進入を検知します。自動起動はRequiresInteractionを無効にした場合だけです。 */
	/** @brief 操作中プレイヤーのTrigger退出を検知し、ステージ選択UIを閉じます。 */
	UFUNCTION()
	void HandleTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleTriggerEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

private:
	/** @brief 対象StageConfigを渡してLobby Widgetを表示し、UI入力へ切り替えます。 */
	void ShowStageSelection(class APlayerController* PlayerController);
	/** @brief Lobby Widgetを破棄し、入力状態の解放をUIFlowへ依頼します。bLevelEnding（Level遷移・破棄）では入力を戻しません。 */
	void CloseStageSelection(bool bLevelEnding = false);

	/** @brief Widgetの決定通知を検証し、設定されたLevelへの遷移を一度だけ開始します。 */
	UFUNCTION()
	void HandleStageStartRequested(UStageConfig* RequestedStageConfig);

	/** @brief Widgetのキャンセル通知を受けてステージ選択UIを閉じます。 */
	UFUNCTION()
	void HandleStageSelectionClosed();

	/** Actor階層の基点となるScene Componentです。 */
	UPROPERTY(VisibleAnywhere, Category = "REBoarGetch|Stage")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Pawnの進入・退出を検知するOverlap専用Boxです。 */
	UPROPERTY(VisibleAnywhere, Category = "REBoarGetch|Stage")
	TObjectPtr<UBoxComponent> Trigger;

	/** 入口（Stage Select Portal）の待機ループ音です。既定はProject SettingsのAmbience Portal Idleです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "REBoarGetch|Stage|Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoarLoopingSoundComponent> IdleSound;

	/** UI表示内容、クリア条件、遷移先Levelを持つステージ設定です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "REBoarGetch|Stage", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStageConfig> StageConfig;

	/** ステージ選択画面として生成するUBoarLobbyWidget派生クラスです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|UI", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<UBoarLobbyWidget> LobbyWidgetClass;

	/** 読めないセーブを退避して新規で始めたときの案内。{0}=退避したセーブの名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Text")
	FText UnreadableSaveBackedUpText = NSLOCTEXT("StageSelect", "UnreadableSaveBackedUp", "読み込めないセーブデータを「{0}」として退避し、新しい記録で始めます。");

	/** 出発前の保存に失敗したときの案内。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Text")
	FText SaveFailedText = NSLOCTEXT("StageSelect", "SaveFailed", "保存に失敗しました。出発を選んで再試行してください。");

	/** 読めないセーブを退避できず、保存を禁止している間の案内。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Text")
	FText UnreadableSaveLockedText = NSLOCTEXT("StageSelect", "UnreadableSaveLocked", "セーブデータを読み込めず退避もできないため、記録を守るために出発を止めています。");

	/** 進行データを取得できないときの案内。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Text")
	FText NoProgressText = NSLOCTEXT("StageSelect", "NoProgress", "進行データを取得できません。");

	/** 現在Viewportへ表示しているステージ選択Widgetです。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarLobbyWidget> LobbyWidget;

	/** 現在StageEntranceを操作しているローカルPlayerControllerです。 */
	UPROPERTY(Transient)
	TObjectPtr<APlayerController> InteractingPlayerController;

	/** 決定入力の連打による多重Level遷移を防ぐフラグです。 */
	bool bTravelRequested = false;
};
