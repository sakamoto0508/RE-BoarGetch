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

	/** 使うHUD Classです。比較用の旧HUDは、指定があり設定済みのときだけ使います。 */
	static TSubclassOf<UBoarHUDWidget> ResolveHUDClass(TSubclassOf<UBoarHUDWidget> Normal, TSubclassOf<UBoarHUDWidget> Legacy,
		bool bUseLegacy);

	/** 表示中のHUDの見え方です。表示中もゲーム入力を遮らないようSelfHitTestInvisibleにします。 */
	static ESlateVisibility GetHUDVisibility(bool bHidden);

	//-------------------------------------------------
	// HUDの生成と表示状態
	//-------------------------------------------------

	/**
	 * HUDを一度だけ生成し、GameModeの捕獲数とPossess中のCharacterへ接続して現在値を反映します。
	 * ローカルのPlayerControllerが持ち主のときだけ呼んでください。生成済み・Class未設定なら何もしません。
	 */
	void CreateHUD(TSubclassOf<UBoarHUDWidget> WidgetClass, ABoarPlayerCharacter* PlayerCharacter);

	/** 表示中のHUDを破棄して作り直し、現在値を再送します。非表示・透明度は引き継ぎます。HUDが無ければ何もしません。 */
	void RecreateHUD(TSubclassOf<UBoarHUDWidget> WidgetClass, ABoarPlayerCharacter* PlayerCharacter);

	/** HUDを隠す・戻します。 */
	void SetHUDHidden(bool bHidden);

	/** HUDの透明度を設定します（0〜1に収めます）。 */
	void SetHUDOpacity(float Opacity);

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
