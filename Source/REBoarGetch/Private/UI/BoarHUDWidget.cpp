#include "UI/BoarHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Gadget/GadgetBase.h"
#include "Component/GadgetComponent.h"
#include "Gadget/GadgetDataAsset.h"
#include "ACFTransitionSubsystem.h"
#include "UI/BoarCRTImage.h"
#include "UI/BoarCRTScreen.h"

namespace
{
	/** スタミナ切れの点滅：最も暗いときの明るさと、そこから最大までの振れ幅。 */
	constexpr float StaminaBlinkMinBrightness = 0.55f;
	constexpr float StaminaBlinkAmplitude = 0.45f;

	UTextBlock* ResolveHUDTextBlock(UWidgetTree* WidgetTree, const FName WidgetName)
	{
		if (!WidgetTree || WidgetName.IsNone())
		{
			return nullptr;
		}

		return Cast<UTextBlock>(WidgetTree->FindWidget(WidgetName));
	}

	template <typename TWidget>
	TWidget* ResolveHUDWidget(UWidgetTree* WidgetTree, const FName WidgetName)
	{
		return WidgetTree && !WidgetName.IsNone() ? Cast<TWidget>(WidgetTree->FindWidget(WidgetName)) : nullptr;
	}
}

void UBoarHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ResolveWidgetReferences();

	DisplayedHealth = -1.f;
	DisplayedCaptureCount = INDEX_NONE;
	DisplayedSelectedSlot = INDEX_NONE;
	ScheduleBootSignals();
}

void UBoarHUDWidget::NativeDestruct()
{
	CancelBootSignals();
	Super::NativeDestruct();
}

// 未配置のWidgetも含めてスロット順を維持し、装備添字と表示の対応を揃えます。
void UBoarHUDWidget::ResolveWidgetReferences()
{
	CapturedCountText = ResolveHUDTextBlock(WidgetTree, CapturedCountTextWidgetName);
	TargetCountText = ResolveHUDTextBlock(WidgetTree, TargetCountTextWidgetName);
	CurrentHealthText = ResolveHUDTextBlock(WidgetTree, CurrentHealthTextWidgetName);
	MaxHealthText = ResolveHUDTextBlock(WidgetTree, MaxHealthTextWidgetName);
	StaminaBarWidget = WidgetTree && !StaminaBarWidgetName.IsNone()
			? Cast<UProgressBar>(WidgetTree->FindWidget(StaminaBarWidgetName))
			: nullptr;

	if (StaminaBarWidget)
	{
		// 最初の通知と位置計算が済むまで、画面左上などに一瞬表示されないようにする。
		StaminaBarWidget->SetRenderOpacity(0.0f);
	}

	HealthScreen = ResolveHUDWidget<UBoarCRTScreen>(WidgetTree, HealthScreenWidgetName);
	CaptureScreen = ResolveHUDWidget<UBoarCRTScreen>(WidgetTree, CaptureScreenWidgetName);
	GadgetScreen = ResolveHUDWidget<UBoarCRTScreen>(WidgetTree, GadgetScreenWidgetName);
	HealthWarningGlow = ResolveHUDWidget<UBoarCRTImage>(WidgetTree, HealthWarningGlowWidgetName);
	CaptureFocusGlow = ResolveHUDWidget<UBoarCRTImage>(WidgetTree, CaptureFocusGlowWidgetName);

	GadgetIconWidgets.Reset();
	GadgetSelectionWidgets.Reset();
	GadgetFocusGlows.Reset();

	for (int32 SlotIndex = 0; SlotIndex < UGadgetComponent::GetGadgetSlotCount(); ++SlotIndex)
	{
		const FName IconName = GadgetIconWidgetNames.IsValidIndex(SlotIndex)
				? GadgetIconWidgetNames[SlotIndex]
				: NAME_None;
		const FName SelectionName = GadgetSelectionWidgetNames.IsValidIndex(SlotIndex)
				? GadgetSelectionWidgetNames[SlotIndex]
				: NAME_None;
		GadgetIconWidgets.Add(WidgetTree ? Cast<UImage>(WidgetTree->FindWidget(IconName)) : nullptr);
		GadgetSelectionWidgets.Add(WidgetTree ? WidgetTree->FindWidget(SelectionName) : nullptr);
		GadgetFocusGlows.Add(ResolveHUDWidget<UBoarCRTImage>(WidgetTree,
			GadgetFocusGlowWidgetNames.IsValidIndex(SlotIndex) ? GadgetFocusGlowWidgetNames[SlotIndex] : NAME_None));
	}
}

