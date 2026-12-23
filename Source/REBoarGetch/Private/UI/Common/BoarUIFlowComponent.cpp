#include "UI/Common/BoarUIFlowComponent.h"
#include "REBoarGetch.h"
#include "UI/Common/BoarUILayers.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "Core/BoarGameMode.h"
#include "Core/BoarFacilityGameMode.h"
#include "UI/Menu/BoarPauseWidget.h"
#include "UI/Facility/BoarLoadoutWidget.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "UI/Menu/BoarSettingsWidget.h"
#include "UI/Menu/BoarControlsWidget.h"
#include "UI/Common/BoarConfirmationWidget.h"
#include "UI/Facility/BoarEncyclopediaWidget.h"
#include "UI/Facility/BoarArchiveSelectionWidget.h"
#include "UI/Menu/BoarLobbyWidget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "Tutorial/BoarGadgetLabTutorialComponent.h"

ABoarPlayerController* UBoarUIFlowComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

bool UBoarUIFlowComponent::BlocksGameplayInput() const
{
	// 画面の寿命に入力抑制を結び付け、子画面を閉じても親メニューの抑制は残す。
	// 停止型のTutorialも説明を読む間はGameplay入力を受け付けない（非停止型は移動・視点・ガジェットを妨げない）。
	return bFacilityMenuOpen || PauseWidget || SettingsWidget || ControlsWidget || EncyclopediaWidget || ArchiveSelectionWidget ||
		StageSelectionMenu || IsTutorialPausing();
}

bool UBoarUIFlowComponent::HasOpenMenu() const
{
	return bFacilityMenuOpen || PauseWidget || SettingsWidget || ControlsWidget || LoadoutWidget || EncyclopediaWidget
		|| ArchiveSelectionWidget || LobbyExitConfirmation || StageSelectionMenu;
}

bool UBoarUIFlowComponent::AcquirePause(EBoarPauseReason Reason)
{
	auto* PC = GetController();
	if (!PC)
		return false;
	if (HoldsPause(Reason))
		return true;

	if (HeldPauseReasons == EBoarPauseReason::None)
	{
		// UIFlowが取得していない停止（Editorの一時停止など）の上に重ねると、どちらが解除するか分からなくなる。
		if (UGameplayStatics::IsGamePaused(this) || !PC->SetPause(true))
			return false;
	}

	HeldPauseReasons |= Reason;
	return true;
}

bool UBoarUIFlowComponent::ReleasePause(EBoarPauseReason Reason, bool bKeepOnFailure)
{
	auto* PC = GetController();
	if (!HoldsPause(Reason))
		return true;

	HeldPauseReasons &= ~Reason;
	// 他の理由が残る間はWorldを止めたままにする（Tutorialを閉じても通常Pauseは続く、その逆も同じ）。
	if (HeldPauseReasons != EBoarPauseReason::None || !PC || !UGameplayStatics::IsGamePaused(this))
		return true;

	PC->SetPause(false);
	if (!UGameplayStatics::IsGamePaused(this))
		return true;

	// 別の停止要求が残るとSetPauseの戻り値だけでは復帰を判定できない。
	if (bKeepOnFailure)
		HeldPauseReasons |= Reason;

	UE_LOG(LogREBoarGetch, Warning, TEXT("[Pause] 停止を解除できませんでした（別の停止が残っています）。"));
	return false;
}

namespace
{
	/** 装備画面のモードを、強調対象の名前に入れるモード名へ変換します。 */
	FName GetLabModeFocusName(EBoarLabMode Mode)
	{
		switch (Mode)
		{
		case EBoarLabMode::Unlock:
			return BoarTutorialFocusTarget::LabModeUnlock;
		case EBoarLabMode::Test:
			return BoarTutorialFocusTarget::LabModeTest;
		default:
			return BoarTutorialFocusTarget::LabModeEquip;
		}
	}
}

