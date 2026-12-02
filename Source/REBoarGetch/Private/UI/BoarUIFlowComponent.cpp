#include "UI/BoarUIFlowComponent.h"
#include "UI/BoarCRTSettings.h"
#include "REBoarGetch.h"
#include "UI/BoarUILayers.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "Core/BoarGameMode.h"
#include "Core/BoarFacilityGameMode.h"
#include "UI/BoarPauseWidget.h"
#include "UI/BoarLoadoutWidget.h"
#include "UI/BoarSettingsWidget.h"
#include "UI/BoarConfirmationWidget.h"
#include "UI/BoarEncyclopediaWidget.h"
#include "UI/BoarArchiveSelectionWidget.h"
#include "UI/BoarLobbyWidget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

ABoarPlayerController* UBoarUIFlowComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

bool UBoarUIFlowComponent::BlocksGameplayInput() const
{
	// 画面の寿命に入力抑制を結び付け、子画面を閉じても親メニューの抑制は残す。
	return bFacilityMenuOpen || PauseWidget || SettingsWidget || EncyclopediaWidget || ArchiveSelectionWidget ||
		StageSelectionMenu;
}

bool UBoarUIFlowComponent::CanOpenStageSelection() const
{
	const auto* PC = GetController();
	return PC && PC->IsLocalController() && !PC->bLevelTransitionRequested && !StageSelectionMenu &&
		!BlocksGameplayInput() && !LoadoutWidget && !LobbyExitConfirmation;
}

bool UBoarUIFlowComponent::OpenStageSelection(UUserWidget* Menu)
{
	auto* PC = GetController();
	if (!PC || !Menu)
		return false;
	if (StageSelectionMenu != Menu)
	{
		if (!CanOpenStageSelection())
			return false;
		// 画面の寿命に1回だけ入力抑制を結び付ける（Ignore入力は加算式）。
		StageSelectionMenu = Menu;
		PC->bIsGadgetModifierHeld = false;
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		PC->FlushPressedKeys();
	}

	// Game入力とUI入力を両立させ、マウスとゲームパッドの両方で選択できるようにする。
	FInputModeGameAndUI ModeUI;
	ModeUI.SetWidgetToFocus(Menu->TakeWidget());
	ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(ModeUI);
	PC->SetShowMouseCursor(true);
	return true;
}

void UBoarUIFlowComponent::CloseStageSelection(UUserWidget* Menu, bool bLevelEnding)
{
	if (!Menu || StageSelectionMenu != Menu)
		return;
	// 親画面を閉じる前に、そこから開いた子画面（図鑑）を閉じて入力状態を戻させる。
	CloseEncyclopediaFrom(Menu);
	StageSelectionMenu = nullptr;
	auto* PC = GetController();
	if (!PC)
		return;

	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);
	PC->FlushPressedKeys();

	if (bLevelEnding)
	{
		// Level遷移・破棄中はGameplay入力を止めたままにし、次のLevelのBeginPlayで初期化させる。
		PC->bLevelTransitionRequested = true;
		return;
	}

	// 他のメニューが入力を必要としている間は、そのメニューの入力状態を上書きしない。
	if (BlocksGameplayInput())
		return;

	FInputModeGameOnly ModeGame;
	PC->SetInputMode(ModeGame);
	PC->SetShowMouseCursor(false);
}

// 子画面を閉じてからPauseを解除し、メニューに伴う入力状態を片付けます。
void UBoarUIFlowComponent::PlayFlowSound(EBoarUISound Sound)
{
	if (UISoundMute > 0 || !GetWorld() || !GetWorld()->GetGameInstance())
		return;

	if (auto* Audio = GetWorld()->GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
		Audio->PlayUISound(this, Sound);
}

void UBoarUIFlowComponent::Shutdown()
{
	// Level終了時の後始末ではUI SEを鳴らさない。
	TGuardValue<int32> MuteGuard(UISoundMute, UISoundMute + 1);
	if (bFacilityMenuOpen)
		CloseLoadoutMenu();

	CloseArchiveDisplaySelection();
	CloseEncyclopedia();
	CloseSettingsMenu();
	ResumeFromPause();
}

void UBoarUIFlowComponent::TogglePauseMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (PauseWidget || SettingsWidget || EncyclopediaWidget || ArchiveSelectionWidget)
		HandleMenuBack();
	else
		OpenPauseMenu();
}