// 装備Actorを生成せず、クラス既定値の定義からアイコンを取得して選択枠とともに描画します。
void UBoarHUDWidget::UpdateGadgetSlots(
	const TArray<TSubclassOf<AGadgetBase>>& GadgetSlots,
	int32 SelectedSlotIndex)
{
	for (int32 SlotIndex = 0; SlotIndex < UGadgetComponent::GetGadgetSlotCount(); ++SlotIndex)
	{
		UTexture2D* DisplayIcon = nullptr;

		if (GadgetSlots.IsValidIndex(SlotIndex) && GadgetSlots[SlotIndex])
		{
			const AGadgetBase* GadgetDefaults = GadgetSlots[SlotIndex]->GetDefaultObject<AGadgetBase>();
			const UGadgetDataAsset* Definition = GadgetDefaults ? GadgetDefaults->GetGadgetDefinition() : nullptr;
			DisplayIcon = Definition ? Definition->DisplayIcon : nullptr;
		}

		if (GadgetIconWidgets.IsValidIndex(SlotIndex) && GadgetIconWidgets[SlotIndex])
		{
			GadgetIconWidgets[SlotIndex]->SetBrushFromTexture(DisplayIcon, true);
			GadgetIconWidgets[SlotIndex]->SetVisibility(
				DisplayIcon ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}

		if (GadgetSelectionWidgets.IsValidIndex(SlotIndex) && GadgetSelectionWidgets[SlotIndex])
		{
			GadgetSelectionWidgets[SlotIndex]->SetVisibility(
				SlotIndex == SelectedSlotIndex
					? ESlateVisibility::SelfHitTestInvisible
					: ESlateVisibility::Hidden);
		}
	}

	// 選択の変更だけを演出する。初回の反映や装備内容だけの更新では光らせない。
	if (DisplayedSelectedSlot != INDEX_NONE && SelectedSlotIndex != DisplayedSelectedSlot)
	{
		if (GadgetFocusGlows.IsValidIndex(SelectedSlotIndex))
		{
			PlayGlow(GadgetFocusGlows[SelectedSlotIndex], EBoarCRTSignal::Focus);
		}

		if (GadgetScreen)
		{
			GadgetScreen->PlaySignal(EBoarCRTSignal::Focus);
		}
	}

	DisplayedSelectedSlot = SelectedSlotIndex;
}

void UBoarHUDWidget::UpdateCaptureCount(int32 CurrentCount, int32 TargetCount)
{
	if (CapturedCountText)
	{
		CapturedCountText->SetText(FText::AsNumber(CurrentCount));
	}

	if (TargetCountText)
	{
		TargetCountText->SetText(FText::AsNumber(TargetCount));
	}

	// 収容数が増えたときだけ成功として光らせる。檻の破壊などで減ったときは表示の更新だけにする。
	if (DisplayedCaptureCount != INDEX_NONE && CurrentCount > DisplayedCaptureCount)
	{
		PlayGlow(CaptureFocusGlow, EBoarCRTSignal::Focus);

		if (CaptureScreen)
		{
			CaptureScreen->PlaySignal(EBoarCRTSignal::Focus);
		}
	}

	DisplayedCaptureCount = CurrentCount;
}

// 受け取ったHPを整数表示へ丸めます。ダメージ計算やHPの更新はゲームプレイ側が担当します。
void UBoarHUDWidget::UpdateHealth(float CurrentHealth, float MaxHealth)
{
	const float Ratio = MaxHealth > 0.f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.f, 1.f) : 0.f;

	if (UProgressBar* HealthBar = Cast<UProgressBar>(GetWidgetFromName(TEXT("HealthMeter"))))
	{
		HealthBar->SetPercent(Ratio);

		if (bTintHealthByRatio)
		{
			HealthBar->SetFillColorAndOpacity(Ratio <= HealthLowRatio ? HealthLowColor : HealthNormalColor);
		}
	}

	if (CurrentHealthText)
	{
		CurrentHealthText->SetText(FText::AsNumber(FMath::RoundToInt(CurrentHealth)));
	}

	if (MaxHealthText)
	{
		MaxHealthText->SetText(FText::AsNumber(FMath::RoundToInt(MaxHealth)));
	}

	// 減ったときは警告、回復したときは成功として演出する。初回の反映とHUD作り直し時の再送では演出しない。
	if (DisplayedHealth >= 0.f && !FMath::IsNearlyEqual(CurrentHealth, DisplayedHealth))
	{
		const EBoarCRTSignal Signal = CurrentHealth < DisplayedHealth ? EBoarCRTSignal::Warning : EBoarCRTSignal::Focus;
		if (Signal == EBoarCRTSignal::Warning)
		{
			PlayGlow(HealthWarningGlow, Signal);
		}

		if (HealthScreen)
		{
			HealthScreen->PlaySignal(Signal);
		}
	}

	DisplayedHealth = CurrentHealth;
}

