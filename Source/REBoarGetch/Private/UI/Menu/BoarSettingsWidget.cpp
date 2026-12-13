#include "UI/Menu/BoarSettingsWidget.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Player/BoarPlayerController.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"

// AudioSubsystemの現在値を表示してから変更通知を接続し、初期表示で設定変更が起きるのを避けます。
void UBoarSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bInitialFocusPending = true;
	Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;
	BGMSlider = WidgetTree ? Cast<USlider>(WidgetTree->FindWidget(BGMSliderName)) : nullptr;
	SESlider = WidgetTree ? Cast<USlider>(WidgetTree->FindWidget(SESliderName)) : nullptr;
	BGMValueText = WidgetTree ? Cast<UTextBlock>(WidgetTree->FindWidget(BGMValueTextName)) : nullptr;
	SEValueText = WidgetTree ? Cast<UTextBlock>(WidgetTree->FindWidget(SEValueTextName)) : nullptr;
	BGMFillBar = WidgetTree && !BGMFillBarName.IsNone() ? Cast<UProgressBar>(WidgetTree->FindWidget(BGMFillBarName)) : nullptr;
	SEFillBar = WidgetTree && !SEFillBarName.IsNone() ? Cast<UProgressBar>(WidgetTree->FindWidget(SEFillBarName)) : nullptr;
	BackButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(BackButtonName)) : nullptr;
	EncyclopediaButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(EncyclopediaButtonName)) : nullptr;
	if (EncyclopediaButton)
	{
		EncyclopediaButton->SetVisibility(ESlateVisibility::Collapsed);
		EncyclopediaButton->OnClicked.AddUniqueDynamic(this, &UBoarSettingsWidget::OpenEncyclopedia);
		EncyclopediaButton->OnHovered.AddUniqueDynamic(this, &UBoarSettingsWidget::FocusEncyclopedia);
	}

	for (USlider* Slider : {BGMSlider.Get(), SESlider.Get()})
	{
		if (!Slider)
			continue;

		Slider->SetMinValue(0.0f);
		Slider->SetMaxValue(1.0f);
		Slider->SetStepSize(0.05f);
		Slider->SetIsEnabled(Audio != nullptr);
		// ドラッグ中は反映だけを行い、離した時点で1回だけ保存する。キー・ゲームパッドでの変更は画面を閉じるときに保存する。
		Slider->OnMouseCaptureEnd.AddUniqueDynamic(this, &UBoarSettingsWidget::SaveVolumes);
	}

	RefreshValues();

	if (BGMSlider)
		BGMSlider->OnValueChanged.AddUniqueDynamic(this, &UBoarSettingsWidget::ChangeBGM);

	if (SESlider)
		SESlider->OnValueChanged.AddUniqueDynamic(this, &UBoarSettingsWidget::ChangeSE);

	if (BackButton)
	{
		BackButton->OnClicked.AddUniqueDynamic(this, &UBoarSettingsWidget::RequestClose);
		BackButton->OnHovered.AddUniqueDynamic(this, &UBoarSettingsWidget::FocusBack);
	}
}

void UBoarSettingsWidget::NativeDestruct()
{
	if (EncyclopediaButton)
	{
		EncyclopediaButton->OnClicked.RemoveDynamic(this, &UBoarSettingsWidget::OpenEncyclopedia);
		EncyclopediaButton->OnHovered.RemoveDynamic(this, &UBoarSettingsWidget::FocusEncyclopedia);
	}

	// 閉じる操作を通らずに画面が破棄された場合（Level遷移・終了）も、変更済みの音量を残す。
	SaveVolumes();

	for (USlider* Slider : {BGMSlider.Get(), SESlider.Get()})
	{
		if (Slider)
			Slider->OnMouseCaptureEnd.RemoveDynamic(this, &UBoarSettingsWidget::SaveVolumes);
	}

	if (BGMSlider)
		BGMSlider->OnValueChanged.RemoveDynamic(this, &UBoarSettingsWidget::ChangeBGM);

	if (SESlider)
		SESlider->OnValueChanged.RemoveDynamic(this, &UBoarSettingsWidget::ChangeSE);

	if (BackButton)
	{
		BackButton->OnClicked.RemoveDynamic(this, &UBoarSettingsWidget::RequestClose);
		BackButton->OnHovered.RemoveDynamic(this, &UBoarSettingsWidget::FocusBack);
	}

	Audio = nullptr;
	Super::NativeDestruct();
}

void UBoarSettingsWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	if (!bInitialFocusPending)
		return;

	bInitialFocusPending = false;
	FocusInitialChoice();
}

// 表示更新中のフラグでスライダー変更通知の再入を抑え、音量と百分率表示を揃えます。
void UBoarSettingsWidget::RefreshValues()
{
	TGuardValue<bool> Guard(bRefreshing, true);

	if (!Audio)
	{
		if (BGMValueText)
			BGMValueText->SetText(FText::FromString(TEXT("—")));

		if (SEValueText)
			SEValueText->SetText(FText::FromString(TEXT("—")));

		return;
	}

	const float BGM = Audio->GetBGMVolume();
	const float SE = Audio->GetSoundEffectVolume();

	if (BGMSlider)
		BGMSlider->SetValue(BGM);

	if (SESlider)
		SESlider->SetValue(SE);

	if (BGMValueText)
		BGMValueText->SetText(FText::AsNumber(FMath::RoundToInt(BGM * 100.0f)));

	if (SEValueText)
		SEValueText->SetText(FText::AsNumber(FMath::RoundToInt(SE * 100.0f)));

	// 量のバーは音量の現在値を表示するだけ（値の正本はAudioSubsystem）。
	if (BGMFillBar)
		BGMFillBar->SetPercent(BGM);

	if (SEFillBar)
		SEFillBar->SetPercent(SE);
}

// ユーザー操作による有限値だけをAudioSubsystemへ渡し、反映された値を読み直します。
void UBoarSettingsWidget::ChangeBGM(float Value)
{
	if (!Audio || bRefreshing || !FMath::IsFinite(Value))
		return;

	Audio->SetBGMVolume(Value);
	RefreshValues();
	// 値の変更は連続して起きるので、信号の乱れではなく、変えた行の発光（再生中なら強さを引き継ぐ）だけで反応する。
	static const FName ChangeBGM(TEXT("Change.BGM"));
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, ChangeBGM);
}

void UBoarSettingsWidget::ChangeSE(float Value)
{
	if (!Audio || bRefreshing || !FMath::IsFinite(Value))
		return;

	Audio->SetSoundEffectVolume(Value);
	RefreshValues();
	static const FName ChangeSE(TEXT("Change.SE"));
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, ChangeSE);
}

void UBoarSettingsWidget::FocusInitialChoice()
{
	if (Audio && BGMSlider)
		BGMSlider->SetKeyboardFocus();
	else
		FocusBack();
}

void UBoarSettingsWidget::FocusBack()
{
	if (BackButton)
		BackButton->SetKeyboardFocus();
}

void UBoarSettingsWidget::SaveVolumes()
{
	if (Audio)
		Audio->SaveVolumeSettings();
}

void UBoarSettingsWidget::RequestClose()
{
	SaveVolumes();
	UBoarCRTFeedbackLibrary::StopCRTFeedback(this);
	OnClosed.Broadcast();
}

void UBoarSettingsWidget::OpenEncyclopedia()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->OpenEncyclopedia(this, EncyclopediaButton);
}

void UBoarSettingsWidget::FocusEncyclopedia() { if (EncyclopediaButton) EncyclopediaButton->SetKeyboardFocus(); }