// 開いている子画面を優先して戻します。親メニューを一度に閉じないための戻る順序です。
void UBoarUIFlowComponent::HandleMenuBack()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (ArchiveSelectionWidget)
	{
		CloseArchiveDisplaySelection();
		return;
	}

	if (EncyclopediaWidget)
		CloseEncyclopedia();
	else if (LobbyExitConfirmation)
		ResolveLobbyExit(false);
	else if (SettingsWidget)
		CloseSettingsMenu();
	else if (LoadoutWidget)
		CloseLoadoutMenu();
	else
		ResumeFromPause();
}

void UBoarUIFlowComponent::OpenLoadoutMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PauseWidget || LoadoutWidget || SettingsWidget || LobbyExitConfirmation || !PC->LoadoutWidgetClass ||
		PC->bLevelTransitionRequested)
		return;

	LoadoutWidget = CreateWidget<UBoarLoadoutWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->LoadoutWidgetClass));
	if (!LoadoutWidget)
		return;

	LoadoutWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseLoadoutMenu);
	PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	LoadoutWidget->AddToViewport(BoarUILayer::Loadout);
	PlayFlowSound(EBoarUISound::Open);

	// 既存UI入力ContextとPauseを維持し、戻る操作で親画面へ戻します。
	FInputModeGameAndUI ModeUI;
	ModeUI.SetHideCursorDuringCapture(false);
	ModeUI.SetWidgetToFocus(LoadoutWidget->TakeWidget());
	ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(ModeUI);
	LoadoutWidget->FocusInitialChoice();
}

// 親画面の可視状態と復帰先フォーカスを記録し、図鑑表示中の移動・視点入力を抑えます。
void UBoarUIFlowComponent::OpenEncyclopedia(UUserWidget* ParentMenu, UWidget* ReturnFocus)
{
	auto* PC = GetController();
	if (!PC)
		return;

	const auto* ArchiveMode = GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>();
	if (!ArchiveMode || !ArchiveMode->bArchive)
		return;
	if (!PC->IsLocalController() || !ParentMenu || EncyclopediaWidget || !PC->EncyclopediaWidgetClass || LoadoutWidget
		||
		LobbyExitConfirmation || PC->bLevelTransitionRequested)
		return;
	if (ParentMenu != SettingsWidget && !Cast<UBoarLobbyWidget>(ParentMenu))
		return;

	EncyclopediaWidget = CreateWidget<UBoarEncyclopediaWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->EncyclopediaWidgetClass));
	if (!EncyclopediaWidget)
		return;

	EncyclopediaParent = ParentMenu;
	EncyclopediaReturnFocus = ReturnFocus;
	EncyclopediaParentVisibility = ParentMenu->GetVisibility();
	bEncyclopediaGameAndUI = PauseWidget || Cast<UBoarLobbyWidget>(ParentMenu);
	bEncyclopediaAddedUIContext = PC->UIMappingContext && !PC->OwnedMappingContexts.Contains(PC->UIMappingContext);
	if (bEncyclopediaAddedUIContext)
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);

	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);

	if (auto* PlayerCharacter = PC->GetBoarCharacter())
	{
		PlayerCharacter->StopDash();
		PlayerCharacter->StopJump();
		PlayerCharacter->StopGadgetUse();
		PlayerCharacter->GetCharacterMovement()->StopMovementImmediately();
		PlayerCharacter->SetMenuOpen(true);
	}

	EncyclopediaWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseEncyclopedia);
	ParentMenu->SetVisibility(ESlateVisibility::Collapsed);
	EncyclopediaWidget->AddToViewport(BoarUILayer::Encyclopedia);
	PlayFlowSound(EBoarUISound::Open);
	FInputModeGameAndUI ModeUI;
	ModeUI.SetWidgetToFocus(EncyclopediaWidget->TakeWidget());
	ModeUI.SetHideCursorDuringCapture(false);
	ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(ModeUI);
	PC->SetShowMouseCursor(true);
	EncyclopediaWidget->FocusInitialChoice();
}

