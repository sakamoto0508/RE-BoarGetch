#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "BoarStage01TutorialComponent.generated.h"

class ABoarBase;
class ABoarGameMode;
class ABoarPlayerController;
class ACage;
class AHealPickup;
class UBoarGameInstance;
class UBoarTutorialComponent;
class UGadgetComponent;

/** Stage 1 初見チュートリアルのTutorialId。保存済みの確認情報と結び付くため、変更しないでください。 */
namespace BoarStage01Tutorial
{
	/** Pause入力そのものを教える停止型の実践（実際のPause入力でPause Menuが開いたら完了）。 */
	inline const FName OpenPause(TEXT("Tutorial.Stage01.OpenPause"));
	/** Pauseから装備しようと促す停止型の確認（○でPause Menuを開く）。Pause操作を知っている場合の装備の念押しです。 */
	inline const FName EquipNet(TEXT("Tutorial.Stage01.EquipNet"));
	inline const FName LoadoutFocus(TEXT("Tutorial.Stage01.LoadoutFocus"));
	inline const FName LoadoutFocusNet(TEXT("Tutorial.Stage01.LoadoutFocusNet"));
	inline const FName LoadoutFocusSlot(TEXT("Tutorial.Stage01.LoadoutFocusSlot"));
	inline const FName UseNet(TEXT("Tutorial.Stage01.UseNet"));
	inline const FName Controls(TEXT("Tutorial.Stage01.Controls"));
	inline const FName ApproachBoar(TEXT("Tutorial.Stage01.ApproachBoar"));
	inline const FName FirstCapture(TEXT("Tutorial.Stage01.FirstCapture"));
	inline const FName CageDamage(TEXT("Tutorial.Stage01.CageDamage"));
	inline const FName HealPickup(TEXT("Tutorial.Stage01.HealPickup"));
	/** Lobbyで、保存済みの初回Clear報酬コインの用途を説明します（研究所の案内を出さないとき）。 */
	inline const FName CoinReward(TEXT("Tutorial.Stage01.CoinReward"));
	/** フィールドでコインを初めて拾ったときの用途の説明。 */
	inline const FName CoinUsage(TEXT("Tutorial.Stage01.CoinUsage"));
	/** Stage 1 Clear保存後のLobbyで、実際に解放できるガチャメカがあるときの研究所への案内（コインの用途も含む）。 */
	inline const FName LabGuide(TEXT("Tutorial.Stage01.LabGuide"));
}

/**
 * Stage 1 の初見チュートリアルを、既存のGameplay・UIの通知へ結び付ける接続役です。
 * 事実（装備の保存・収容数の増加・檻HPの減少・回復アイテムの出現・Clear報酬の保存）を受けて、どの説明を要求するかだけを決めます。
 * 表示待ち・優先度・確認済みの保存はUBoarTutorialComponent、表示・停止・入力はUBoarTutorialPresenterComponentが持ちます。
 * 進行状態は持たず、装備・コイン・確認済みは毎回SaveData（GameInstance）から判定します（Retry・再起動で作り直しても同じ結果）。
 * Boar・檻・アイテムは説明の存在を知りません。
 */
