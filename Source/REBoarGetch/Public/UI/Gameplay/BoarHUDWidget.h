#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/CRT/BoarCRTSettings.h"
#include "BoarHUDWidget.generated.h"

class UTextBlock;
class UImage;
class UProgressBar;
class UWidget;
class AGadgetBase;
class UBoarCRTScreen;
class UBoarCRTImage;
class UBoarDestinationMarkerWidget;
class USceneComponent;

/** ゲームプレイ中にHPや捕獲数を常時表示するHUDの基底Widgetです。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 現在の捕獲数とステージ目標数を表示へ反映します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void UpdateCaptureCount(int32 CurrentCount, int32 TargetCount);

	/** 現在HPと最大HPを表示へ反映します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void UpdateHealth(float CurrentHealth, float MaxHealth);

	/**
	 * ダッシュスタミナを表示へ反映します。値の計算はCharacter側が行い、ここでは割合・色だけを決めます。
	 * ゲージの位置（プレイヤー横への追従）と表示・非表示のフェードはNativeTickが担当します。
	 * @param bDashLocked スタミナ切れでDash禁止中なら枯渇色で点滅表示します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void UpdateStamina(float CurrentStamina, float MaxStamina, bool bDashLocked);

	/** 4つの装備内容と現在選択中の枠を表示へ反映します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void UpdateGadgetSlots(const TArray<TSubclassOf<AGadgetBase>>& GadgetSlots, int32 SelectedSlotIndex);

	/**
	 * スロットごとに選べるか（操作できるか）を表示へ反映します。選べないスロットは枠を暗くし、操作できるように見せません。
	 * 通常の装備ではすべて選べます。施設の試用（一時装備）では試す対象の入っていない空きスロットが選べません。
	 * @param SelectableSlots 要素順がスロット番号に対応します。足りない要素は選べるものとして扱います。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void UpdateGadgetSlotAvailability(const TArray<bool>& SelectableSlots);

	/**
	 * 捕獲数の表示を出すかを切り替えます。捕獲数と目標数の正本はStageのGameModeなので、Stageでない施設（ガジェット試用など）では隠します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void SetCaptureCountAvailable(bool bAvailable);

	/**
	 * 施設の左上の「今の目的」と補足を差し替えます。何を示すかは決めず、渡された文をそのまま表示します。
	 * Titleが空なら、WBPに置いた元の表示へ戻します（SetDefaultObjectiveAllowedで許可した場所だけ。ほかでは枠ごと隠します）。
	 * 目的の部品が無いWBPでは何もしません。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|HUD")
	void SetObjective(const FText& Title, const FText& Hint);

	/** 示す目的が無いとき、WBPに置いた元の文を出してよいかを設定します。元の文はLobby用なので、ほかの施設ではfalseにします。 */
	void SetDefaultObjectiveAllowed(bool bAllowed);

	/** 目的地マーカーが指す位置と施設名を渡します。Anchorがnullptrなら消します。マーカーの部品が無いWBPでは何もしません。 */
	void SetDestinationMarker(USceneComponent* Anchor, const FText& Label);