// 図鑑が追加した入力Contextだけを解除し、親画面の表示・入力モード・フォーカスを復元します。
void UBoarUIFlowComponent::CloseEncyclopedia()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!EncyclopediaWidget)
		return;

	PlayFlowSound(EBoarUISound::Cancel);
	EncyclopediaWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::CloseEncyclopedia);
	EncyclopediaWidget->RemoveFromParent();
	EncyclopediaWidget = nullptr;

	if (bFacilityMenuOpen)
	{
		CloseFacilityMenuInput();
		return;
	}

	if (bEncyclopediaAddedUIContext)
		PC->RemoveOwnedMappingContext(PC->UIMappingContext);

	bEncyclopediaAddedUIContext = false;
	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);

	if (!PauseWidget)
		if (auto* PlayerCharacter = PC->GetBoarCharacter())
			PlayerCharacter->SetMenuOpen(false);

	PC->FlushPressedKeys();

	if (IsValid(EncyclopediaParent) && EncyclopediaParent->IsInViewport())
	{
		EncyclopediaParent->SetVisibility(EncyclopediaParentVisibility);

		if (bEncyclopediaGameAndUI)
		{
			FInputModeGameAndUI ModeUI;
			ModeUI.SetWidgetToFocus(EncyclopediaParent->TakeWidget());
			ModeUI.SetHideCursorDuringCapture(false);
			ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(ModeUI);
		}
		else
		{
			FInputModeUIOnly ModeUI;
			ModeUI.SetWidgetToFocus(EncyclopediaParent->TakeWidget());
			ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(ModeUI);
		}

		if (IsValid(EncyclopediaReturnFocus))
			EncyclopediaReturnFocus->SetUserFocus(PC);
	}

	EncyclopediaParent = nullptr;
	EncyclopediaReturnFocus = nullptr;
}

void UBoarUIFlowComponent::CloseEncyclopediaFrom(UUserWidget* ParentMenu)
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (EncyclopediaParent == ParentMenu)
		CloseEncyclopedia();
}

void UBoarUIFlowComponent::OpenSettingsMenu(UUserWidget* ParentMenu, UWidget* ReturnFocus)
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PC->IsLocalController() || !ParentMenu || SettingsWidget || LoadoutWidget || LobbyExitConfirmation || !PC->
		SettingsWidgetClass ||
		PC->bLevelTransitionRequested)
		return;

	SettingsWidget = CreateWidget<UBoarSettingsWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->SettingsWidgetClass));
	if (!SettingsWidget)
		return;

	SettingsParent = ParentMenu;
	SettingsReturnFocus = ReturnFocus;
	SettingsParentVisibility = ParentMenu->GetVisibility();
	SettingsWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseSettingsMenu);
	ParentMenu->SetVisibility(ESlateVisibility::Collapsed);
	SettingsWidget->AddToViewport(BoarUILayer::Menu);

	if (PauseWidget)
	{
		FInputModeGameAndUI ModeUI;
		ModeUI.SetWidgetToFocus(SettingsWidget->TakeWidget());
		ModeUI.SetHideCursorDuringCapture(false);
		ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(ModeUI);
	}
	else
	{
		FInputModeUIOnly ModeUI;
		ModeUI.SetWidgetToFocus(SettingsWidget->TakeWidget());
		ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(ModeUI);
	}

	PC->SetShowMouseCursor(true);
	SettingsWidget->FocusInitialChoice();
	PlayFlowSound(EBoarUISound::Open);
}

