#include "UI/Menu/BoarTitleWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/Widget.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"

namespace
{
	/** UUserWidget::PlayAnimationで「終わりなく繰り返す」を表すループ回数。 */
	constexpr int32 LoopForever = 0;
}

void UBoarTitleWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Designerでは見える状態で配置・調整し、実行時は登場の合図まで隠す。
	if (LogoImage && !bLogoEntranceStarted)
		LogoImage->SetVisibility(ESlateVisibility::Hidden);

	if (PressStartText && !bPressStartShown)
		PressStartText->SetVisibility(ESlateVisibility::Hidden);

	if (OptionsButton)
	{
		OptionsButton->OnClicked.AddUniqueDynamic(this, &UBoarTitleWidget::HandleOptionsButtonClicked);
		OptionsButton->OnHovered.AddUniqueDynamic(this, &UBoarTitleWidget::HandleOptionsButtonHovered);
		if (!bPressStartShown)
			OptionsButton->SetVisibility(ESlateVisibility::Hidden);
	}

	// Animation完了の購読はWidgetの寿命に合わせ、NativeDestructで解除する。
	if (LogoEntrance)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &UBoarTitleWidget::HandleLogoEntranceFinished);
		BindToAnimationFinished(LogoEntrance, Finished);
	}

	if (PressStartReveal)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &UBoarTitleWidget::HandlePressStartRevealFinished);
		BindToAnimationFinished(PressStartReveal, Finished);
	}
}

void UBoarTitleWidget::NativeDestruct()
{
	if (OptionsButton)
	{
		OptionsButton->OnClicked.RemoveDynamic(this, &UBoarTitleWidget::HandleOptionsButtonClicked);
		OptionsButton->OnHovered.RemoveDynamic(this, &UBoarTitleWidget::HandleOptionsButtonHovered);
	}

	UnbindAllFromAnimationFinished(LogoEntrance);
	UnbindAllFromAnimationFinished(PressStartReveal);
	Super::NativeDestruct();
}

void UBoarTitleWidget::PlayLogoEntrance()
{
	if (bLogoEntranceStarted)
		return;

	bLogoEntranceStarted = true;
	if (LogoImage)
		LogoImage->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (LogoEntrance)
	{
		PlayAnimation(LogoEntrance);
		return;
	}

	// Animationが未設定でも進行が止まらないよう、表示した時点で完了扱いにする。
	HandleLogoEntranceFinished();
}

void UBoarTitleWidget::HandleLogoEntranceFinished()
{
	if (bLogoEntranceNotified)
		return;

	bLogoEntranceNotified = true;
	OnLogoEntranceFinished.Broadcast();
}

void UBoarTitleWidget::ShowPressStart()
{
	if (bPressStartShown)
		return;

	bPressStartShown = true;
	if (PressStartText)
		PressStartText->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (OptionsButton)
		OptionsButton->SetVisibility(ESlateVisibility::Visible);

	if (PressStartReveal)
	{
		PlayAnimation(PressStartReveal);
		return;
	}

	StartPressStartBlink();
}

void UBoarTitleWidget::HandlePressStartRevealFinished()
{
	// 出現の途中で決定された場合は、決定Animationを優先して明滅を始めない。
	if (!bPressStartAccepted)
		StartPressStartBlink();
}

void UBoarTitleWidget::StartPressStartBlink()
{
	if (PressStartBlink)
		PlayAnimation(PressStartBlink, 0.f, LoopForever);
}

void UBoarTitleWidget::PlayPressStartAccepted()
{
	if (!bPressStartShown || bPressStartAccepted)
		return;

	bPressStartAccepted = true;

	// 遷移の演出中も見た目は残し、クリックだけを受けなくする。
	if (OptionsButton)
		OptionsButton->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 明滅・出現の途中の不透明度が決定Animationへ混ざらないよう、先に止める。
	if (PressStartReveal)
		StopAnimation(PressStartReveal);

	if (PressStartBlink)
		StopAnimation(PressStartBlink);

	if (PressStartAccepted)
		PlayAnimation(PressStartAccepted);
	else if (PressStartText)
		PressStartText->SetVisibility(ESlateVisibility::Hidden);
}

void UBoarTitleWidget::HandleOptionsButtonHovered()
{
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Select);
}

void UBoarTitleWidget::HandleOptionsButtonClicked()
{
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Select);
	OnOptionsButtonClicked.Broadcast();
}
