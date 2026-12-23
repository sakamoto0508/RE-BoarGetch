#include "UI/Menu/BoarControlsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBoxSlot.h"
#include "InputMappingContext.h"
#include "Player/BoarPlayerController.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIInput.h"
#include "UI/CRT/BoarCRTScreen.h"
#include "UI/CRT/BoarCRTSettings.h"

namespace
{
	// Unity Buildで説明Widgetの同名の補助関数と同じ翻訳単位になっても衝突しないよう、画面固有の名前にしています。
	float ControlsClamp01(float Value) { return FMath::Clamp(Value, 0.f, 1.f); }
	float ControlsEaseOut(float Value) { Value = 1.f - ControlsClamp01(Value); return 1.f - Value * Value * Value; }

	/** 枠が上下に開く前・閉じた後の、1本の線に見える高さの比率。 */
	constexpr float LineScale = 0.035f;
	/** 行と行の間隔（px）。 */
	constexpr float RowSpacing = 6.f;

	bool IsGamepadTabKey(const FKey& Key)
	{
		return Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left;
	}

	bool IsKeyboardTabKey(const FKey& Key)
	{
		return Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right;
	}

	int32 GetScrollDirection(const FKey& Key)
	{
		if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_RightStick_Up)
			return -1;
		if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Gamepad_RightStick_Down)
			return 1;
		return 0;
	}
}

void UBoarControlsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// タブ・戻るのキーをこの画面で受けるため、画面そのものがFocusを持つ。タブのボタンはFocusを奪わない（マウス専用）。
	SetIsFocusable(true);

	if (GamepadTab)
		GamepadTab->OnClicked.AddUniqueDynamic(this, &UBoarControlsWidget::HandleGamepadTabClicked);
	if (KeyboardTab)
		KeyboardTab->OnClicked.AddUniqueDynamic(this, &UBoarControlsWidget::HandleKeyboardTabClicked);
	if (BackButton)
		BackButton->OnClicked.AddUniqueDynamic(this, &UBoarControlsWidget::RequestClose);

	BuildRows();
	RefreshTabs();
	RefreshLabels();
	RefreshBackHint();
	ApplyFx();
}

void UBoarControlsWidget::NativeDestruct()
{
	if (GamepadTab)
		GamepadTab->OnClicked.RemoveDynamic(this, &UBoarControlsWidget::HandleGamepadTabClicked);
	if (KeyboardTab)
		KeyboardTab->OnClicked.RemoveDynamic(this, &UBoarControlsWidget::HandleKeyboardTabClicked);
	if (BackButton)
		BackButton->OnClicked.RemoveDynamic(this, &UBoarControlsWidget::RequestClose);

	Phase = EPhase::Hidden;
	Super::NativeDestruct();
}

void UBoarControlsWidget::Open(bool bGamepad)
{
	bShowingGamepad = bGamepad;
	bLastInputGamepad = bGamepad;
	SetVisibility(ESlateVisibility::Visible);
	Phase = EPhase::Intro;
	PhaseAge = 0.f;
	SwitchAge = -1.f;

	BuildRows();
	RefreshTabs();
	RefreshLabels();
	RefreshBackHint();
	if (ContentScroll)
		ContentScroll->ScrollToStart();

	if (ManualScreen && Fx.SignalStrength > 0.f)
		ManualScreen->PlaySignal(EBoarCRTSignal::Transition, Fx.SignalStrength);
	ApplyFx();
}

void UBoarControlsWidget::SelectDevice(bool bGamepad)
{
	if (bShowingGamepad == bGamepad)
		return;

	bShowingGamepad = bGamepad;
	RefreshTabs();
	RefreshLabels();
	// 本文の差し替えを短い信号の乱れで見せる（閲覧中の本文は揺らさない）。
	if (Phase == EPhase::Stable || Phase == EPhase::Intro)
		SwitchAge = 0.f;
	ApplyFx();
}

void UBoarControlsWidget::RequestClose()
{
	if (Phase == EPhase::Outro || Phase == EPhase::Hidden)
		return;

	OnClosed.Broadcast();
}