void UBoarUIFlowComponent::CloseSettingsMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!SettingsWidget)
		return;

	PlayFlowSound(EBoarUISound::Cancel);
	TGuardValue<int32> MuteGuard(UISoundMute, UISoundMute + 1);
	CloseEncyclopedia();
	SettingsWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::CloseSettingsMenu);
	SettingsWidget->RemoveFromParent();
	SettingsWidget = nullptr;

	if (IsValid(SettingsParent))
	{
		SettingsParent->SetVisibility(SettingsParentVisibility);

		if (PauseWidget)
		{
			FInputModeGameAndUI ModeUI;
			ModeUI.SetWidgetToFocus(SettingsParent->TakeWidget());
			ModeUI.SetHideCursorDuringCapture(false);
			ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(ModeUI);
		}
		else
		{
			FInputModeUIOnly ModeUI;
			ModeUI.SetWidgetToFocus(SettingsParent->TakeWidget());
			ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(ModeUI);
		}

		if (IsValid(SettingsReturnFocus))
			SettingsReturnFocus->SetUserFocus(PC);
	}

	SettingsParent = nullptr;
	SettingsReturnFocus = nullptr;
}

void UBoarUIFlowComponent::CloseLoadoutMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!LoadoutWidget)
		return;

	PlayFlowSound(EBoarUISound::Cancel);
	LoadoutWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::CloseLoadoutMenu);
	LoadoutWidget->RemoveFromParent();
	LoadoutWidget = nullptr;

	if (bFacilityMenuOpen)
	{
		CloseFacilityMenuInput();
		return;
	}

	if (PauseWidget)
	{
		PauseWidget->SetVisibility(ESlateVisibility::Visible);
		PauseWidget->FocusLoadoutChoice();
	}
}

void UBoarUIFlowComponent::OpenPauseMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;

	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;

	// Lobby/Title、終了演出、他のPauseとの競合、および多重生成を防ぎます。
	if (!PC->IsLocalController() || PauseWidget || !PC->PauseWidgetClass || PC->bGameplayInputBlocked ||
		StageSelectionMenu || PC->bLevelTransitionRequested ||
		!Mode || !Mode->CanAdvanceStage() || UGameplayStatics::IsGamePaused(this))
		return;

	auto* Widget = CreateWidget<UBoarPauseWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->PauseWidgetClass));
	if (!Widget)
		return;
	if (!PC->SetPause(true))
		return;

	PauseWidget = Widget;
	PlayFlowSound(EBoarUISound::Open);

	// 旧BPは入口の判定で保護し、専用Context設定済みの画面だけ切り替えます。
	if (PC->GlobalMappingContext && PC->UIMappingContext)
	{
		PC->RemoveOwnedMappingContext(PC->DefaultMappingContext);
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);
	}

	// 押下状態を持ち越さず、既存のアクション終了経路を使用します。
	PC->bIsGadgetModifierHeld = false;

	if (auto* PlayerCharacter = PC->GetBoarCharacter())
	{
		PlayerCharacter->StopDash();
		PlayerCharacter->StopJump();
		PlayerCharacter->StopGadgetUse();
		PlayerCharacter->SetMenuOpen(true);
	}

	PC->FlushPressedKeys();
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	Widget->AddToViewport(BoarUILayer::PauseMenu);
	FInputModeGameAndUI ModeUI;
	ModeUI.SetHideCursorDuringCapture(false);
	ModeUI.SetWidgetToFocus(Widget->TakeWidget());
	ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(ModeUI);
	PC->SetShowMouseCursor(true);
	Widget->FocusInitialChoice();
}

// 子画面を閉じた後、時間停止・入力Context・カーソルをゲームプレイ用に戻します。
void UBoarUIFlowComponent::ResumeFromPause()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PauseWidget)
		return;

	PlayFlowSound(EBoarUISound::Close);
	TGuardValue<int32> MuteGuard(UISoundMute, UISoundMute + 1);
	CloseEncyclopedia();
	RemoveLobbyExitConfirmation();
	CloseSettingsMenu();
	CloseLoadoutMenu();
	PC->SetPause(false);
	PauseWidget->RemoveFromParent();
	PauseWidget = nullptr;
	PC->RemoveOwnedMappingContext(PC->UIMappingContext);
	PC->AddOwnedMappingContext(PC->DefaultMappingContext, BoarInputPriority::Default);

	if (auto* PlayerCharacter = PC->GetBoarCharacter())
		PlayerCharacter->SetMenuOpen(false);

	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);
	PC->FlushPressedKeys();
	FInputModeGameOnly ModeGame;
	PC->SetInputMode(ModeGame);
	PC->SetShowMouseCursor(false);
}