void UBoarUIFlowComponent::SetLoadoutFocusTargets(bool bRegister)
{
	auto* PC = GetController();
	UBoarTutorialPresenterComponent* Presenter = PC ? PC->TutorialPresenter.Get() : nullptr;
	if (LoadoutWidget)
		LoadoutWidget->OnTutorialTargetsChanged.RemoveAll(this);

	// 強調は「装備画面」だけでなく「選ぶべき1項目」も指す。候補を選ぶ段階ではガジェットごとの項目（例：アミ）、
	// 候補を先に選んで装備先を待つ段階ではスロットの一覧を登録する。項目は表示（AddToViewport）後の今のものを使う。
	TArray<TPair<FName, TWeakObjectPtr<UWidget>>> Current;
	// 解放演出の表示中は強調を出さない（装備画面の項目も画面全体も対象から外す）。閉じた後の通知で登録し直す。
	const bool bRevealing = LoadoutWidget && LoadoutWidget->IsUnlockRevealActive();
	if (bRegister && !bRevealing && Presenter && LoadoutWidget)
	{
		FName PendingGadget;
		if (UWidget* Slots = LoadoutWidget->GetPendingSlotsTarget(PendingGadget))
		{
			Current.Emplace(BoarTutorialFocusTarget::LoadoutSlotsFor(PendingGadget), Slots);
		}
		else
		{
			// Gadget Labでは同じ候補一覧が「装備する」「解放する」「Test対象に選ぶ」に使われるので、今のモードを名前に入れて見分ける。
			EBoarLabMode LabMode = EBoarLabMode::Equip;
			TArray<TPair<EBoarLabMode, UWidget*>> OtherModes;
			const bool bLab = LoadoutWidget->GetLabModeTargets(LabMode, OtherModes);

			TArray<TPair<FName, UWidget*>> Entries;
			LoadoutWidget->GetCandidateEntries(Entries);
			for (const TPair<FName, UWidget*>& Entry : Entries)
				Current.Emplace(BoarTutorialFocusTarget::LoadoutLabGadget(GetLabModeFocusName(LabMode), Entry.Key), Entry.Value);

			// 今のモード以外へ切り替える項目も登録し、「まず解放を選ぼう」のようにモードの切り替えから案内できるようにする。
			if (bLab)
				for (const TPair<EBoarLabMode, UWidget*>& Mode : OtherModes)
					Current.Emplace(BoarTutorialFocusTarget::LoadoutLabMode(GetLabModeFocusName(Mode.Key)), Mode.Value);
		}
	}

	// 新しい対象を先に登録してから古い対象を外す。外したときに中断された強調は、最後の通知で優先度順に出し直す。
	bool bChanged = false;
	for (const TPair<FName, TWeakObjectPtr<UWidget>>& Entry : Current)
		if (!LoadoutItemTargets.Contains(Entry))
		{
			Presenter->RegisterFocusTarget(Entry.Key, Entry.Value.Get());
			bChanged = true;
		}
	for (const TPair<FName, TWeakObjectPtr<UWidget>>& Old : LoadoutItemTargets)
		if (Presenter && !Current.Contains(Old))
		{
			Presenter->UnregisterFocusTarget(Old.Key, Old.Value.Get());
			bChanged = true;
		}
	LoadoutItemTargets = MoveTemp(Current);

	if (!Presenter || !LoadoutWidget)
		return;

	if (bRegister)
	{
		if (bRevealing)
			Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::LoadoutMenu, LoadoutWidget);
		else
			Presenter->RegisterFocusTarget(BoarTutorialFocusTarget::LoadoutMenu, LoadoutWidget);
		LoadoutWidget->OnTutorialTargetsChanged.AddUObject(this, &UBoarUIFlowComponent::RefreshLoadoutFocusTargets);
		// 開いた直後の登録は呼び出し側がMenuの変化として通知する。画面の中での入れ替え・解放演出の開閉はここで通知する。
		if (bChanged || bRevealing != bLoadoutRevealHidden)
			NotifyTutorialMenuChanged();
		// 左上の目的は、解放演出を閉じてから次の段階へ進める。
		if (bLoadoutRevealHidden && !bRevealing && PC->GadgetLabTutorial)
			PC->GadgetLabTutorial->ReleaseObjectiveGuide();
		bLoadoutRevealHidden = bRevealing;
	}
	else
	{
		Presenter->UnregisterFocusTarget(BoarTutorialFocusTarget::LoadoutMenu, LoadoutWidget);
		bLoadoutRevealHidden = false;
	}
}

