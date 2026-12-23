#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "BoarHUDPresenterComponent.generated.h"

class ABoarGameMode;
class ABoarPlayerCharacter;
class UBoarHUDWidget;
class UGadgetComponent;
class UHealthComponent;
class USceneComponent;

/**
 * ゲームプレイ中の常時表示HUDを生成し、Character・GameModeの変更通知をHUDへ中継します。
 * HPと捕獲数とスタミナとガジェットの値は加工せずWidgetへ渡し、表示形式はWidget側に任せます。
 * どのWidget Classを使うか・いつ隠すかはPlayerControllerが決め、ここは生成・購読の付け替え・表示状態の適用だけを行います。
 */
UCLASS()
class REBOARGETCH_API UBoarHUDPresenterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	//-------------------------------------------------
	// 計算（Worldを使わない）
	//-------------------------------------------------

	/** 表示中のHUDの見え方です。表示中もゲーム入力を遮らないようSelfHitTestInvisibleにします。 */
	static ESlateVisibility GetHUDVisibility(bool bHidden);

	/**
	 * 4スロットそれぞれを選べるかを、装備Componentの判定のまま並べます（要素順がスロット番号）。
	 * 施設の試用（一時装備）では空きスロットがfalseになり、HUDはその枠を暗くします。
	 */
	static TArray<bool> GetGadgetSlotAvailability(const UGadgetComponent* GadgetComponent);

	//-------------------------------------------------
	// HUDの生成と表示状態
	//-------------------------------------------------

	/**
	 * HUDを一度だけ生成し、GameModeの捕獲数とPossess中のCharacterへ接続して現在値を反映します。
	 * ローカルのPlayerControllerが持ち主のときだけ呼んでください。生成済み・Class未設定なら何もしません。
	 */
	void CreateHUD(TSubclassOf<UBoarHUDWidget> WidgetClass, ABoarPlayerCharacter* PlayerCharacter);

	/** HUDを隠す・戻します。 */
	void SetHUDHidden(bool bHidden);

	/** HUDの透明度を設定します（0〜1に収めます）。 */
	void SetHUDOpacity(float Opacity);

	/** 施設の左上の目的を差し替えます。HUDの生成前に呼ばれた場合は覚えておき、生成時に反映します。Titleが空なら元の表示へ戻します。 */
	void SetObjective(const FText& Title, const FText& Hint);
	/** 今示している目的の文（案内が無ければ空）。 */
	const FText& GetObjectiveTitle() const { return ObjectiveTitle; }
	const FText& GetObjectiveHint() const { return ObjectiveHint; }

	/** 目的地マーカーを出します（Anchorがnullptrなら消す）。HUDの生成前に呼ばれた場合は覚えておき、生成時に反映します。 */
	void SetDestinationMarker(USceneComponent* Anchor, const FText& Label);
	/** 目的地マーカーが指している位置（案内が無ければnullptr）。 */
	USceneComponent* GetDestinationMarkerAnchor() const { return DestinationAnchor.Get(); }

	/** 表示中のHUDです（未生成ならnullptr）。 */
	UBoarHUDWidget* GetHUDWidget() const { return HUDWidget; }

	//-------------------------------------------------
	// 通知の購読
	//-------------------------------------------------

	/** HP・スタミナ・ガジェットの購読先を指定Characterへ付け替え、現在値を即時反映します（nullptrなら購読を外すだけ）。 */
	void BindCharacter(ABoarPlayerCharacter* PlayerCharacter);

	/** HP通知の購読先を付け替え、現在HPを即時反映します。 */
	void BindHealth(UHealthComponent* HealthComponent);

	/** スタミナ通知の購読先を付け替え、現在スタミナを即時反映します。 */
	void BindStamina(ABoarPlayerCharacter* PlayerCharacter);

	/** ガジェット通知の購読先を付け替え、現在の4スロットを即時反映します。 */
	void BindGadgets(UGadgetComponent* GadgetComponent);

	/** 購読中のすべての通知を解除します。持ち主のEndPlayで呼び、破棄後にDelegateから呼ばれないようにします。 */
	void Shutdown();

	UHealthComponent* GetObservedHealth() const { return ObservedHealth.Get(); }
	ABoarPlayerCharacter* GetObservedStaminaCharacter() const { return ObservedStaminaCharacter.Get(); }
	UGadgetComponent* GetObservedGadgets() const { return ObservedGadgets.Get(); }
	ABoarGameMode* GetObservedGameMode() const { return ObservedGameMode.Get(); }

private:
	/** 捕獲数はGameModeが正として管理するため、変更通知を購読して現在値を反映します（nullptrなら購読を外すだけ）。 */
	void BindGameMode(ABoarGameMode* GameMode);

	/** 持ち主のWorldのステージ用GameModeです（Lobby等ではnullptr）。 */
	ABoarGameMode* GetStageGameMode() const;

	/** 現在の4スロットと選択枠をHUDへ反映します。 */
	UFUNCTION()
	void HandleGadgetLoadoutChanged();

	/** 捕獲数変更通知をHUDへ反映します。 */
	UFUNCTION()
	void HandleCapturedBoarCountChanged(int32 CurrentCount, int32 TargetCount);

	/** HP変更通知をHUDへ反映します。 */
	UFUNCTION()
	void HandleHealthChanged(float CurrentHealth, float MaxHealth);

	/** スタミナ変更通知をHUDへ反映します。計算はCharacter側で完了しています。 */
	UFUNCTION()
	void HandleStaminaChanged(float CurrentStamina, float MaxStamina, bool bDashLocked);

	/** 施設の左上の目的（空なら元の表示）。HUDの生成とどちらが先でも同じ結果にするために持ちます。 */
	FText ObjectiveTitle;
	FText ObjectiveHint;

	/** 目的地マーカーの位置と施設名。施設の寿命は延ばさない。 */
	TWeakObjectPtr<USceneComponent> DestinationAnchor;
	FText DestinationLabel;

	/** 現在表示中のゲームプレイHUDです。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarHUDWidget> HUDWidget;

	// 購読先は寿命を延ばさないよう弱参照で持つ（通知元の方が先に破棄されることがある）。

	/** 現在購読中のHP Componentです。Possess切り替え時の解除に使用します。 */
	TWeakObjectPtr<UHealthComponent> ObservedHealth;

	/** 現在スタミナ通知を購読中のCharacterです。Possess切り替え時の解除に使用します。 */
	TWeakObjectPtr<ABoarPlayerCharacter> ObservedStaminaCharacter;

	/** 現在購読中のGadget Componentです。Possess切り替え時の解除に使用します。 */
	TWeakObjectPtr<UGadgetComponent> ObservedGadgets;

	/** 捕獲数の通知を購読中のGameModeです。解除は購読した相手から行います（終了時にWorldから探し直さない）。 */
	TWeakObjectPtr<ABoarGameMode> ObservedGameMode;
};