void UBoarUIFlowComponent::LeaveStageFromPause()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PauseWidget || SettingsWidget || LoadoutWidget || LobbyExitConfirmation || !PC->LobbyExitConfirmationClass ||
		PC->GetLobbyLevel().IsNull() || PC->bLevelTransitionRequested)
		return;

	LobbyExitConfirmation = CreateWidget<UBoarConfirmationWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->LobbyExitConfirmationClass));
	if (!LobbyExitConfirmation)
		return;

	LobbyExitConfirmation->OnDecision.AddUniqueDynamic(this, &UBoarUIFlowComponent::ResolveLobbyExit);
	PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	LobbyExitConfirmation->AddToViewport(BoarUILayer::Confirmation);
	PlayFlowSound(EBoarUISound::Open);
	FInputModeGameAndUI ModeUI;
	ModeUI.SetWidgetToFocus(LobbyExitConfirmation->TakeWidget());
	ModeUI.SetHideCursorDuringCapture(false);
	ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(ModeUI);
	LobbyExitConfirmation->FocusInitialChoice();
}

void UBoarUIFlowComponent::RemoveLobbyExitConfirmation()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!LobbyExitConfirmation)
		return;

	LobbyExitConfirmation->OnDecision.RemoveDynamic(this, &UBoarUIFlowComponent::ResolveLobbyExit);
	LobbyExitConfirmation->RemoveFromParent();
	LobbyExitConfirmation = nullptr;
}

void UBoarUIFlowComponent::ResolveLobbyExit(bool bConfirmed)
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!LobbyExitConfirmation || !PauseWidget || PC->bLevelTransitionRequested)
		return;

	PlayFlowSound(bConfirmed ? EBoarUISound::Confirm : EBoarUISound::Cancel);
	TGuardValue<int32> MuteGuard(UISoundMute, UISoundMute + 1);
	RemoveLobbyExitConfirmation();

	if (!bConfirmed || PC->GetLobbyLevel().IsNull())
	{
		PauseWidget->SetVisibility(ESlateVisibility::Visible);
		FInputModeGameAndUI ModeUI;
		ModeUI.SetWidgetToFocus(PauseWidget->TakeWidget());
		ModeUI.SetHideCursorDuringCapture(false);
		ModeUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(ModeUI);
		PauseWidget->FocusLobbyChoice();
		return;
	}

	ResumeFromPause();

	// 途中退出は既存のLobby遷移だけを呼び、Clear結果を保存しません。
	PC->ReturnToLobby();
}

// 施設に対応する画面を開きます。施設メニューはPauseせず、移動と進行中のアクションを止めます。
void UBoarUIFlowComponent::OpenFacilityMenu(bool bArchive)
{
	auto* PC = GetController();
	if (!PC)
		return;

	const auto* Facility = GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>();
	if (!PC->IsLocalController() || !Facility || Facility->bGadgetTest || Facility->bArchive != bArchive ||
		bFacilityMenuOpen ||
		PauseWidget || SettingsWidget || LoadoutWidget || EncyclopediaWidget || PC->bLevelTransitionRequested)
		return;

	UUserWidget* Menu = nullptr;

	if (bArchive)
	{
		if (!PC->EncyclopediaWidgetClass)
			return;

		EncyclopediaWidget = CreateWidget<UBoarEncyclopediaWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->EncyclopediaWidgetClass));
		if (!EncyclopediaWidget)
			return;

		EncyclopediaWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseEncyclopedia);
		Menu = EncyclopediaWidget;
	}
	else
	{
		if (!PC->LoadoutWidgetClass)
			return;

		LoadoutWidget = CreateWidget<UBoarLoadoutWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->LoadoutWidgetClass));
		if (!LoadoutWidget)
			return;

		LoadoutWidget->SetLabContext(true);
		LoadoutWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseLoadoutMenu);
		Menu = LoadoutWidget;
	}

	bFacilityMenuOpen = true;
	bFacilityAddedUIContext = PC->UIMappingContext && !PC->OwnedMappingContexts.Contains(PC->UIMappingContext);
	if (bFacilityAddedUIContext)
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);

	PC->bIsGadgetModifierHeld = false;

	if (auto* FacilityPlayer = PC->GetBoarCharacter())
	{
		FacilityPlayer->StopDash();
		FacilityPlayer->StopJump();
		FacilityPlayer->StopGadgetUse();
		FacilityPlayer->SetMenuOpen(true);
		FacilityPlayer->GetCharacterMovement()->StopMovementImmediately();
	}

	PC->FlushPressedKeys();
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	Menu->AddToViewport(BoarUILayer::Menu);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Menu->TakeWidget());
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);

	if (bArchive)
		EncyclopediaWidget->FocusInitialChoice();
	else
		LoadoutWidget->FocusInitialChoice();
}