void UBoarControlsWidget::Dismiss(bool bImmediate)
{
	// 閉じた瞬間から入力を受けない（終了演出の間のクリックを背後の画面へも通さない）。
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (bImmediate || Fx.OutroDuration <= 0.f || Phase == EPhase::Hidden)
	{
		Phase = EPhase::Hidden;
		RemoveFromParent();
		return;
	}

	Phase = EPhase::Outro;
	PhaseAge = 0.f;
	SwitchAge = -1.f;
}

FText UBoarControlsWidget::GetEntryInputLabel(int32 Index, bool bGamepad) const
{
	if (!Entries.IsValidIndex(Index))
		return FText::GetEmpty();

	TArray<const UInputMappingContext*> Contexts;
	GetMappingContexts(Contexts);
	const FBoarControlsEntry& Entry = Entries[Index];
	TArray<const UInputAction*> Actions;
	for (const TObjectPtr<UInputAction>& Action : Entry.Actions)
		Actions.Add(Action);
	return UBoarInputDisplayLibrary::FormatControlLabel(Actions, Entry.HoldAction, Contexts, bGamepad);
}

void UBoarControlsWidget::GetMappingContexts(TArray<const UInputMappingContext*>& OutContexts) const
{
	// 開いたControllerがGameplay用ならその設定、Titleなどでは参照元のClass Defaultsを使う。
	// どちらも「今有効なContext」ではなく設定されたContextの定義なので、Pause・Titleでも空欄にならない。
	if (const auto* Player = Cast<ABoarPlayerController>(GetOwningPlayer()))
	{
		Player->GetInputDisplayContexts(OutContexts);
		return;
	}

	if (MappingSource)
		GetDefault<ABoarPlayerController>(MappingSource)->GetInputDisplayContexts(OutContexts);
}

void UBoarControlsWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (Phase == EPhase::Hidden || Phase == EPhase::Stable && SwitchAge < 0.f)
		return;

	PhaseAge += DeltaTime;
	if (SwitchAge >= 0.f)
	{
		SwitchAge += DeltaTime;
		if (SwitchAge >= Fx.SwitchDuration)
			SwitchAge = -1.f;
	}

	if (Phase == EPhase::Intro && PhaseAge >= Fx.IntroDuration)
		Phase = EPhase::Stable;

	if (Phase == EPhase::Outro && PhaseAge >= Fx.OutroDuration)
	{
		Phase = EPhase::Hidden;
		RemoveFromParent();
		return;
	}

	ApplyFx();
}