UCLASS(ClassGroup = (Tutorial), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarStage01TutorialComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoarStage01TutorialComponent();

	/** このStageの説明を出すStageId（StageConfig）。他のStageでは何も要求しません。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01")
	FName StageId = TEXT("Stage01");

	/** 装備を教えるガジェットのGadgetId（アミ）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01")
	FName NetGadgetId = TEXT("Net");

	/** 捕獲できるイノシシへこの距離まで近づいたら、アミで捕まえる説明を出します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01", meta = (ClampMin = "100.0", Units = "cm"))
	float ApproachDistance = 1200.f;

	/** 表示待ちの間に離れたら説明を取り下げる距離（ApproachDistanceに対する倍率）。近づいた直後に演出で待たされても消えないよう余裕を持たせます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01", meta = (ClampMin = "1.0"))
	float ApproachKeepDistanceScale = 1.5f;

	/** 接近の確認間隔。毎フレームの全Boar走査を避け、説明が済んだら確認自体を止めます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01", meta = (ClampMin = "0.05", Units = "s"))
	float ApproachCheckInterval = 0.25f;

	/**
	 * フィールドのコインを拾ってから用途の説明を要求するまでの時間（Gameplay時間）。取得の発光・SE・数の表示を先に見せるためです。
	 * 非停止型なので、遅らせても移動・捕獲は止まりません。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Stage01", meta = (ClampMin = "0.0", Units = "s"))
	float CoinUsageDelay = 1.0f;

	/** Pause入力そのものを教える必要があるか（Pause操作の実践が未完了で、Pauseから装備する説明も確認していない）。 */
	bool IsPauseGuideNeeded() const;
	/** コインの用途を説明済みか（フィールドの説明・Lobbyの報酬の説明・研究所の案内のどれかを確認済み）。 */
	bool IsCoinUsageKnown() const;
	/** 保存済みの進行で、Catalogのガチャメカのうち今すぐ研究所で解放できるものがあるか。 */
	bool HasUnlockableGadget() const;
	/** 研究所への案内を出せるか（このStageのClearが保存済み・解放できるガチャメカがある・案内が未確認）。 */
	bool IsLabGuideAvailable() const;

	/** アミが手元の装備枠にあるか（保存の成否は問いません）。 */
	bool IsNetEquipped() const;
	/** アミが装備枠にあり、かつ保存済みの装備構成にも入っているか。装備の説明はこれで終わります。 */
	bool IsNetEquippedAndSaved() const;
	/** このStageのClearと初回Clear報酬のコインが、どちらも保存済みか。 */
	bool HasSavedClearReward() const;
	/** このWorldでStage 1 の説明を扱うか（StageIdの一致するStage）。 */
	bool IsStageActive() const { return bStageActive; }
	/** このWorldがLobbyか（コインの説明だけを扱う）。 */
	bool IsLobbyActive() const { return bLobbyActive; }

	/** 状況から出すべき説明（装備・アミの使い方・操作一覧・コイン）を要求し直します。一度きりの出来事（捕獲・被弾・出現）は再生しません。 */
	void EvaluateStandingRequests();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FBoarStage01TutorialTest;
	friend class FBoarStage01TutorialScopeTest;

	ABoarPlayerController* GetController() const;
	UBoarTutorialComponent* GetTutorial() const;
	UBoarGameInstance* GetBoarGameInstance() const;
	UGadgetComponent* GetGadgets() const;
	bool IsAcknowledged(FName TutorialId) const;
	bool HasGadgetInSlots(const UGadgetComponent* Gadgets) const;

	/** 操作中のPawnのガジェット装備の変更を購読し直します。 */
	void BindPawn(APawn* Pawn);
	void BindCage(ACage* Cage);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION()
	void HandleLoadoutChanged();
	void HandleProgressChanged();
	void HandleAutoTutorialChanged(bool bEnabled);
	void HandlePresentationEnded(FName TutorialId, int32 PresentationHandle, EBoarTutorialEndReason Reason);

	UFUNCTION()
	void HandleHousedCountChanged(int32 Current, int32 Target);
	UFUNCTION()
	void HandleCageHealthChanged(float CurrentHp, float MaxHp);
	void HandleActorSpawned(AActor* Actor);
	void HandleSpecialCoinRecorded(FName CoinId);
	void RequestCoinUsage();

	/** 一度きりの出来事の説明を、通知元の処理（命中音・VFX・収容の再集計・出現）を終えた次のTickで要求します。 */
	void RequestAfterEvent(FName TutorialId, FBoarTutorialCondition Condition);
	void RequestHousedCapture();
	void RequestCageDamage(TWeakObjectPtr<ACage> Cage);
	void RequestHealPickup(TWeakObjectPtr<AHealPickup> Pickup);

	void UpdateApproachTimer();
	void CheckApproach();
	bool IsApproachTarget(const ABoarBase* Boar, float MaxDistance) const;

	bool bStageActive = false;
	bool bLobbyActive = false;
	/** この挑戦で収容が増えたことがある（接近の説明を出す意味が無くなる）。 */
	bool bCaptureSucceeded = false;
	int32 LastHousedCount = 0;
	/** 檻ごとの直前のHP。通知は檻を名乗らないので、減った檻をこれと比べて見つけます。 */
	TMap<TWeakObjectPtr<ACage>, float> LastCageHp;

	TWeakObjectPtr<UGadgetComponent> BoundGadgets;
	TWeakObjectPtr<ABoarGameMode> BoundMode;
	FTimerHandle ApproachTimer;
	FTimerHandle CoinUsageTimer;
	FDelegateHandle SpecialCoinRecordedHandle;
	FDelegateHandle ProgressChangedHandle;
	FDelegateHandle AutoTutorialChangedHandle;
	FDelegateHandle PresentationEndedHandle;
	FDelegateHandle ActorSpawnedHandle;
};