void UBoarUIFlowComponent::OpenArchiveDisplaySelection()
{
	auto* PC = GetController();
	if (!PC)
		return;

	const auto* Mode = GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>();
	if (!PC->IsLocalController() || !Mode || !Mode->bArchive || !PC->CanProcessGameplayInput())
		return;
	if (PC->ArchiveSelectionWidgetClass)
		ArchiveSelectionWidget = CreateWidget<UBoarArchiveSelectionWidget>(PC, UBoarCRTSettings::ResolveScreenClass(PC->ArchiveSelectionWidgetClass));

	if (!ArchiveSelectionWidget)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Archive] %s: ArchiveSelectionWidgetClassが未設定か生成できません。展示選択画面を省きます。"),
			*GetNameSafe(PC->GetClass()));
		return;
	}

	ArchiveSelectionWidget->TakeWidget();

	if (!ArchiveSelectionWidget->IsReadyForDisplay())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Archive] %s（%s.ArchiveSelectionWidgetClass）: WBPで Status / SlotsPanel / Grid / BackButton が未Bindです。展示選択画面を省きます。"),
			*GetNameSafe(ArchiveSelectionWidget->GetClass()), *GetNameSafe(PC->GetClass()));
		ArchiveSelectionWidget = nullptr;
		return;
	}

	ArchiveSelectionWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseArchiveDisplaySelection);
	bFacilityMenuOpen = true;
	bFacilityAddedUIContext = PC->UIMappingContext && !PC->OwnedMappingContexts.Contains(PC->UIMappingContext);
	if (bFacilityAddedUIContext)
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);

	PC->bIsGadgetModifierHeld = false;

	if (auto* ArchivePlayer = PC->GetBoarCharacter())
	{
		ArchivePlayer->StopDash();
		ArchivePlayer->StopJump();
		ArchivePlayer->StopGadgetUse();
		ArchivePlayer->SetMenuOpen(true);
		ArchivePlayer->GetCharacterMovement()->StopMovementImmediately();
	}

	PC->FlushPressedKeys();
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	ArchiveSelectionWidget->AddToViewport(BoarUILayer::Menu);
	PlayFlowSound(EBoarUISound::Open);
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(ArchiveSelectionWidget->TakeWidget());
	Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Input);
	PC->SetShowMouseCursor(true);
	ArchiveSelectionWidget->FocusInitialChoice();
}

void UBoarUIFlowComponent::CloseArchiveDisplaySelection()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!ArchiveSelectionWidget)
		return;

	PlayFlowSound(EBoarUISound::Cancel);
	ArchiveSelectionWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::CloseArchiveDisplaySelection);
	ArchiveSelectionWidget->RemoveFromParent();
	ArchiveSelectionWidget = nullptr;
	CloseFacilityMenuInput();
}

// 施設メニュー用に追加したContextを外し、押下状態をクリアして操作へ復帰します。
void UBoarUIFlowComponent::CloseFacilityMenuInput()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!bFacilityMenuOpen)
		return;

	bFacilityMenuOpen = false;

	if (bFacilityAddedUIContext)
		PC->RemoveOwnedMappingContext(PC->UIMappingContext);

	bFacilityAddedUIContext = false;

	if (auto* FacilityPlayer = PC->GetBoarCharacter())
		FacilityPlayer->SetMenuOpen(false);

	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);
	PC->FlushPressedKeys();
	FInputModeGameOnly Mode;
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(false);
}