void UBoarUIFlowComponent::NotifyTutorialMenuChanged()
{
	auto* PC = GetController();
	if (PC && PC->TutorialPresenter)
		PC->TutorialPresenter->HandleMenuStateChanged();
	// 解放演出の途中でMenuごと閉じた場合・演出の無い構成でも、Menuを閉じれば目的を進める。
	if (PC && PC->GadgetLabTutorial && !HasOpenMenu())
		PC->GadgetLabTutorial->ReleaseObjectiveGuide();
}

bool UBoarUIFlowComponent::BeginTutorialPresentation(UUserWidget* Widget, bool bPauseGameplay, UInputMappingContext* ConfirmContext)
{
	auto* PC = GetController();
	if (!PC || !Widget || TutorialWidget)
		return false;

	if (bPauseGameplay && !AcquirePause(EBoarPauseReason::Tutorial))
		return false;

	TutorialWidget = Widget;
	bTutorialPauses = bPauseGameplay;

	// 確認入力（停止型の確認型だけ）はGameplay・UIの操作より高い優先度で足し、同じ一押しでInteract・ジャンプ・ガジェットが動かないよう消費させる。
	// 非停止型ではContextを渡されず、Mappingを作り直さない（Hold中のガジェット・移動を途切れさせない）。
	if (ConfirmContext && !PC->OwnedMappingContexts.Contains(ConfirmContext))
	{
		PC->AddOwnedMappingContext(ConfirmContext, BoarInputPriority::TutorialConfirm);
		TutorialConfirmContext = ConfirmContext;
	}

	if (bPauseGameplay)
	{
		// Pauseと同じく進行中のアクションを止め、押下状態を持ち越さない（時間が止まるので慣性の移動は残す）。
		SuspendGameplayForMenu(false, false);
		// 画面のどこをクリックしても閉じられるようカーソルを出す。ゲームパッドの○はEnhanced Input（停止中も有効）で受ける。
		if (PC->GetLocalPlayer())
			ApplyMenuInputMode(Widget, false);
	}

	// 非停止型は入力モード・Gameplay Mappingを変えない（移動・視点・Hold中のガジェットを壊さない）。
	return true;
}

void UBoarUIFlowComponent::EndTutorialPresentation(UUserWidget* Widget)
{
	auto* PC = GetController();
	if (!Widget || Widget != TutorialWidget)
		return;

	const bool bWasPausing = bTutorialPauses;
	TutorialWidget = nullptr;
	bTutorialPauses = false;

	if (PC && TutorialConfirmContext)
		PC->RemoveOwnedMappingContext(TutorialConfirmContext);
	TutorialConfirmContext = nullptr;

	if (!bWasPausing || !PC)
		return;

	// 説明中に押していたキーを復帰後のGameplayへ持ち越さない。
	RestoreGameplayInput(false);
	ReleasePause(EBoarPauseReason::Tutorial, false);

	// 引き継いだPause・Stage終了の画面・到着演出などが入力を持っている間は、その入力状態を上書きしない。
	if (!HasOpenMenu() && !PC->bGameplayInputBlocked && PC->GetLocalPlayer())
		ApplyGameInputMode();
}

