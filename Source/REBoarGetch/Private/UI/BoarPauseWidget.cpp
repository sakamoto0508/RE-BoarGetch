#include "UI/BoarPauseWidget.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Player/BoarPlayerController.h"

// BPで配置したボタンへ操作とホバー時のフォーカスを接続します。
void UBoarPauseWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SettingsButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(SettingsButtonName)) : nullptr;
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &UBoarPauseWidget::OpenSettings);
		SettingsButton->OnHovered.AddUniqueDynamic(this, &UBoarPauseWidget::FocusSettings);
	}

	ResumeButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(ResumeButtonName)) : nullptr;
	LobbyButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(LobbyButtonName)) : nullptr;
	LoadoutButton = WidgetTree ? Cast<UButton>(WidgetTree->FindWidget(LoadoutButtonName)) : nullptr;
	if (LoadoutButton)
	{
		LoadoutButton->OnClicked.AddUniqueDynamic(this, &UBoarPauseWidget::OpenLoadout);
		LoadoutButton->OnHovered.AddUniqueDynamic(this, &UBoarPauseWidget::FocusLoadout);
	}

	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddUniqueDynamic(this, &UBoarPauseWidget::Resume);
		ResumeButton->OnHovered.AddUniqueDynamic(this, &UBoarPauseWidget::FocusResume);
	}

	if (LobbyButton)
	{
		LobbyButton->OnClicked.AddUniqueDynamic(this, &UBoarPauseWidget::LeaveStage);
		LobbyButton->OnHovered.AddUniqueDynamic(this, &UBoarPauseWidget::FocusLobby);
	}

	if (FSlateApplication::IsInitialized())
		FSlateApplication::Get().OnFocusChanging().AddUObject(this, &UBoarPauseWidget::HandleFocusChanging);
}

void UBoarPauseWidget::NativeDestruct()
{
	if (FSlateApplication::IsInitialized())
		FSlateApplication::Get().OnFocusChanging().RemoveAll(this);

	Super::NativeDestruct();
}

void UBoarPauseWidget::HandleFocusChanging(const FFocusEvent&, const FWeakWidgetPath&,
	const TSharedPtr<SWidget>& OldWidget, const FWidgetPath&, const TSharedPtr<SWidget>& NewWidget)
{
	// 初期フォーカスや子画面からの復帰では鳴らさず、ポーズメニュー内の選択移動だけ鳴らします。
	if (OldWidget == NewWidget || !IsMenuButton(OldWidget) || !IsMenuButton(NewWidget))
		return;

	if (UGameInstance* Instance = GetGameInstance())
		if (auto* Audio = Instance->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayUISound(this, EBoarUISound::Select);
}

bool UBoarPauseWidget::IsMenuButton(const TSharedPtr<SWidget>& Widget) const
{
	if (!Widget.IsValid())
		return false;

	const UButton* Buttons[] = {ResumeButton, SettingsButton, LoadoutButton, LobbyButton};
	for (const UButton* Button : Buttons)
		if (Button && Button->GetCachedWidget() == Widget)
			return true;

	return false;
}

void UBoarPauseWidget::FocusInitialChoice() { FocusResume(); }

void UBoarPauseWidget::FocusLobbyChoice()
{
	if (LobbyButton)
		FocusLobby();
	else
		FocusResume();
}

void UBoarPauseWidget::FocusSettings() { if (SettingsButton) SettingsButton->SetKeyboardFocus(); }

void UBoarPauseWidget::OpenSettings()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->OpenSettingsMenu(this, SettingsButton);
}

void UBoarPauseWidget::FocusLoadoutChoice()
{
	if (LoadoutButton)
		FocusLoadout();
	else
		FocusResume();
}

void UBoarPauseWidget::FocusLoadout() { if (LoadoutButton) LoadoutButton->SetKeyboardFocus(); }

void UBoarPauseWidget::OpenLoadout()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->OpenLoadoutMenu();
}

void UBoarPauseWidget::FocusResume() { if (ResumeButton) ResumeButton->SetKeyboardFocus(); }
void UBoarPauseWidget::FocusLobby() { if (LobbyButton) LobbyButton->SetKeyboardFocus(); }
// 時間停止と入力復帰の処理はController経由でUIFlowへ依頼します。
void UBoarPauseWidget::Resume()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->ResumeFromPause();
}

// 途中退出の確認画面を要求します。このボタンの処理では直接レベル遷移しません。
void UBoarPauseWidget::LeaveStage()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->LeaveStageFromPause();
}
