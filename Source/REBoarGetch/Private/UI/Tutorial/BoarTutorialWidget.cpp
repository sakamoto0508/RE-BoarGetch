#include "UI/Tutorial/BoarTutorialWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "UI/CRT/BoarCRTScreen.h"

namespace
{
	void SetShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
			Widget->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	void SetTextShown(UTextBlock* Text, const FText& Value)
	{
		if (!Text)
			return;
		Text->SetText(Value);
		SetShown(Text, !Value.IsEmpty());
	}

	float Clamp01(float Value) { return FMath::Clamp(Value, 0.f, 1.f); }
	float Smooth(float Value) { Value = Clamp01(Value); return Value * Value * (3.f - 2.f * Value); }
	float EaseOut(float Value) { Value = 1.f - Clamp01(Value); return 1.f - Value * Value * Value; }
	float EaseIn(float Value) { Value = Clamp01(Value); return Value * Value * Value; }

	/** 水平ノイズ用の、時間で変わる-1〜1の揺れ（乱数を使わず、撮影でも同じ結果になる）。 */
	float Jitter(float Time)
	{
		return FMath::Sin(Time * 97.f) * 0.6f + FMath::Sin(Time * 61.f + 2.f) * 0.4f;
	}

	void SetOpacity(const TWeakObjectPtr<UWidget>& Widget, float Opacity)
	{
		if (UWidget* Raw = Widget.Get())
			Raw->SetRenderOpacity(Clamp01(Opacity));
	}

	/** 演出だけで出し入れする部品。消えている間はCollapsedにして、レイアウトと描画を省く。 */
	void SetFxShown(UWidget* Widget, float Opacity)
	{
		if (!Widget)
			return;
		const bool bShown = Opacity > KINDA_SMALL_NUMBER;
		const ESlateVisibility Wanted = bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted)
			Widget->SetVisibility(Wanted);
		Widget->SetRenderOpacity(Clamp01(Opacity));
	}
}

void UBoarTutorialWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 画面全体を覆うが、停止型で閉じるクリックを受ける間以外は、クリックを下のHUD・Menu・Gameplayへ通す。
	SetVisibility(bCloseOnClick ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
}

void UBoarTutorialWidget::NativeDestruct()
{
	OnConfirmClicked.Clear();
	Super::NativeDestruct();
}