bool UBoarUIFlowComponent::OpenPauseMenuFromTutorial(bool bOpenLoadout)
{
	if (!IsTutorialPausing() || PauseWidget)
		return false;

	{
		TGuardValue<bool> HandOffGuard(bTutorialHandOff, true);
		OpenPauseMenu();
	}

	if (!PauseWidget)
		return false;

	if (bOpenLoadout)
		OpenLoadoutMenu();

	return true;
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
		SuspendGameplayForMenu(false, true);
	}

	// Game入力とUI入力を両立させ、マウスとゲームパッドの両方で選択できるようにする。
	ApplyMenuInputMode(Menu, false);
	NotifyTutorialMenuChanged();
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

	RestoreGameplayInput(false);

	if (bLevelEnding)
	{
		// Level遷移・破棄中はGameplay入力を止めたままにし、次のLevelのBeginPlayで初期化させる。
		PC->bLevelTransitionRequested = true;
		return;
	}

	// 他のメニューが入力を必要としている間は、そのメニューの入力状態を上書きしない。
	if (BlocksGameplayInput())
		return;

	ApplyGameInputMode();
	NotifyTutorialMenuChanged();
}

void UBoarUIFlowComponent::SuspendGameplayForMenu(bool bMarkMenuOpen, bool bStopMovement)
{
	auto* PC = GetController();
	if (!PC)
		return;

	PC->bIsGadgetModifierHeld = false;

	if (auto* PlayerCharacter = PC->GetBoarCharacter())
	{
		PlayerCharacter->StopDash();
		PlayerCharacter->StopJump();
		PlayerCharacter->StopGadgetUse();

		if (bMarkMenuOpen)
			PlayerCharacter->SetMenuOpen(true);

		if (bStopMovement)
			PlayerCharacter->GetCharacterMovement()->StopMovementImmediately();
	}

	PC->FlushPressedKeys();
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
}

void UBoarUIFlowComponent::RestoreGameplayInput(bool bClearMenuOpen)
{
	auto* PC = GetController();
	if (!PC)
		return;

	if (bClearMenuOpen)
		if (auto* PlayerCharacter = PC->GetBoarCharacter())
			PlayerCharacter->SetMenuOpen(false);

	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);
	PC->FlushPressedKeys();
}

void UBoarUIFlowComponent::ApplyMenuInputMode(UUserWidget* Focus, bool bUIOnly)
{
	auto* PC = GetController();
	if (!PC || !Focus)
		return;

	if (bUIOnly)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Focus->TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	else
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Focus->TakeWidget());
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}

	PC->SetShowMouseCursor(true);
}

void UBoarUIFlowComponent::ApplyGameInputMode()
{
	auto* PC = GetController();
	if (!PC)
		return;

	FInputModeGameOnly Mode;
	PC->SetInputMode(Mode);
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
	// 表示側が先に片付けていなくても、Tutorialの停止理由・確認入力を次のLevelへ残さない。
	if (TutorialWidget)
		EndTutorialPresentation(TutorialWidget);
	if (bFacilityMenuOpen)
		CloseLoadoutMenu();

	CloseArchiveDisplaySelection();
	CloseEncyclopedia();
	CloseControlsMenu(true);
	CloseSettingsMenu();
	ResumeFromPause();
}