protected:
	virtual void NativeConstruct() override;
	/** スタミナゲージをプレイヤーの画面上の位置へ追従させ、透明度を更新します。スタミナの計算は行いません。 */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** WBP内で現在捕獲数を表示するTextBlockの名前を指定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName CapturedCountTextWidgetName;

	/** WBP内で目標捕獲数を表示するTextBlockの名前を指定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName TargetCountTextWidgetName;

	/** WBP内で現在HPを表示するTextBlockの名前を指定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName CurrentHealthTextWidgetName;

	/** WBP内で最大HPを表示するTextBlockの名前を指定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName MaxHealthTextWidgetName;

	/** WBP内でスタミナゲージを表示するProgressBarの名前です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName StaminaBarWidgetName = TEXT("StaminaBar");

	/** 通常時のゲージ色です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina")
	FLinearColor StaminaNormalColor = FLinearColor(0.30f, 0.85f, 1.0f, 1.0f);

	/** 残量が少ないときのゲージ色です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina")
	FLinearColor StaminaLowColor = FLinearColor(1.0f, 0.55f, 0.025f, 1.0f);

	/** スタミナ切れでDash禁止中のゲージ色です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina")
	FLinearColor StaminaExhaustedColor = FLinearColor(1.0f, 0.18f, 0.12f, 1.0f);

	/** この割合未満を「残量が少ない」表示にします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StaminaLowRatio = 0.25f;

	/** ゲージを表示する位置の、プレイヤー中心からのオフセット(cm)です。X=カメラの右方向（負の値で左側）、Y=上方向。ワールド空間で指定するため、カメラ距離が変わってもキャラクターとの見た目の位置関係が保たれます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina")
	FVector2D StaminaGaugeWorldOffset = FVector2D(-55.0f, 15.0f);

	/** 満タンになってからゲージを隠し始めるまでの秒数です。0未満にすると常に表示します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina")
	float StaminaHideDelayWhenFull = 1.0f;

	/** 表示・非表示のフェード速度(透明度/秒)です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina", meta = (ClampMin = "0.1"))
	float StaminaFadeSpeed = 5.0f;

	/** スタミナ切れ中の点滅の速さ(回/秒)です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Stamina", meta = (ClampMin = "0.0"))
	float StaminaExhaustedBlinkRate = 3.0f;

	/** Slot 1～4のガジェット画像用Image名です。要素順がスロット番号に対応します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	TArray<FName> GadgetIconWidgetNames;

	/** Slot 1～4の選択アウトライン用Widget名です。ImageやBorderなど任意のWidgetを指定できます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	TArray<FName> GadgetSelectionWidgetNames;

	/** Slot 1～4の枠（背景）用Widget名です。選べないスロットはこの枠を暗くします。要素順がスロット番号に対応します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	TArray<FName> GadgetSlotFrameWidgetNames;

	/** 選べないスロットの枠の不透明度（0～1）。選べるスロットは配置時の見た目のままです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Gadget", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnavailableSlotOpacity = 0.3f;

	/** trueなら体力ゲージの色を残量で切り替えます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Health")
	bool bTintHealthByRatio = false;

	/** 体力が十分なときのゲージ色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Health", meta = (EditCondition = "bTintHealthByRatio"))
	FLinearColor HealthNormalColor = FLinearColor(0.32f, 1.f, 0.42f, 1.f);

	/** 体力が少ないときのゲージ色（警告の赤）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Health", meta = (EditCondition = "bTintHealthByRatio"))
	FLinearColor HealthLowColor = FLinearColor(1.f, 0.16f, 0.12f, 1.f);

	/** この割合以下を「体力が少ない」表示にします（0～1）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Health", meta = (EditCondition = "bTintHealthByRatio", ClampMin = "0.0", ClampMax = "1.0"))
	float HealthLowRatio = 0.4f;

	/** 体力表示をまとめたUBoarCRTScreenのWidget名。未配置ならCRTの信号演出を行いません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName HealthScreenWidgetName;

	/** 捕獲数表示をまとめたUBoarCRTScreenのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName CaptureScreenWidgetName;

	/** ガジェット4枠をまとめたUBoarCRTScreenのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName GadgetScreenWidgetName;

	/** 被弾時に赤く光らせる発光用UBoarCRTImageのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName HealthWarningGlowWidgetName;

	/** 捕獲数が増えたときに光らせる発光用UBoarCRTImageのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName CaptureFocusGlowWidgetName;

	/** HPが回復したときに緑に光らせる発光用UBoarCRTImageのWidget名。未配置ならScreenの信号演出だけを行います。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName HealthRecoverGlowWidgetName;

	/** Slot 1～4を選んだときに光の走査を出す発光用UBoarCRTImageのWidget名。要素順がスロット番号に対応します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	TArray<FName> GadgetFocusGlowWidgetNames;

	/** 施設の目的（1行）を表示するTextBlockのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName ObjectiveTextWidgetName = TEXT("ObjectiveText");

	/** 目的の短い補足を表示するTextBlockのWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName ObjectiveHintWidgetName = TEXT("ObjectiveHint");

	/** 施設の目的地マーカー（画面全体に広げて置く）のWidget名。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD Widget References")
	FName DestinationMarkerWidgetName = TEXT("DestinationMarker");

	/** 目的の表示をまとめたUBoarCRTScreenのWidget名。目的が変わったときだけ短い信号演出を出します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT")
	FName ObjectiveScreenWidgetName = TEXT("ObjectiveScreen");

	/** 表示開始の演出を、体力→捕獲数→ガジェットの順にずらす間隔（秒、実時間）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BootSignalStagger = 0.08f;

	/** 表示開始の信号演出の強さの倍率。HUDは小さく常に読む表示なので、メニューより弱くします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|HUD CRT", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float BootSignalStrength = 0.5f;

	/** 疲労時のゲージ点滅の最低輝度（最大を1とする）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stamina", meta = (ClampMin = "0", ClampMax = "1"))
	float StaminaBlinkMinBrightness = 0.55f;

private:
	/** 表示開始の信号演出を、体力→捕獲数→ガジェットの順にBootSignalStaggerずつずらして予約します（ACFの遷移終了後に再生）。 */
	void ScheduleBootSignals();

	/** 発光Imageへ、CRTの強さとPresetに応じた強さでPulseを送ります。 */
	static void PlayGlow(UBoarCRTImage* Glow, EBoarCRTSignal Signal);

	/** 体力の表示をまとめた演出用Screen。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTScreen> HealthScreen;

	/** 捕獲数の表示をまとめた演出用Screen。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTScreen> CaptureScreen;

	/** ガジェット4枠をまとめた演出用Screen。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTScreen> GadgetScreen;

	/** 被弾時の赤い発光。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTImage> HealthWarningGlow;

	/** 捕獲数が増えたときの発光。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTImage> CaptureFocusGlow;

	/** HPが回復したときの緑の発光。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTImage> HealthRecoverGlow;

	/** 装備枠ごとの選択時の発光。添字がスロット番号に対応します。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarCRTImage>> GadgetFocusGlows;

	/** 前回表示した体力。初回の値の反映では演出を出さないため、未表示は負の値です。 */
	float DisplayedHealth = -1.f;

	/** 前回表示した捕獲数。未表示はINDEX_NONE。 */
	int32 DisplayedCaptureCount = INDEX_NONE;

	/** 前回表示した選択スロット。未表示はINDEX_NONE。 */
	int32 DisplayedSelectedSlot = INDEX_NONE;

	/** 施設の目的・補足と、まとめた演出用Screen。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ObjectiveText;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ObjectiveHint;
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTScreen> ObjectiveScreen;
	/** 案内中の施設を指すマーカー。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarDestinationMarkerWidget> DestinationMarker;

	/** WBPに置いた元の文（案内が無いときに戻す）。 */
	TOptional<FText> DefaultObjectiveText;
	FText DefaultObjectiveHint;
	bool bDefaultObjectiveAllowed = true;
	/** 最後に受け取った目的が空でないか。 */
	bool bHasObjectiveGuide = false;

	/** 目的の枠を、出す文があるときだけ表示します。 */
	void RefreshObjectiveVisibility();

	// 名前設定を実Widgetへ解決します。未配置の表示部品は更新時にスキップします。
	void ResolveWidgetReferences();

	/** 現在の檻収容数を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CapturedCountText;

	/** クリアに必要な檻収容数を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TargetCountText;

	/** プレイヤーの現在HPを表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CurrentHealthText;

	/** プレイヤーの最大HPを表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MaxHealthText;

	/** 残りスタミナを表示するゲージ。 */
	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> StaminaBarWidget;

	/** 最後に通知されたスタミナ表示状態です。NativeTickのフェード判定に使います。 */
	bool bStaminaFull = true;
	/** スタミナ回復までダッシュを使えない状態か。 */
	bool bStaminaLocked = false;
	/** 満タンになってからの経過秒数です。生成直後は満タン扱いで非表示から始めます。 */
	float StaminaFullElapsed = 1000.0f;
	/** 現在のゲージ透明度（フェード用）です。 */
	float StaminaGaugeOpacity = 0.0f;
	/** 枯渇点滅の位相です。 */
	float StaminaBlinkTime = 0.0f;

	/** プレイヤー横の画面位置を求め、ゲージのCanvasSlotへ反映します。投影できない場合はfalseです。 */
	bool UpdateStaminaGaugePosition();

	/** 装備枠ごとにガジェットアイコンを表示する画像。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> GadgetIconWidgets;

	/** 現在選択中の装備枠を強調するWidgetの配列。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> GadgetSelectionWidgets;

	/** 装備枠ごとの枠（背景）。選べないスロットを暗くするのに使います。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> GadgetSlotFrameWidgets;

	/** 枠の配置時の不透明度。選べるスロットへ戻すときに使います。 */
	TArray<float> GadgetSlotFrameOpacities;
};