FReply UBoarTutorialWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 押した瞬間だけ届くので、表示前から押しっぱなしの左クリックでは閉じない。受けたクリックはGameplayへ渡さない。
	if (bCloseOnClick && !bHiding && bConfirmable && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnConfirmClicked.Broadcast();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UBoarTutorialWidget::ShowPresentation(const FBoarTutorialWidgetContent& Content)
{
	Presentation = Content.Definition.Presentation;
	InputLabel = Content.InputLabel;
	ConfirmLabel = Content.ConfirmLabel;
	bConfirmWithMouse = Content.bConfirmWithMouse;
	bConfirmable = Content.bConfirmable;
	// 停止型はカーソルが出るので、画面のどこを左クリックしても閉じる。非停止型は閉じる入力を持たず、クリックを素通しする。
	bCloseOnClick = Content.bConfirmable && Content.bDimBackground;
	SetVisibility(bCloseOnClick ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
	FocusTarget = Content.FocusTarget;
	bShown = true;
	bHiding = false;
	Phase = EPhase::Intro;
	PhaseAge = 0.f;
	TotalAge = 0.f;
	RippleAge = 0.f;
	SetRenderOpacity(1.f);

	SetShown(GuidePanel, Presentation == EBoarTutorialPresentation::ControlGuide);
	SetShown(CommunicationPanel, Presentation == EBoarTutorialPresentation::Communication);
	SetShown(FocusPanel, Presentation == EBoarTutorialPresentation::MenuFocus);
	SetShown(Dimmer, Content.bDimBackground);

	const FText& Message = Content.Definition.Message;
	if (GuideMessageText)
		GuideMessageText->SetText(Message);
	if (CommunicationMessageText)
		CommunicationMessageText->SetText(Message);
	if (FocusMessageText)
		FocusMessageText->SetText(Message);
	if (CommunicationHeaderText)
	{
		CommunicationHeaderText->SetText(Content.HeaderOverride.IsEmpty() ? CommunicationHeader : Content.HeaderOverride);
		if (!DefaultHeaderColor.IsSet())
			DefaultHeaderColor = CommunicationHeaderText->GetColorAndOpacity();
		CommunicationHeaderText->SetColorAndOpacity(Content.bSuccessAccent ? SuccessHeaderColor : DefaultHeaderColor.GetValue());
	}
	ApplyHeaderIcon(Content.HeaderIcon.Get());

	// 非停止型の通信は、移動中の視界を塞がないよう小さくする（停止型は読みやすい大きさのまま）。
	ApplyCompactLayout(Presentation == EBoarTutorialPresentation::Communication && !Content.bDimBackground);
	ApplyLabels();

	// 対象の位置が分かるまでは枠を出さない（最初のTickで合わせる）。
	SetShown(FocusFrame, false);
	SetShown(FocusCallout, false);
	SetFxShown(FocusRipple, 0.f);
	SetFxShown(FocusMarker, 0.f);
	SetFxShown(FocusLink, 0.f);

	// 最初の描画から出現演出の状態で描く（1フレームだけ完成形が見えることがない）。
	TickFx(0.f);
	PlaySignal(Fx.SignalStrength);
}

void UBoarTutorialWidget::ApplyCompactLayout(bool bCompact)
{
	if (!CommunicationMessageText)
		return;

	if (DefaultMessageSize < 0)
	{
		DefaultMessageSize = CommunicationMessageText->GetFont().Size;
		DefaultMessageWrap = CommunicationMessageText->GetWrapTextAt();
	}

	FSlateFontInfo Font = CommunicationMessageText->GetFont();
	Font.Size = bCompact ? FMath::Min(CompactMessageSize, DefaultMessageSize) : DefaultMessageSize;
	CommunicationMessageText->SetFont(Font);
	CommunicationMessageText->SetWrapTextAt(bCompact && DefaultMessageWrap > 0.f ? FMath::Min(CompactMessageWrap, DefaultMessageWrap) : DefaultMessageWrap);
}

void UBoarTutorialWidget::ApplyHeaderIcon(UTexture2D* Icon)
{
	// 見出しの左の通信アイコン（WBPの部品）を、知らせの内容に合わせて差し替える。WBPの絵・色は最初に覚えて、通常の通信で戻す。
	UImage* HeaderIcon = CommunicationHeaderIcon ? CommunicationHeaderIcon.Get()
		: (WidgetTree ? Cast<UImage>(WidgetTree->FindWidget(CommunicationHeaderIconName)) : nullptr);
	if (!HeaderIcon)
		return;

	if (!DefaultHeaderIconBrush.IsSet())
	{
		DefaultHeaderIconBrush = HeaderIcon->GetBrush();
		DefaultHeaderIconColor = HeaderIcon->GetColorAndOpacity();
	}

	if (Icon)
	{
		// 絵そのものの色で見せる（通信アイコンのシアンの色を掛けない）。大きさはWBPのアイコンの枠に合わせる。
		FSlateBrush Brush = DefaultHeaderIconBrush.GetValue();
		Brush.SetResourceObject(Icon);
		HeaderIcon->SetBrush(Brush);
		HeaderIcon->SetColorAndOpacity(FLinearColor::White);
	}
	else
	{
		HeaderIcon->SetBrush(DefaultHeaderIconBrush.GetValue());
		HeaderIcon->SetColorAndOpacity(DefaultHeaderIconColor);
	}
	bHeaderIconReplaced = Icon != nullptr;
}

void UBoarTutorialWidget::SetMessage(const FText& Message)
{
	if (GuideMessageText)
		GuideMessageText->SetText(Message);
	if (CommunicationMessageText)
		CommunicationMessageText->SetText(Message);
	if (FocusMessageText)
		FocusMessageText->SetText(Message);
}

void UBoarTutorialWidget::SetInputLabels(const FText& InInputLabel, const FText& InConfirmLabel, bool bInConfirmWithMouse)
{
	InputLabel = InInputLabel;
	ConfirmLabel = InConfirmLabel;
	bConfirmWithMouse = bInConfirmWithMouse;
	ApplyLabels();
}

void UBoarTutorialWidget::ApplyLabels()
{
	// 説明する操作の入力：Aは左のチップ、Bは本文の横のチップ。入力が無ければチップごと隠す（閉じる操作とは別に扱う）。
	const bool bHasInput = !InputLabel.IsEmpty();
	SetTextShown(GuideKeyText, InputLabel);
	SetTextShown(CommunicationKeyText, InputLabel);
	SetShown(GuideInputChip, bHasInput);
	SetShown(GuideDivider, bHasInput);
	SetShown(CommunicationInputChip, bHasInput);

	// 閉じる操作（停止型だけ）：ゲームパッドは枠に「○」＋「閉じる」、キーボード・マウス操作はマウスの絵＋「クリックで閉じる」。
	const bool bShowConfirm = bConfirmable && !ConfirmLabel.IsEmpty();
	const FText Action = bConfirmWithMouse ? MouseConfirmActionText : ConfirmActionText;
	SetShown(GuideConfirmRow, bShowConfirm);
	SetShown(CommunicationConfirmRow, bShowConfirm);
	SetShown(CommunicationFooterRow, bShowConfirm);
	SetTextShown(GuideConfirmKeyText, bShowConfirm && !bConfirmWithMouse ? ConfirmLabel : FText::GetEmpty());
	SetTextShown(CommunicationConfirmKeyText, bShowConfirm && !bConfirmWithMouse ? ConfirmLabel : FText::GetEmpty());
	SetShown(GuideConfirmMouseIcon, bShowConfirm && bConfirmWithMouse);
	SetShown(CommunicationConfirmMouseIcon, bShowConfirm && bConfirmWithMouse);
	SetTextShown(GuideConfirmText, bShowConfirm ? Action : FText::GetEmpty());
	SetTextShown(CommunicationConfirmText, bShowConfirm ? Action : FText::GetEmpty());
}

void UBoarTutorialWidget::HidePresentation(EBoarTutorialHideStyle Style)
{
	if (bHiding)
		return;

	// 閉じた後のクリックは表示側へ届けない（次の説明を誤って閉じない）。
	bHiding = true;
	bConfirmable = false;
	bCloseOnClick = false;
	OnConfirmClicked.Clear();
	// 終了演出中のWidgetがクリックを奪わないよう、すぐに素通しにする。
	SetVisibility(ESlateVisibility::HitTestInvisible);
	SetShown(Dimmer, false);

	HideStyle = Style;
	Phase = EPhase::Outro;
	PhaseAge = 0.f;
	RippleAge = 0.f;
	if (Style != EBoarTutorialHideStyle::Abort)
		PlaySignal(Fx.OutroSignalStrength);

	if (!bShown || GetHideDuration() <= 0.f)
		RemoveFromParent();
}

void UBoarTutorialWidget::PlaySignal(float Strength)
{
	// 出現・終了だけ、CRT Screenへ短い水平Glitch・RGB分離を送る（読む間は送らない）。CRTの設定がOFFなら何も出ない。
	if (!WidgetTree || Strength <= 0.f)
		return;

	WidgetTree->ForEachWidget([Strength, this](UWidget* Candidate)
	{
		if (auto* Screen = Cast<UBoarCRTScreen>(Candidate); Screen && Screen->FeedbackTags.Contains(SignalFeedbackTag) && Screen->IsVisible())
			Screen->PlaySignal(Screen->FeedbackSignal, Strength);
	});
}

float UBoarTutorialWidget::GetHideDuration() const
{
	switch (HideStyle)
	{
	case EBoarTutorialHideStyle::Abort:
		return Fx.AbortDuration;
	case EBoarTutorialHideStyle::Success:
		return Fx.SuccessFlashDuration + Fx.OutroDuration;
	case EBoarTutorialHideStyle::Normal:
	default:
		return Fx.OutroDuration;
	}
}

bool UBoarTutorialWidget::IsFocusTargetDisplayed() const
{
	return IsWidgetDisplayed(FocusTarget.Get(), bFocusRequiresViewport);
}

bool UBoarTutorialWidget::IsWidgetDisplayed(const UWidget* Target, bool bRequireViewport)
{
	if (!IsValid(Target) || (bRequireViewport && !Target->GetCachedWidget().IsValid()))
		return false;

	// Menuを閉じた・子画面に隠れた（親がCollapsed）対象は、Widgetが残っていても指さない。
	for (const UWidget* Current = Target; Current; Current = Current->GetParent())
		if (!Current->IsVisible())
			return false;

	const UUserWidget* Owner = Target->IsA<UUserWidget>() ? Cast<UUserWidget>(Target) : Target->GetTypedOuter<UUserWidget>();
	return Owner && Owner->IsVisible() && (!bRequireViewport || Owner->IsInViewport());
}

void UBoarTutorialWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// UMGのTickは実時間で進むため、Pause中でも演出と強調の追従は止まらない。
	if (Presentation == EBoarTutorialPresentation::MenuFocus && (!bHiding || HideStyle != EBoarTutorialHideStyle::Abort))
		UpdateFocusLayout(MyGeometry);

	if (TickFx(InDeltaTime))
		RemoveFromParent();
}

UBoarTutorialWidget::FFrameParts UBoarTutorialWidget::FindFrameParts(const TCHAR* Prefix) const
{
	auto Find = [this, Prefix](const TCHAR* Part) -> UWidget*
	{
		return WidgetTree ? WidgetTree->FindWidget(FName(*FString::Printf(TEXT("%s%s"), Prefix, Part))) : nullptr;
	};

	FFrameParts Parts;
	Parts.Body = Find(TEXT("Body"));
	Parts.Line = Find(TEXT("Line"));
	Parts.Glint = Find(TEXT("Glint"));
	Parts.ScanLine = Find(TEXT("ScanLine"));
	Parts.Content = Find(TEXT("Content"));
	Parts.Flash = Find(TEXT("Flash"));
	return Parts;
}

bool UBoarTutorialWidget::TickFx(float DeltaTime)
{
	if (Phase == EPhase::Hidden)
		return false;

	PhaseAge += DeltaTime;
	TotalAge += DeltaTime;
	RippleAge += DeltaTime;
	if (Phase == EPhase::Intro && PhaseAge >= Fx.IntroDuration)
	{
		Phase = EPhase::Stable;
		PhaseAge = 0.f;
	}

	// 中断は演出を省いて全体を短くフェードする。
	if (Phase == EPhase::Outro && HideStyle == EBoarTutorialHideStyle::Abort)
	{
		const float Duration = Fx.AbortDuration;
		SetRenderOpacity(Duration > 0.f ? 1.f - Clamp01(PhaseAge / Duration) : 0.f);
		return PhaseAge >= Duration;
	}

	switch (Presentation)
	{
	case EBoarTutorialPresentation::ControlGuide:
		ApplyFrameFx(FindFrameParts(TEXT("Guide")), DeltaTime);
		break;
	case EBoarTutorialPresentation::Communication:
		ApplyFrameFx(FindFrameParts(TEXT("Comm")), DeltaTime);
		break;
	case EBoarTutorialPresentation::MenuFocus:
		ApplyFrameFx(FindFrameParts(TEXT("Callout")), DeltaTime);
		ApplyFocusFx();
		break;
	}

	return Phase == EPhase::Outro && PhaseAge >= GetHideDuration();
}

void UBoarTutorialWidget::ApplyFrameFx(const FFrameParts& Parts, float DeltaTime) const
{
	float BodyScaleY = 1.f;
	float BodyOpacity = 1.f;
	float BodyShift = 0.f;
	float ContentOpacity = 1.f;
	float LineOpacity = 1.f;
	float ScanOpacity = 0.f;
	float ScanScaleX = 1.f;
	float FlashOpacity = 0.f;
	float GlintOpacity = 0.f;
	float GlintProgress = 0.f;

	if (Phase == EPhase::Intro)
	{
		// 1) シアンの細いラインが横へ伸びる → 2) 水平ノイズ（とCRT Screenの色ずれ） → 3) 枠と背景が上下に開く → 4) 文字が安定する。
		const float T = Fx.IntroDuration > 0.f ? Clamp01(PhaseAge / Fx.IntroDuration) : 1.f;
		ScanScaleX = FMath::Max(0.02f, EaseOut(T / 0.35f));
		ScanOpacity = 1.f - Smooth((T - 0.55f) / 0.35f);
		const float Open = EaseOut((T - 0.25f) / 0.5f);
		BodyScaleY = FMath::Lerp(0.04f, 1.f, Open);
		BodyOpacity = Clamp01((T - 0.2f) / 0.12f);
		BodyShift = T < 0.8f ? Fx.NoiseOffset * (1.f - T) * Jitter(TotalAge) : 0.f;
		ContentOpacity = Smooth((T - 0.55f) / 0.45f);
	}
	else if (Phase == EPhase::Stable)
	{
		// 本文は動かさず、枠の輝度だけを微かに揺らし、ときどき輪郭に沿って光を流す。
		LineOpacity = 1.f - Fx.FrameFlicker * (0.5f + 0.5f * FMath::Sin(TotalAge * 2.1f) * FMath::Sin(TotalAge * 5.3f + 1.f));
		const float Cycle = FMath::Fmod(PhaseAge + Fx.GlintInterval * 0.6f, FMath::Max(Fx.GlintInterval, 0.5f));
		if (Cycle < Fx.GlintDuration)
		{
			GlintProgress = Cycle / Fx.GlintDuration;
			GlintOpacity = FMath::Sin(PI * GlintProgress);
		}
	}
	else if (Phase == EPhase::Outro)
	{
		float Age = PhaseAge;
		if (HideStyle == EBoarTutorialHideStyle::Success && Age < Fx.SuccessFlashDuration)
		{
			// 実践成功：枠が短く強く光ってから消える。
			const float U = Fx.SuccessFlashDuration > 0.f ? Age / Fx.SuccessFlashDuration : 1.f;
			FlashOpacity = U < 0.25f ? U / 0.25f : 1.f - (U - 0.25f) / 0.75f;
			BodyScaleY = 1.f + 0.03f * FMath::Sin(PI * U);
			Age = -1.f;
		}
		else if (HideStyle == EBoarTutorialHideStyle::Success)
		{
			Age -= Fx.SuccessFlashDuration;
		}

		if (Age >= 0.f)
		{
			// 信号切断：文字が消え、枠が上下に潰れて1本のラインになり、残光が横へ縮んで消える。
			const float T = Fx.OutroDuration > 0.f ? Clamp01(Age / Fx.OutroDuration) : 1.f;
			ContentOpacity = 1.f - Smooth(T / 0.35f);
			BodyScaleY = FMath::Lerp(1.f, 0.04f, EaseIn((T - 0.15f) / 0.45f));
			BodyOpacity = 1.f - Smooth((T - 0.55f) / 0.15f);
			BodyShift = T < 0.5f ? Fx.NoiseOffset * 0.6f * Jitter(TotalAge) : 0.f;
			ScanOpacity = Smooth((T - 0.45f) / 0.1f) * (1.f - Smooth((T - 0.75f) / 0.25f));
			ScanScaleX = FMath::Max(0.02f, 1.f - EaseIn((T - 0.6f) / 0.4f));
		}
	}

	if (UWidget* Body = Parts.Body.Get())
	{
		Body->SetRenderTransformPivot(FVector2D(0.5f));
		Body->SetRenderScale(FVector2D(1.f, BodyScaleY));
		Body->SetRenderTranslation(FVector2D(BodyShift, 0.f));
		Body->SetRenderOpacity(Clamp01(BodyOpacity));
	}
	SetOpacity(Parts.Content, ContentOpacity);
	SetOpacity(Parts.Line, LineOpacity);
	SetFxShown(Parts.Flash.Get(), FlashOpacity);

	if (UWidget* Scan = Parts.ScanLine.Get())
	{
		SetFxShown(Scan, ScanOpacity);
		Scan->SetRenderTransformPivot(FVector2D(0.5f));
		Scan->SetRenderScale(FVector2D(ScanScaleX, 1.f));
	}

	if (UWidget* Glint = Parts.Glint.Get())
	{
		SetFxShown(Glint, GlintOpacity);
		const float Width = Parts.Body.IsValid() ? Parts.Body->GetCachedGeometry().GetLocalSize().X : 0.f;
		const float GlintWidth = Glint->GetDesiredSize().X;
		Glint->SetRenderTranslation(FVector2D(FMath::Lerp(-GlintWidth, Width, GlintProgress), 0.f));
	}

	// Bの通信波形：意味のある小さな動き（受信中）として、棒の高さだけを揺らす。
	if (Presentation == EBoarTutorialPresentation::Communication && WidgetTree)
	{
		const bool bLive = Phase == EPhase::Stable || Phase == EPhase::Intro;
		for (int32 Index = 0; Index < 8; ++Index)
		{
			UWidget* Bar = WidgetTree->FindWidget(FName(*FString::Printf(TEXT("CommWaveBar%d"), Index)));
			if (!Bar)
				break;
			const float Wave = 0.5f + 0.5f * FMath::Sin(TotalAge * Fx.WaveSpeed + Index * 1.3f) * FMath::Sin(TotalAge * Fx.WaveSpeed * 0.37f + Index);
			Bar->SetRenderTransformPivot(FVector2D(0.5f, 1.f));
			Bar->SetRenderScale(FVector2D(1.f, bLive ? FMath::Lerp(0.25f, 1.f, Wave) : 0.2f));
		}
	}
}

void UBoarTutorialWidget::ApplyFocusFx()
{
	// 強調の枠：表示開始・成功時に外へ広がる発光、表示中は角と外側の光を控えめに脈動させる（点滅にしない）。
	float FrameOpacity = 1.f;
	float Glow = 0.55f;
	bool bSuccessFlash = false;
	if (Phase == EPhase::Intro)
	{
		FrameOpacity = Smooth(Fx.IntroDuration > 0.f ? PhaseAge / Fx.IntroDuration : 1.f);
	}
	else if (Phase == EPhase::Outro)
	{
		float Age = PhaseAge;
		if (HideStyle == EBoarTutorialHideStyle::Success)
		{
			if (Age < Fx.SuccessFlashDuration)
			{
				bSuccessFlash = true;
				Glow = 1.f;
			}
			Age -= Fx.SuccessFlashDuration;
		}
		FrameOpacity = Age < 0.f ? 1.f : 1.f - Smooth(Fx.OutroDuration > 0.f ? Age / Fx.OutroDuration : 1.f);
	}

	const float Pulse = 0.5f + 0.5f * FMath::Sin(TotalAge * 2.f * PI / FMath::Max(Fx.FocusPulsePeriod, 0.2f));
	if (!bSuccessFlash)
		Glow = FMath::Clamp(0.5f + Fx.FocusPulseAmount * Pulse, 0.f, 1.f);

	const bool bTargetShown = FocusFrame && FocusFrame->IsVisible();
	if (FocusFrame)
		FocusFrame->SetRenderOpacity(Clamp01(FrameOpacity));
	if (WidgetTree)
	{
		if (UWidget* GlowRing = WidgetTree->FindWidget(TEXT("FocusGlowRing")))
			GlowRing->SetRenderOpacity(Glow);
		if (UWidget* Corners = WidgetTree->FindWidget(TEXT("FocusCorners")))
			Corners->SetRenderOpacity(bSuccessFlash ? 1.f : FMath::Clamp(1.f - Fx.FocusPulseAmount * (1.f - Pulse), 0.f, 1.f));
	}

	// 広がる発光：表示開始から一度、成功時にもう一度（大きく）。
	const bool bSuccess = Phase == EPhase::Outro && HideStyle == EBoarTutorialHideStyle::Success;
	const float RippleT = Fx.FocusRippleDuration > 0.f ? RippleAge / Fx.FocusRippleDuration : 1.f;
	const float RippleOpacity = bTargetShown && RippleT < 1.f && (Phase == EPhase::Intro || Phase == EPhase::Stable || bSuccess)
		? (bSuccess ? 1.f : 0.8f) * (1.f - RippleT) : 0.f;
	SetFxShown(FocusRipple, RippleOpacity);
	if (FocusRipple)
	{
		const float Scale = FMath::Lerp(1.f, bSuccess ? Fx.FocusRippleScale * 1.08f : Fx.FocusRippleScale, EaseOut(RippleT));
		FocusRipple->SetRenderTransformPivot(FVector2D(0.5f));
		FocusRipple->SetRenderScale(FVector2D(Scale));
	}

	// 吹き出しへの接続ラインと三角形のマーカー。マーカーは対象へ向かって小さく揺れる。
	const float LinkOpacity = bTargetShown ? Clamp01(FrameOpacity) : 0.f;
	SetFxShown(FocusLink, LinkOpacity);
	SetFxShown(FocusMarker, LinkOpacity);
	if (FocusMarker)
		FocusMarker->SetRenderTranslation(MarkerDirection * 3.f * FMath::Sin(TotalAge * 4.f));
}

void UBoarTutorialWidget::UpdateFocusLayout(const FGeometry& MyGeometry)
{
	const bool bDisplayed = IsFocusTargetDisplayed();
	SetShown(FocusFrame, bDisplayed);
	SetShown(FocusCallout, bDisplayed);
	if (!bDisplayed)
		return;

	// 座標は決め打ちせず、対象の現在の描画位置（DPI・解像度込み）をCanvasの座標へ直して追従する。
	const FGeometry& Space = FocusPanel ? FocusPanel->GetCachedGeometry() : MyGeometry;
	const FGeometry& Target = FocusTarget->GetCachedGeometry();
	const FVector2D TopLeft = Space.AbsoluteToLocal(Target.GetAbsolutePosition());
	const FVector2D BottomRight = Space.AbsoluteToLocal(Target.GetAbsolutePosition() + Target.GetAbsoluteSize());
	const FVector2D SpaceSize = Space.GetLocalSize();
	const FVector2D FramePosition = TopLeft - FVector2D(FocusFramePadding);
	const FVector2D FrameSize = BottomRight - TopLeft + FVector2D(FocusFramePadding * 2.f);

	auto PlaceAt = [](UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		if (auto* Slot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr)
		{
			Slot->SetAnchors(FAnchors(0.f));
			Slot->SetAlignment(FVector2D::ZeroVector);
			Slot->SetPosition(Position);
			Slot->SetSize(Size);
		}
	};
	PlaceAt(FocusFrame, FramePosition, FrameSize);
	PlaceAt(FocusRipple, FramePosition, FrameSize);

	auto* CalloutSlot = FocusCallout ? Cast<UCanvasPanelSlot>(FocusCallout->Slot) : nullptr;
	if (!CalloutSlot)
		return;

	CalloutSlot->SetAnchors(FAnchors(0.f));
	CalloutSlot->SetAlignment(FVector2D::ZeroVector);
	CalloutSlot->SetAutoSize(true);
	const FVector2D CalloutSize = FocusCallout->GetDesiredSize();

	// 隣の項目を隠さないよう、対象の右横（入らなければ左横）に出す。どちらも入らなければ下（入らなければ上）。
	const float Offset = FocusFramePadding + FocusCalloutGap;
	const float CenterY = (TopLeft.Y + BottomRight.Y) * 0.5f;
	FVector2D Position;
	enum class ESide : uint8 { Right, Left, Below, Above } Side;
	if (BottomRight.X + Offset + CalloutSize.X <= SpaceSize.X)
	{
		Side = ESide::Right;
		Position = FVector2D(BottomRight.X + Offset, CenterY - CalloutSize.Y * 0.5f);
	}
	else if (TopLeft.X - Offset - CalloutSize.X >= 0.f)
	{
		Side = ESide::Left;
		Position = FVector2D(TopLeft.X - Offset - CalloutSize.X, CenterY - CalloutSize.Y * 0.5f);
	}
	else
	{
		const float Below = BottomRight.Y + Offset;
		Side = Below + CalloutSize.Y <= SpaceSize.Y ? ESide::Below : ESide::Above;
		Position = FVector2D(TopLeft.X, Side == ESide::Below ? Below : TopLeft.Y - Offset - CalloutSize.Y);
	}
	Position.X = FMath::Clamp(Position.X, 0.f, FMath::Max(0.f, SpaceSize.X - CalloutSize.X));
	Position.Y = FMath::Clamp(Position.Y, 0.f, FMath::Max(0.f, SpaceSize.Y - CalloutSize.Y));
	CalloutSlot->SetPosition(Position);

	// 吹き出しと枠の間を細いラインで結び、枠の外側に対象を指す三角形を置く（向きは吹き出しの側から対象へ）。
	const FVector2D FrameMax = FramePosition + FrameSize;
	FVector2D LinkFrom, LinkTo;
	switch (Side)
	{
	case ESide::Right:
		LinkFrom = FVector2D(FrameMax.X, CenterY);
		LinkTo = FVector2D(Position.X, CenterY);
		MarkerDirection = FVector2D(-1.f, 0.f);
		break;
	case ESide::Left:
		LinkFrom = FVector2D(Position.X + CalloutSize.X, CenterY);
		LinkTo = FVector2D(FramePosition.X, CenterY);
		MarkerDirection = FVector2D(1.f, 0.f);
		break;
	case ESide::Below:
		LinkFrom = FVector2D(Position.X + 24.f, FrameMax.Y);
		LinkTo = FVector2D(Position.X + 24.f, Position.Y);
		MarkerDirection = FVector2D(0.f, -1.f);
		break;
	case ESide::Above:
	default:
		LinkFrom = FVector2D(Position.X + 24.f, Position.Y + CalloutSize.Y);
		LinkTo = FVector2D(Position.X + 24.f, FramePosition.Y);
		MarkerDirection = FVector2D(0.f, 1.f);
		break;
	}

	if (FocusLink)
	{
		const bool bHorizontal = Side == ESide::Right || Side == ESide::Left;
		const float Thickness = 2.f;
		const FVector2D Min(FMath::Min(LinkFrom.X, LinkTo.X), FMath::Min(LinkFrom.Y, LinkTo.Y));
		const FVector2D Length(FMath::Abs(LinkTo.X - LinkFrom.X), FMath::Abs(LinkTo.Y - LinkFrom.Y));
		PlaceAt(FocusLink, bHorizontal ? FVector2D(Min.X, Min.Y - Thickness * 0.5f) : FVector2D(Min.X - Thickness * 0.5f, Min.Y),
			bHorizontal ? FVector2D(Length.X, Thickness) : FVector2D(Thickness, Length.Y));
	}

	if (FocusMarker)
	{
		// 三角形の絵は右向き。吹き出しの側の枠の外に置き、対象（枠の内側）へ向ける。
		const FVector2D MarkerSize = FocusMarker->GetDesiredSize().IsNearlyZero() ? FVector2D(14.f) : FocusMarker->GetDesiredSize();
		const FVector2D Tip = Side == ESide::Right || Side == ESide::Left
			? FVector2D(Side == ESide::Right ? FrameMax.X + MarkerSize.X * 0.5f + 2.f : FramePosition.X - MarkerSize.X * 0.5f - 2.f, CenterY)
			: FVector2D(LinkFrom.X, Side == ESide::Below ? FrameMax.Y + MarkerSize.Y * 0.5f + 2.f : FramePosition.Y - MarkerSize.Y * 0.5f - 2.f);
		PlaceAt(FocusMarker, Tip - MarkerSize * 0.5f, MarkerSize);
		FocusMarker->SetRenderTransformPivot(FVector2D(0.5f));
		FocusMarker->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(MarkerDirection.Y, MarkerDirection.X)));
	}
}