void UBoarControlsWidget::ApplyFx()
{
	float Open = 1.f;
	float Content = 1.f;
	float Scan = 0.f;
	float ScanWidth = 1.f;
	float Jitter = 0.f;
	float Backdrop = 1.f;

	if (Phase == EPhase::Intro)
	{
		const float T = Fx.IntroDuration > 0.f ? PhaseAge / Fx.IntroDuration : 1.f;
		// 線が伸びる → 枠が上下に開く → 本文が安定、の順。最初の3割だけ水平に乱す。
		ScanWidth = FMath::Max(0.02f, ControlsEaseOut(T / 0.35f));
		Open = FMath::Lerp(LineScale, 1.f, ControlsEaseOut((T - 0.25f) / 0.5f));
		Content = ControlsClamp01((T - 0.5f) / 0.5f);
		Scan = 1.f - ControlsClamp01((T - 0.6f) / 0.4f);
		Jitter = T < 0.3f ? FMath::Sin(PhaseAge * 140.f) * Fx.NoiseOffset * (1.f - T / 0.3f) : 0.f;
		Backdrop = ControlsClamp01(T / 0.5f);
	}
	else if (Phase == EPhase::Outro)
	{
		const float T = Fx.OutroDuration > 0.f ? PhaseAge / Fx.OutroDuration : 1.f;
		// 本文が消え、枠が1本の線へ潰れ、残光が縮む（信号の切断）。
		Content = 1.f - ControlsClamp01(T / 0.35f);
		Open = FMath::Lerp(1.f, LineScale, ControlsEaseOut((T - 0.2f) / 0.5f));
		Scan = ControlsClamp01((T - 0.3f) / 0.2f) * (1.f - ControlsClamp01((T - 0.75f) / 0.25f));
		ScanWidth = 1.f - ControlsEaseOut((T - 0.6f) / 0.4f) * 0.98f;
		Backdrop = 1.f - ControlsClamp01(T);
	}

	if (SwitchAge >= 0.f && Fx.SwitchDuration > 0.f)
	{
		// タブ切替：本文が一瞬暗くなり、水平にずれてから戻る。
		const float T = SwitchAge / Fx.SwitchDuration;
		Content *= FMath::Lerp(0.25f, 1.f, ControlsEaseOut(T));
		Jitter += FMath::Sin(SwitchAge * 160.f) * Fx.NoiseOffset * (1.f - T);
		Scan = FMath::Max(Scan, 0.6f * (1.f - T));
	}

	if (ManualBody)
		ManualBody->SetRenderScale(FVector2D(1.f, Open));
	if (ManualContent)
	{
		ManualContent->SetRenderOpacity(Content);
		ManualContent->SetRenderTranslation(FVector2D(Jitter, 0.f));
	}
	if (ManualScanLine)
	{
		ManualScanLine->SetRenderOpacity(Scan);
		ManualScanLine->SetRenderScale(FVector2D(ScanWidth, 1.f));
	}
	if (ManualBackdrop)
		ManualBackdrop->SetRenderOpacity(Backdrop);
}

FReply UBoarControlsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	// 戻る操作の表記だけを最後に使った機器へ合わせる。タブは手動の選択を優先し、ここでは変えない。
	const bool bGamepad = KeyEvent.GetKey().IsGamepadKey();
	if (bGamepad != bLastInputGamepad)
	{
		bLastInputGamepad = bGamepad;
		RefreshBackHint();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

FReply UBoarControlsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (Phase == EPhase::Outro || Phase == EPhase::Hidden)
		return FReply::Handled();

	// 戻る（×・Esc）はこの画面で受けて消費する。同じ押下が親画面やGameplayへ届いて二重に閉じないため。
	if (BoarUIInput::IsBack(Key))
	{
		if (!KeyEvent.IsRepeat())
			RequestClose();
		return FReply::Handled();
	}

	if (IsGamepadTabKey(Key))
	{
		SelectDevice(true);
		return FReply::Handled();
	}
	if (IsKeyboardTabKey(Key))
	{
		SelectDevice(false);
		return FReply::Handled();
	}
	if (Key == EKeys::Tab && !KeyEvent.IsRepeat())
	{
		SelectDevice(!bShowingGamepad);
		return FReply::Handled();
	}

	if (const int32 Direction = GetScrollDirection(Key))
	{
		if (ContentScroll)
			ContentScroll->SetScrollOffset(FMath::Clamp(ContentScroll->GetScrollOffset() + Direction * Fx.ScrollStep, 0.f,
				ContentScroll->GetScrollOffsetOfEnd()));
		return FReply::Handled();
	}

	// 決定キーなどは閲覧専用の画面では何もしないが、背後の画面（PRESS STARTなど）へは渡さない。
	if (BoarUIInput::IsConfirm(Key))
		return FReply::Handled();

	// それ以外（Pause・オプションのキーなど）は開いた元の画面の戻る処理へ任せる。
	return Super::NativeOnKeyDown(Geometry, KeyEvent);
}

FReply UBoarControlsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (bLastInputGamepad)
	{
		bLastInputGamepad = false;
		RefreshBackHint();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, MouseEvent);
}

FReply UBoarControlsWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	// 何も無い場所のクリックもここで止め、背後の画面やGameplay（ガジェット）へ通さない。Focusはこの画面に残す。
	return FReply::Handled();
}

void UBoarControlsWidget::HandleGamepadTabClicked() { SelectDevice(true); }

void UBoarControlsWidget::HandleKeyboardTabClicked() { SelectDevice(false); }

