#include "UI/Menu/BoarTitleOptionsWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "UI/CRT/BoarCRTScreen.h"

void UBoarTitleOptionsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResetButton)
	{
		ResetButton->OnClicked.AddUniqueDynamic(this, &UBoarTitleOptionsWidget::HandleResetClicked);
		ResetButton->OnHovered.AddUniqueDynamic(this, &UBoarTitleOptionsWidget::FocusResetChoice);
	}

	if (PanelReveal)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &UBoarTitleOptionsWidget::HandlePanelRevealFinished);
		BindToAnimationFinished(PanelReveal, Finished);
	}
}

void UBoarTitleOptionsWidget::NativeDestruct()
{
	if (ResetButton)
	{
		ResetButton->OnClicked.RemoveDynamic(this, &UBoarTitleOptionsWidget::HandleResetClicked);
		ResetButton->OnHovered.RemoveDynamic(this, &UBoarTitleOptionsWidget::FocusResetChoice);
	}

	UnbindAllFromAnimationFinished(PanelReveal);
	Super::NativeDestruct();
}

void UBoarTitleOptionsWidget::OpenPanel()
{
	bPanelOpen = true;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// 閉じる途中で開き直しても見た目が飛ばないよう、現在の位置から再生する。
	if (PanelReveal)
		PlayAnimationForward(PanelReveal);

	// Screenの自動再生は最初に作られたときだけなので、開き直したときも再生されるようここから送る。操作は待たせない。
	if (PanelScreen)
		PanelScreen->PlaySignalWhenVisible(EBoarCRTSignal::Transition);

	FocusInitialChoice();
}

void UBoarTitleOptionsWidget::ClosePanel()
{
	SaveVolumes();
	bPanelOpen = false;

	// 開いた直後に閉じても、信号演出や発光を次に開くときまで残さない。
	UBoarCRTFeedbackLibrary::StopCRTFeedback(this);
	if (!PanelReveal)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 閉じている間のパネルはクリックを受けない。
	SetVisibility(ESlateVisibility::HitTestInvisible);
	PlayAnimationReverse(PanelReveal);
}

void UBoarTitleOptionsWidget::FocusResetChoice()
{
	if (ResetButton)
		ResetButton->SetKeyboardFocus();
}

void UBoarTitleOptionsWidget::HandleResetClicked()
{
	if (bPanelOpen)
		OnResetRequested.Broadcast();
}

void UBoarTitleOptionsWidget::HandlePanelRevealFinished()
{
	if (!bPanelOpen)
		SetVisibility(ESlateVisibility::Collapsed);
}