void UBoarUIFlowComponent::TogglePauseMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (PauseWidget || SettingsWidget || ControlsWidget || EncyclopediaWidget || ArchiveSelectionWidget)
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
	else if (ControlsWidget)
		CloseControlsMenu();
	else if (LobbyExitConfirmation)
		ResolveLobbyExit(false);
	else if (SettingsWidget)
		CloseSettingsMenu();
	else if (LoadoutWidget)
	{
		// 解放演出の表示中は、戻る入力は演出側（スキップ・確認）が受ける。装備画面ごと閉じない。
		if (!LoadoutWidget->IsUnlockRevealActive())
			CloseLoadoutMenu();
	}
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

	LoadoutWidget = CreateWidget<UBoarLoadoutWidget>(PC, PC->LoadoutWidgetClass);
	if (!LoadoutWidget)
		return;

	LoadoutWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseLoadoutMenu);
	PauseChildVisibility = PauseWidget->GetVisibility();
	PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	LoadoutWidget->AddToViewport(BoarUILayer::Loadout);
	PlayFlowSound(EBoarUISound::Open);

	// 既存UI入力ContextとPauseを維持し、戻る操作で親画面へ戻します。
	ApplyMenuInputMode(LoadoutWidget, false);
	LoadoutWidget->FocusInitialChoice();
	SetLoadoutFocusTargets(true);
	NotifyTutorialMenuChanged();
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

	EncyclopediaWidget = CreateWidget<UBoarEncyclopediaWidget>(PC, PC->EncyclopediaWidgetClass);
	if (!EncyclopediaWidget)
		return;

	EncyclopediaParent = ParentMenu;
	EncyclopediaReturnFocus = ReturnFocus;
	EncyclopediaParentVisibility = ParentMenu->GetVisibility();
	bEncyclopediaGameAndUI = PauseWidget || Cast<UBoarLobbyWidget>(ParentMenu);
	bEncyclopediaAddedUIContext = PC->UIMappingContext && !PC->OwnedMappingContexts.Contains(PC->UIMappingContext);
	if (bEncyclopediaAddedUIContext)
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);

	SuspendGameplayForMenu(true, true);

	EncyclopediaWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseEncyclopedia);
	ParentMenu->SetVisibility(ESlateVisibility::Collapsed);
	EncyclopediaWidget->AddToViewport(BoarUILayer::Encyclopedia);
	PlayFlowSound(EBoarUISound::Open);
	ApplyMenuInputMode(EncyclopediaWidget, false);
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
	RestoreGameplayInput(!PauseWidget);

	if (IsValid(EncyclopediaParent) && EncyclopediaParent->IsInViewport())
	{
		EncyclopediaParent->SetVisibility(EncyclopediaParentVisibility);
		ApplyMenuInputMode(EncyclopediaParent, !bEncyclopediaGameAndUI);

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

	SettingsWidget = CreateWidget<UBoarSettingsWidget>(PC, PC->SettingsWidgetClass);
	if (!SettingsWidget)
		return;

	SettingsParent = ParentMenu;
	SettingsReturnFocus = ReturnFocus;
	SettingsParentVisibility = ParentMenu->GetVisibility();
	SettingsWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseSettingsMenu);
	SettingsWidget->OnControlsRequested.AddUObject(this, &UBoarUIFlowComponent::HandleControlsRequested);
	ParentMenu->SetVisibility(ESlateVisibility::Collapsed);
	SettingsWidget->AddToViewport(BoarUILayer::Menu);

	// Pauseから開いたときはPauseと同じGame and UI（IMC_UIの戻るが効く）、Title・LobbyではUI Onlyのままにします。
	ApplyMenuInputMode(SettingsWidget, !PauseWidget);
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
	// 子画面の操作一覧を先に閉じる（親の設定画面と一緒に消えるので演出は省く）。
	CloseControlsMenu(true);
	SettingsWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::CloseSettingsMenu);
	SettingsWidget->OnControlsRequested.RemoveAll(this);
	SettingsWidget->RemoveFromParent();
	SettingsWidget = nullptr;

	if (IsValid(SettingsParent))
	{
		SettingsParent->SetVisibility(SettingsParentVisibility);
		ApplyMenuInputMode(SettingsParent, !PauseWidget);

		if (IsValid(SettingsReturnFocus))
			SettingsReturnFocus->SetUserFocus(PC);
	}

	SettingsParent = nullptr;
	SettingsReturnFocus = nullptr;
}

void UBoarUIFlowComponent::HandleControlsRequested(UWidget* ReturnFocus, bool bGamepad)
{
	OpenControlsMenu(SettingsWidget, ReturnFocus, bGamepad);
}