UPanelWidget* UBoarControlsWidget::GetList(EBoarControlsCategory Category) const
{
	switch (Category)
	{
	case EBoarControlsCategory::Movement: return MovementList;
	case EBoarControlsCategory::Gadget: return GadgetList;
	case EBoarControlsCategory::System: return SystemList;
	}
	return nullptr;
}

void UBoarControlsWidget::BuildRows()
{
	if (bRowsBuilt || !RowClass || !WidgetTree)
		return;

	bRowsBuilt = true;
	Rows.Reset();
	for (const FBoarControlsEntry& Entry : Entries)
	{
		FRowParts& Parts = Rows.AddDefaulted_GetRef();
		UPanelWidget* List = GetList(Entry.Category);
		UUserWidget* Row = List ? CreateWidget<UUserWidget>(this, RowClass) : nullptr;
		if (!Row)
			continue;

		UWidgetTree* RowTree = Row->WidgetTree;
		if (auto* Name = RowTree ? Cast<UTextBlock>(RowTree->FindWidget(TEXT("NameText"))) : nullptr)
			Name->SetText(Entry.Label);
		if (auto* Note = RowTree ? Cast<UTextBlock>(RowTree->FindWidget(TEXT("NoteText"))) : nullptr)
		{
			Note->SetText(Entry.Note);
			Note->SetVisibility(Entry.Note.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
		Parts.Key = RowTree ? Cast<UTextBlock>(RowTree->FindWidget(TEXT("KeyText"))) : nullptr;
		Parts.Chip = RowTree ? RowTree->FindWidget(TEXT("KeyChip")) : nullptr;
		Row->SetVisibility(ESlateVisibility::HitTestInvisible);

		if (auto* RowSlot = Cast<UVerticalBoxSlot>(List->AddChild(Row)))
		{
			RowSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
			RowSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}
}

void UBoarControlsWidget::RefreshLabels()
{
	TArray<const UInputMappingContext*> Contexts;
	GetMappingContexts(Contexts);

	for (int32 Index = 0; Index < Rows.Num() && Index < Entries.Num(); ++Index)
	{
		const FBoarControlsEntry& Entry = Entries[Index];
		TArray<const UInputAction*> Actions;
		for (const TObjectPtr<UInputAction>& Action : Entry.Actions)
			Actions.Add(Action);

		const bool bAssigned = UBoarInputDisplayLibrary::HasControlKeys(Actions, Entry.HoldAction, Contexts, bShowingGamepad);
		if (UTextBlock* Key = Rows[Index].Key.Get())
		{
			Key->SetText(UBoarInputDisplayLibrary::FormatControlLabel(Actions, Entry.HoldAction, Contexts, bShowingGamepad));
			Key->SetColorAndOpacity(bAssigned ? KeyColor : UnassignedColor);
		}
		// 未設定の表記は枠を弱め、割り当てのある操作と見分けられるようにする。
		if (UWidget* Chip = Rows[Index].Chip.Get())
			Chip->SetRenderOpacity(bAssigned ? 1.f : 0.45f);
	}
}

void UBoarControlsWidget::RefreshTabs()
{
	// 色だけでなく、塗り（形）と三角マーカーの有無でも選択中を示す。
	auto Apply = [this](bool bSelected, UWidget* Fill, UWidget* Marker, UTextBlock* Label)
	{
		const ESlateVisibility Shown = bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		if (Fill)
			Fill->SetVisibility(Shown);
		if (Marker)
			Marker->SetVisibility(Shown);
		if (Label)
			Label->SetColorAndOpacity(bSelected ? SelectedTabColor : NormalTabColor);
	};
	Apply(bShowingGamepad, GamepadTabSelected, GamepadTabMarker, GamepadTabLabel);
	Apply(!bShowingGamepad, KeyboardTabSelected, KeyboardTabMarker, KeyboardTabLabel);
}

void UBoarControlsWidget::RefreshBackHint()
{
	if (BackKeyText)
		BackKeyText->SetText(UBoarInputDisplayLibrary::GetKeyLabel(bLastInputGamepad ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Escape));
}