void UBoarHUDWidget::PlayGlow(UBoarCRTImage* Glow, EBoarCRTSignal Signal)
{
	if (!Glow)
		return;

	const UBoarCRTSettings* Settings = GetDefault<UBoarCRTSettings>();
	const FBoarCRTSignalPreset& Preset = Settings->GetSignalPreset(Signal);
	const float Strength = Preset.GlowIntensity * Settings->GetSignalScale(UBoarCRTSettings::GetEffectiveLevel());
	Glow->PlayPulse(Strength, Preset.Duration);
}

void UBoarHUDWidget::ScheduleBootSignals()
{
	CancelBootSignals();

	if (!HealthScreen && !CaptureScreen && !GadgetScreen)
		return;

	// Level遷移の演出（ACFのOverlay）はHUDより前面に描かれるため、覆われている間に再生しても見えない。終わってから始める。
	UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this);
	if (Transitions && Transitions->IsTransitionActive())
	{
		TransitionEventHandle = Transitions->OnTransitionEventNative.AddUObject(this, &UBoarHUDWidget::HandleTransitionEvent);
		return;
	}

	StartBootSignals();
}

void UBoarHUDWidget::HandleTransitionEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event)
{
	if (!ACFTransition::IsTerminal(Event))
		return;

	// イベント配信中に購読を外すと配信側の反復を乱す可能性があるため、解除と開始はTickerの次フレームで行う。
	StartBootSignals();
}

void UBoarHUDWidget::StartBootSignals()
{
	BootElapsed = 0.f;
	BootSignalsSent = 0;

	if (BootTickerHandle.IsValid())
		return;

	// 実時間のCore Tickerを使い、World TimerのPauseやTime Dilationに影響されないようにする。
	BootTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime)
	{
		if (TransitionEventHandle.IsValid())
		{
			if (UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this))
			{
				Transitions->OnTransitionEventNative.Remove(TransitionEventHandle);
			}

			TransitionEventHandle.Reset();
		}

		BootElapsed += DeltaTime;
		UBoarCRTScreen* const Screens[] = { HealthScreen, CaptureScreen, GadgetScreen };
		while (BootSignalsSent < UE_ARRAY_COUNT(Screens) && BootElapsed >= BootSignalStagger * BootSignalsSent)
		{
			if (UBoarCRTScreen* Screen = Screens[BootSignalsSent])
			{
				Screen->PlaySignal(EBoarCRTSignal::Transition);
			}

			++BootSignalsSent;
		}

		if (BootSignalsSent >= UE_ARRAY_COUNT(Screens))
		{
			BootTickerHandle.Reset();
			return false;
		}

		return true;
	}));
}