void UBoarUIFlowComponent::OpenControlsMenu(UUserWidget* ParentMenu, UWidget* ReturnFocus, bool bGamepad)
{
	auto* PC = GetController();
	if (!PC || !PC->IsLocalController() || !ParentMenu || ParentMenu != SettingsWidget || ControlsWidget || EncyclopediaWidget
		|| !PC->ControlsWidgetClass || PC->bLevelTransitionRequested)
		return;

	ControlsWidget = CreateWidget<UBoarControlsWidget>(PC, PC->ControlsWidgetClass);
	if (!ControlsWidget)
		return;

	ControlsParent = ParentMenu;
	ControlsReturnFocus = ReturnFocus;
	ControlsParentVisibility = ParentMenu->GetVisibility();
	ControlsWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::HandleControlsClosed);
	ParentMenu->SetVisibility(ESlateVisibility::Collapsed);
	ControlsWidget->AddToViewport(BoarUILayer::Menu);
	ControlsWidget->Open(bGamepad);

	// 設定画面と同じ入力モード（PauseならGame and UIで「戻る」「Pause」が効く）。停止理由・Mapping Contextは変えない。
	ApplyMenuInputMode(ControlsWidget, !PauseWidget);
	ControlsWidget->SetKeyboardFocus();
	PlayFlowSound(EBoarUISound::Open);
}

void UBoarUIFlowComponent::HandleControlsClosed()
{
	CloseControlsMenu(false);
}

void UBoarUIFlowComponent::CloseControlsMenu(bool bImmediate)
{
	auto* PC = GetController();
	if (!ControlsWidget)
		return;

	PlayFlowSound(EBoarUISound::Cancel);
	ControlsWidget->OnClosed.RemoveDynamic(this, &UBoarUIFlowComponent::HandleControlsClosed);
	ControlsWidget->Dismiss(bImmediate);
	ControlsWidget = nullptr;

	// 親（設定画面）の表示は必ず戻す。入力モードとFocusは、親がまだ画面にあるときだけ戻す。
	if (IsValid(ControlsParent))
		ControlsParent->SetVisibility(ControlsParentVisibility);
	if (PC && IsValid(ControlsParent) && ControlsParent->IsInViewport())
	{
		ApplyMenuInputMode(ControlsParent, !PauseWidget);
		if (IsValid(ControlsReturnFocus))
			ControlsReturnFocus->SetUserFocus(PC);
	}

	ControlsParent = nullptr;
	ControlsReturnFocus = nullptr;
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
	SetLoadoutFocusTargets(false);
	LoadoutWidget->RemoveFromParent();
	LoadoutWidget = nullptr;

	if (bFacilityMenuOpen)
	{
		CloseFacilityMenuInput();
		return;
	}

	if (PauseWidget)
	{
		PauseWidget->SetVisibility(PauseChildVisibility);
		PauseWidget->FocusLoadoutChoice();
	}

	NotifyTutorialMenuChanged();
}

void UBoarUIFlowComponent::OpenPauseMenu()
{
	auto* PC = GetController();
	if (!PC)
		return;

	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;

	// Lobby/Title、終了演出、他のPauseとの競合、および多重生成を防ぎます。
	// 停止型Tutorialの表示中は、説明側からの引継ぎ（OpenPauseMenuFromTutorial）でだけ開きます。
	// 非停止型の説明は表示中でも開け、説明は表示側が中断して表示待ちへ戻します。
	const bool bPausedByOthers = UGameplayStatics::IsGamePaused(this) && HeldPauseReasons == EBoarPauseReason::None;
	if (!PC->IsLocalController() || PauseWidget || !PC->PauseWidgetClass || PC->bGameplayInputBlocked ||
		StageSelectionMenu || PC->bLevelTransitionRequested ||
		!Mode || !Mode->CanAdvanceStage() || bPausedByOthers || (IsTutorialPausing() && !bTutorialHandOff))
		return;

	auto* Widget = CreateWidget<UBoarPauseWidget>(PC, PC->PauseWidgetClass);
	if (!Widget)
		return;
	// Tutorialの停止中に開く場合も、Pause Menuの停止理由を先に取得しておく（Tutorialを閉じても途切れない）。
	if (!AcquirePause(EBoarPauseReason::PauseMenu))
		return;

	PauseWidget = Widget;
	PlayFlowSound(EBoarUISound::Open);

	// 旧BPは入口の判定で保護し、専用Context設定済みの画面だけ切り替えます。
	if (PC->GlobalMappingContext && PC->UIMappingContext)
	{
		PC->RemoveOwnedMappingContext(PC->DefaultMappingContext);
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);
	}

	// 押下状態を持ち越さず、既存のアクション終了経路を使用します（時間が止まるので慣性の移動は残します）。
	SuspendGameplayForMenu(true, false);
	Widget->AddToViewport(BoarUILayer::PauseMenu);
	ApplyMenuInputMode(Widget, false);
	Widget->FocusInitialChoice();

	// Menu強調（Tutorial C）の対象。座標ではなくWidgetを渡し、表示側が現在の位置を追う。
	if (PC->TutorialPresenter)
	{
		PC->TutorialPresenter->RegisterFocusTarget(BoarTutorialFocusTarget::PauseLoadout, Widget->GetLoadoutButton());
		PC->TutorialPresenter->RegisterFocusTarget(BoarTutorialFocusTarget::PauseSettings, Widget->GetSettingsButton());
	}

	NotifyTutorialMenuChanged();
}

void UBoarUIFlowComponent::ResumeFromPause()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PauseWidget || bResumingPause)
		return;

	// 別の停止要求が残るとSetPauseの戻り値だけでは復帰を判定できない。操作できる画面を残す。
	TGuardValue<bool> ResumeGuard(bResumingPause, true);
	// Pause Menuの停止理由だけを解放する。停止型Tutorialが残っていればWorldは止まったまま。
	if (!ReleasePause(EBoarPauseReason::PauseMenu, true))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Pause] 停止が続いているためメニューを維持します。"));
		return;
	}

	PlayFlowSound(EBoarUISound::Close);
	TGuardValue<int32> MuteGuard(UISoundMute, UISoundMute + 1);
	CloseEncyclopedia();
	RemoveLobbyExitConfirmation();
	CloseSettingsMenu();
	CloseLoadoutMenu();
	if (PC->TutorialPresenter)
	{
		PC->TutorialPresenter->UnregisterFocusTarget(BoarTutorialFocusTarget::PauseLoadout, PauseWidget->GetLoadoutButton());
		PC->TutorialPresenter->UnregisterFocusTarget(BoarTutorialFocusTarget::PauseSettings, PauseWidget->GetSettingsButton());
	}
	PauseWidget->RemoveFromParent();
	PauseWidget = nullptr;
	PC->RemoveOwnedMappingContext(PC->UIMappingContext);
	PC->AddOwnedMappingContext(PC->DefaultMappingContext, BoarInputPriority::Default);
	RestoreGameplayInput(true);

	// 停止型Tutorialが残る場合は、その説明へ入力を戻す（Gameplayはまだ再開しない）。
	if (IsTutorialPausing() && PC->GetLocalPlayer())
		ApplyMenuInputMode(TutorialWidget, false);
	else
		ApplyGameInputMode();

	NotifyTutorialMenuChanged();
}