void UBoarHUDWidget::CancelBootSignals()
{
	if (TransitionEventHandle.IsValid())
	{
		if (UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this))
		{
			Transitions->OnTransitionEventNative.Remove(TransitionEventHandle);
		}

		TransitionEventHandle.Reset();
	}

	if (BootTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BootTickerHandle);
		BootTickerHandle.Reset();
	}
}

// 割合と色だけを決めます。消費・回復の計算や禁止判定はCharacterが担当します。
void UBoarHUDWidget::UpdateStamina(float CurrentStamina, float MaxStamina, bool bDashLocked)
{
	const float Ratio = MaxStamina > 0.0f ? FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f) : 0.0f;
	const bool bFull = Ratio >= 1.0f;
	if (!bFull)
	{
		// 減り始めた・回復中の間は表示を続け、満タンに戻ってから非表示までの待ち時間を数え直す。
		StaminaFullElapsed = 0.0f;
	}

	bStaminaFull = bFull;
	bStaminaLocked = bDashLocked;

	if (StaminaBarWidget)
	{
		StaminaBarWidget->SetPercent(Ratio);
		StaminaBarWidget->SetFillColorAndOpacity(bDashLocked
				? StaminaExhaustedColor
				: (Ratio < StaminaLowRatio ? StaminaLowColor : StaminaNormalColor));
	}
}

void UBoarHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!StaminaBarWidget)
		return;

	if (bStaminaFull)
	{
		StaminaFullElapsed += InDeltaTime;
	}

	// 満タンで一定時間たったら隠し、Dashで減り始めたらすぐ表示する。
	const bool bWantVisible = !bStaminaFull || StaminaHideDelayWhenFull < 0.0f ||
		StaminaFullElapsed < StaminaHideDelayWhenFull;
	// プレイヤーが画面外・カメラの後ろにいる場合は表示しない。
	const bool bOnScreen = UpdateStaminaGaugePosition();

	const float TargetOpacity = (bWantVisible && bOnScreen) ? 1.0f : 0.0f;
	StaminaGaugeOpacity = FMath::FInterpConstantTo(StaminaGaugeOpacity, TargetOpacity, InDeltaTime, StaminaFadeSpeed);

	if (!bOnScreen)
	{
		StaminaGaugeOpacity = 0.0f;
	}

	// スタミナ切れ（再使用しきい値まで回復していない）間は点滅させ、Dashできないことを示す。
	float Blink = 1.0f;

	if (bStaminaLocked && StaminaExhaustedBlinkRate > 0.0f)
	{
		StaminaBlinkTime += InDeltaTime;
		Blink = StaminaBlinkMinBrightness + StaminaBlinkAmplitude * (0.5f + 0.5f * FMath::Cos(StaminaBlinkTime * StaminaExhaustedBlinkRate * UE_TWO_PI));
	}
	else
	{
		StaminaBlinkTime = 0.0f;
	}

	StaminaBarWidget->SetRenderOpacity(StaminaGaugeOpacity * Blink);
}

bool UBoarHUDWidget::UpdateStaminaGaugePosition()
{
	APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(StaminaBarWidget->Slot);
	if (!Pawn || !CanvasSlot)
		return false;

	// カメラの右・上方向にずらしたワールド位置を投影し、キャラクターのすぐ横に置く。
	const FRotator CameraRotation = PC->PlayerCameraManager
			? PC->PlayerCameraManager->GetCameraRotation()
			: PC->GetControlRotation();

	const FRotationMatrix CameraAxes(CameraRotation);
	const FVector WorldLocation = Pawn->GetActorLocation() +
		CameraAxes.GetUnitAxis(EAxis::Y) * StaminaGaugeWorldOffset.X +
		FVector::UpVector * StaminaGaugeWorldOffset.Y;

	FVector2D WidgetPosition;

	if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, WorldLocation, WidgetPosition, true))
		return false;

	CanvasSlot->SetPosition(WidgetPosition);
	return true;
}