void UBoarUIFlowComponent::LeaveStageFromPause()
{
	auto* PC = GetController();
	if (!PC)
		return;
	if (!PauseWidget || SettingsWidget || LoadoutWidget || LobbyExitConfirmation || !PC->LobbyExitConfirmationClass ||
		PC->GetLobbyLevel().IsNull() || PC->bLevelTransitionRequested)
		return;

	LobbyExitConfirmation = CreateWidget<UBoarConfirmationWidget>(PC, PC->LobbyExitConfirmationClass);
	if (!LobbyExitConfirmation)
		return;

	LobbyExitConfirmation->OnDecision.AddUniqueDynamic(this, &UBoarUIFlowComponent::ResolveLobbyExit);
	PauseChildVisibility = PauseWidget->GetVisibility();
	PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	LobbyExitConfirmation->AddToViewport(BoarUILayer::Confirmation);
	PlayFlowSound(EBoarUISound::Open);
	ApplyMenuInputMode(LobbyExitConfirmation, false);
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

	if (bConfirmed && !PC->GetLobbyLevel().IsNull())
		ResumeFromPause();

	// キャンセル時と解除失敗時は、確認画面の下で隠していた親画面に操作を戻す。
	if (PauseWidget)
	{
		PauseWidget->SetVisibility(PauseChildVisibility);
		ApplyMenuInputMode(PauseWidget, false);
		PauseWidget->FocusLobbyChoice();
		return;
	}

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

		EncyclopediaWidget = CreateWidget<UBoarEncyclopediaWidget>(PC, PC->EncyclopediaWidgetClass);
		if (!EncyclopediaWidget)
			return;

		EncyclopediaWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseEncyclopedia);
		Menu = EncyclopediaWidget;
	}
	else
	{
		if (!PC->LoadoutWidgetClass)
			return;

		LoadoutWidget = CreateWidget<UBoarLoadoutWidget>(PC, PC->LoadoutWidgetClass);
		if (!LoadoutWidget)
			return;

		LoadoutWidget->SetLabContext(true);
		// 初見のTutorialが目的（解放・装備・Test対象の選択）を持っていれば、そのタブで開く。既定は装備。
		const FName Purpose = PC->GadgetLabTutorial ? PC->GadgetLabTutorial->GetRequestedLoadoutMode() : NAME_None;
		LoadoutWidget->SetInitialLabMode(Purpose == BoarTutorialFocusTarget::LabModeUnlock ? EBoarLabMode::Unlock
				: Purpose == BoarTutorialFocusTarget::LabModeTest ? EBoarLabMode::Test
				: EBoarLabMode::Equip);
		LoadoutWidget->OnClosed.AddUniqueDynamic(this, &UBoarUIFlowComponent::CloseLoadoutMenu);
		Menu = LoadoutWidget;
	}

	bFacilityMenuOpen = true;
	bFacilityAddedUIContext = PC->UIMappingContext && !PC->OwnedMappingContexts.Contains(PC->UIMappingContext);
	if (bFacilityAddedUIContext)
		PC->AddOwnedMappingContext(PC->UIMappingContext, BoarInputPriority::UI);

	SuspendGameplayForMenu(true, true);
	Menu->AddToViewport(BoarUILayer::Menu);
	ApplyMenuInputMode(Menu, false);

	if (bArchive)
		EncyclopediaWidget->FocusInitialChoice();
	else
		LoadoutWidget->FocusInitialChoice();

	if (!bArchive)
		SetLoadoutFocusTargets(true);
	NotifyTutorialMenuChanged();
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
		ArchiveSelectionWidget = CreateWidget<UBoarArchiveSelectionWidget>(PC, PC->ArchiveSelectionWidgetClass);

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

	SuspendGameplayForMenu(true, true);
	ArchiveSelectionWidget->AddToViewport(BoarUILayer::Menu);
	PlayFlowSound(EBoarUISound::Open);
	// 展示選択は決定・戻る・削除・スロット切替をすべて画面側のキー処理で受けるため、ゲーム側へ入力を通さないUI Onlyにします。
	ApplyMenuInputMode(ArchiveSelectionWidget, true);
	ArchiveSelectionWidget->FocusInitialChoice();
	NotifyTutorialMenuChanged();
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
	RestoreGameplayInput(true);
	ApplyGameInputMode();
	NotifyTutorialMenuChanged();
}
