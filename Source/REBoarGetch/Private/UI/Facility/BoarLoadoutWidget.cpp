#include "UI/Facility/BoarLoadoutWidget.h"
#include "REBoarGetch.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIInput.h"
#include "UI/Facility/BoarLoadoutEntry.h"
#include "UI/Facility/BoarGadgetPortraitImage.h"
#include "UI/Facility/BoarGadgetPreviewImage.h"
#include "UI/Facility/BoarGadgetUnlockRevealWidget.h"
#include "UI/Common/BoarUILayers.h"
#include "Engine/World.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "Player/BoarPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"

namespace
{
	/** 状態表示の文字色：エラー（赤）／通常（水色）。 */
	const FLinearColor StatusErrorColor(1.f, .2f, .15f);
	const FLinearColor StatusNormalColor(.6f, .9f, 1.f);

	/** タブの切り替えの入力：ゲームパッドはL1・R1、キーボードはTab（Shift+Tabで前へ）。決定・戻るはBoarUIInputの割り当て。 */
	int32 GetTabDirection(const FKeyEvent& Event)
	{
		const FKey Key = Event.GetKey();
		if (Key == EKeys::Gamepad_LeftShoulder)
			return -1;
		if (Key == EKeys::Gamepad_RightShoulder)
			return 1;
		if (Key == EKeys::Tab)
			return Event.IsShiftDown() ? -1 : 1;
		return 0;
	}

	void SetCollapsed(UWidget* Widget, bool bCollapsed)
	{
		if (Widget)
			Widget->SetVisibility(bCollapsed ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UBoarLoadoutWidget::SetInitialLabMode(EBoarLabMode Mode)
{
	InitialLabMode = static_cast<int32>(Mode);
}

// 名前指定のWidgetを接続し、Presenterの表示データと通知から装備画面を組み立てます。
void UBoarLoadoutWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!WidgetTree)
		return;

	auto Find = [this](FName Name) { return WidgetTree->FindWidget(Name); };
	SlotsPanel = Cast<UPanelWidget>(Find(SlotsPanelName));
	CandidatesPanel = Cast<UPanelWidget>(Find(CandidatesPanelName));
	TabsPanel = Cast<UPanelWidget>(Find(TabsPanelName));
	TabBar = Find(TabBarWidgetName);
	TabPrevKey = Cast<UTextBlock>(Find(TabPrevKeyWidgetName));
	TabNextKey = Cast<UTextBlock>(Find(TabNextKeyWidgetName));
	Heading = Cast<UTextBlock>(Find(HeadingWidgetName));
	Guide = Cast<UTextBlock>(Find(GuideWidgetName));
	SlotsArea = Find(SlotsAreaWidgetName);
	InfoArea = Find(InfoAreaWidgetName);
	InfoTitle = Cast<UTextBlock>(Find(InfoTitleWidgetName));
	InfoBody = Cast<UTextBlock>(Find(InfoBodyWidgetName));
	PreviewImage = Cast<UBoarGadgetPreviewImage>(Find(PreviewImageWidgetName));
	PreviewCaption = Cast<UTextBlock>(Find(PreviewCaptionWidgetName));
	PreviewNoSignal = Cast<UTextBlock>(Find(PreviewNoSignalWidgetName));
	CandidatesCaption = Cast<UTextBlock>(Find(CandidatesCaptionWidgetName));
	DetailName = Cast<UTextBlock>(Find(DetailNameWidgetName));
	DetailRole = Cast<UTextBlock>(Find(DetailRoleWidgetName));
	DetailState = Cast<UTextBlock>(Find(DetailStateWidgetName));
	DetailDescription = Cast<UTextBlock>(Find(DetailDescriptionWidgetName));
	DetailIcon = Cast<UImage>(Find(DetailIconWidgetName));
	PortraitBadge = Cast<UTextBlock>(Find(PortraitBadgeWidgetName));
	PortraitLock = Find(PortraitLockWidgetName);
	Status = Cast<UTextBlock>(Find(StatusWidgetName));
	BackButton = Cast<UButton>(Find(BackButtonName));
	if (BackButton)
	{
		BackButton->OnClicked.AddUniqueDynamic(this, &UBoarLoadoutWidget::Close);
		BackButton->OnHovered.AddUniqueDynamic(this, &UBoarLoadoutWidget::FocusBack);
	}

	if (const auto* BoarPC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		bGamepadLabels = BoarPC->WasLastInputGamepad();

	Presenter = NewObject<UBoarLoadoutPresenter>(this);
	Presenter->SetTexts(Texts);
	const bool bReady = Presenter->Initialize(GetOwningPlayer(), bRequestedLabContext);
	if (!bReady || !EntryClass || !SlotsPanel || !CandidatesPanel)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Loadout] %s: 装備画面を作れません（進行・装備の接続=%d EntryClass=%d SlotsPanel=%d CandidatesPanel=%d）。"),
			*GetName(), bReady ? 1 : 0, EntryClass ? 1 : 0, SlotsPanel ? 1 : 0, CandidatesPanel ? 1 : 0);
		SetCollapsed(TabBar, true);
		RefreshInputLabels();
		SetStatus(Texts.Unavailable, true);
		return;
	}

	// 最初に開くタブ（Tutorialが目的を持っているときはそのタブ）。Lab以外では装備だけなので無視される。
	if (InitialLabMode != 0)
		Presenter->ChooseLabMode(InitialLabMode);

	SlotsPanel->ClearChildren();
	SlotEntries.Reset();
	LabModeEntries.Reset();

	for (int32 Index = 0; Index < Presenter->GetSlotCount(); ++Index)
	{
		auto* Entry = CreateWidget<UBoarLoadoutEntry>(GetOwningPlayer(), EntryClass);
		if (!Entry)
			continue;

		Entry->UseCompactLabRow();
		Entry->OnChosen.AddUniqueDynamic(this, &UBoarLoadoutWidget::ChooseSlot);
		Entry->OnFocused.AddUniqueDynamic(this, &UBoarLoadoutWidget::PreviewSlot);
		SlotsPanel->AddChild(Entry);
		SlotEntries.Add(Entry);
	}

	Presenter->OnSlotsChanged.AddUniqueDynamic(this, &UBoarLoadoutWidget::RefreshSlots);

	// タブは研究所だけ。装備枠の一覧とは別の欄に並べ、Pauseの装備画面には出さない。
	if (TabsPanel)
		TabsPanel->ClearChildren();
	if (Presenter->IsLabContext() && TabsPanel)
	{
		for (int32 I = 0; I < UBoarLoadoutPresenter::LabModeCount; ++I)
		{
			auto* E = CreateWidget<UBoarLoadoutEntry>(GetOwningPlayer(), EntryClass);
			if (!E)
				continue;

			if (auto* TabSlot = Cast<UHorizontalBoxSlot>(TabsPanel->AddChild(E)))
			{
				TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				TabSlot->SetPadding(FMargin(6.f, 0.f));
			}
			E->UseCompactLabRow();
			E->OnChosen.AddUniqueDynamic(this, &UBoarLoadoutWidget::ChooseLabMode);
			LabModeEntries.Add(E);
		}
	}
	SetCollapsed(TabBar, !Presenter->IsLabContext());

	Presenter->OnCandidatesChanged.AddUniqueDynamic(this, &UBoarLoadoutWidget::RebuildCandidates);
	RefreshSlots();
	RebuildCandidates();
	RefreshTabView();
	RefreshInputLabels();
	SetStatus(Presenter->GetLabModeStatus());
	ShowDetails(Presenter->GetLabMode() == EBoarLabMode::Equip ? Presenter->GetSlot(Presenter->GetSelectedSlot()) : Presenter->GetCandidate(0));
	bInitialFocusPending = true;
}

// 画面破棄時はViewへの通知とPresenterのモデル購読を解除します。
void UBoarLoadoutWidget::NativeDestruct()
{
	if (Presenter)
	{
		Presenter->OnSlotsChanged.RemoveDynamic(this, &UBoarLoadoutWidget::RefreshSlots);
		Presenter->OnCandidatesChanged.RemoveDynamic(this, &UBoarLoadoutWidget::RebuildCandidates);
		Presenter->Shutdown();
		Presenter = nullptr;
	}
	PendingFocusEntry.Reset();
	// 画面ごと閉じられたとき（UIFlowの強制終了・Level遷移）は演出も外す。解放は保存済みなので失われない。
	RemoveUnlockReveal();

	Super::NativeDestruct();
}

void UBoarLoadoutWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// 解放演出の表示中は、フォーカスを演出の画面に置いたままにする（閉じた後にこの画面へ戻す）。
	if (IsUnlockRevealActive())
		return;

	// World TimerはPause中に進まないため、最初のUI描画後に一度だけFocusを補います。
	if (bInitialFocusPending)
	{
		bInitialFocusPending = false;
		FocusInitialChoice();
	}

	// 作り直した直後の項目は、描画される前だとフォーカスが入らないことがあるので、次の描画で入れ直す。
	if (UBoarLoadoutEntry* Entry = PendingFocusEntry.Get())
	{
		PendingFocusEntry.Reset();
		if (!Entry->HasFocusedDescendants())
			Entry->FocusEntry();
	}
}

FReply UBoarLoadoutWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	// 操作ガイドの表記を最後に使った機器へ合わせる。
	const bool bGamepad = KeyEvent.GetKey().IsGamepadKey();
	if (bGamepad != bGamepadLabels)
	{
		bGamepadLabels = bGamepad;
		RefreshInputLabels();
	}

	if (const int32 Direction = Presenter && Presenter->IsLabContext() ? GetTabDirection(KeyEvent) : 0)
	{
		if (!KeyEvent.IsRepeat())
			CycleLabMode(Direction);
		return FReply::Handled();
	}

	// 戻る：候補一覧にいるならスロットの一覧へ、装備先待ちなら取り消して候補へ戻す。それ以外は画面を閉じる側（IA_UI_Back）へ渡す。
	if (BoarUIInput::IsBack(KeyEvent.GetKey()))
	{
		if (KeyEvent.IsRepeat())
			return FReply::Handled();
		if (HandleBackInside())
			return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

FReply UBoarLoadoutWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (bGamepadLabels && !MouseEvent.GetCursorDelta().IsNearlyZero())
	{
		bGamepadLabels = false;
		RefreshInputLabels();
	}
	return Super::NativeOnMouseMove(Geometry, MouseEvent);
}

bool UBoarLoadoutWidget::HandleBackInside()
{
	if (!Presenter)
		return false;

	const int32 Pending = Presenter->GetPendingCandidate();
	if (Presenter->CancelPendingCandidate())
	{
		OnTutorialTargetsChanged.Broadcast();
		SetStatus(Presenter->GetLabModeStatus());
		if (CandidateEntries.IsValidIndex(Pending))
			FocusEntrySafely(CandidateEntries[Pending]);
		return true;
	}

	if (Presenter->GetLabMode() == EBoarLabMode::Equip && GetFocusedCandidate() != INDEX_NONE)
	{
		SetStatus(Presenter->GetLabModeStatus());
		if (SlotEntries.IsValidIndex(Presenter->GetSelectedSlot()))
			FocusEntrySafely(SlotEntries[Presenter->GetSelectedSlot()]);
		return true;
	}
	return false;
}

void UBoarLoadoutWidget::FocusEntrySafely(UBoarLoadoutEntry* Entry)
{
	if (!Entry || IsUnlockRevealActive())
		return;
	Entry->FocusEntry();
	PendingFocusEntry = Entry;
}

int32 UBoarLoadoutWidget::GetFocusedCandidate() const
{
	for (int32 Index = 0; Index < CandidateEntries.Num(); ++Index)
		if (CandidateEntries[Index] && CandidateEntries[Index]->HasFocusedDescendants())
			return Index;
	return INDEX_NONE;
}

void UBoarLoadoutWidget::GetCandidateEntries(TArray<TPair<FName, UWidget*>>& OutEntries) const
{
	OutEntries.Reset();
	if (!Presenter)
		return;

	for (int32 Index = 0; Index < CandidateEntries.Num(); ++Index)
	{
		const FName GadgetId = Presenter->GetCandidateGadgetId(Index);
		if (!GadgetId.IsNone() && CandidateEntries[Index])
			OutEntries.Emplace(GadgetId, CandidateEntries[Index]);
	}
}

UWidget* UBoarLoadoutWidget::GetPendingSlotsTarget(FName& OutGadgetId) const
{
	OutGadgetId = Presenter ? Presenter->GetCandidateGadgetId(Presenter->GetPendingCandidate()) : NAME_None;
	return OutGadgetId.IsNone() ? nullptr : SlotsPanel.Get();
}

bool UBoarLoadoutWidget::GetLabModeTargets(EBoarLabMode& OutMode, TArray<TPair<EBoarLabMode, UWidget*>>& OutOtherModes) const
{
	OutOtherModes.Reset();
	if (!Presenter || !Presenter->IsLabContext())
		return false;

	OutMode = Presenter->GetLabMode();
	// タブの並びはモードの値の順（NativeConstructでLabModeCount個を順に作る）。
	for (int32 Index = 0; Index < LabModeEntries.Num(); ++Index)
	{
		const EBoarLabMode Mode = static_cast<EBoarLabMode>(Index);
		if (Mode != OutMode && LabModeEntries[Index])
			OutOtherModes.Emplace(Mode, LabModeEntries[Index]);
	}
	return true;
}

// 装備タブは編集中のスロット、解放タブは最初の「解放できる」項目、試用タブは現在のTest対象（無ければ最初のガジェット）へ。
void UBoarLoadoutWidget::FocusInitialChoice()
{
	if (!Presenter)
	{
		FocusBack();
		return;
	}

	if (Presenter->GetLabMode() == EBoarLabMode::Equip)
	{
		if (SlotEntries.IsValidIndex(Presenter->GetSelectedSlot()))
			FocusEntrySafely(SlotEntries[Presenter->GetSelectedSlot()]);
		else
			FocusBack();
		return;
	}

	int32 Target = INDEX_NONE;
	for (int32 Index = 0; Index < Presenter->GetCandidateCount() && Target == INDEX_NONE; ++Index)
	{
		const auto Data = Presenter->GetCandidate(Index);
		if (Presenter->GetLabMode() == EBoarLabMode::Unlock ? Data.UnlockState == EBoarGadgetUnlockState::Unlockable
				: Data.bSelected && !Presenter->GetCandidateGadgetId(Index).IsNone())
			Target = Index;
	}
	if (Target == INDEX_NONE)
		Target = Presenter->GetLabMode() == EBoarLabMode::Test && CandidateEntries.Num() > 1 ? 1 : 0;

	if (CandidateEntries.IsValidIndex(Target) && CandidateEntries[Target])
		FocusEntrySafely(CandidateEntries[Target]);
	else
		FocusBack();
}

void UBoarLoadoutWidget::RefreshSlots()
{
	if (!Presenter)
		return;

	for (int32 Index = 0; Index < SlotEntries.Num(); ++Index)
	{
		const auto Data = Presenter->GetSlot(Index);
		SlotEntries[Index]->Setup(Index, Data.Label, Data.bSelected);
	}
}

void UBoarLoadoutWidget::RebuildCandidates()
{
	if (!Presenter || !CandidatesPanel || !EntryClass)
		return;

	// 作り直す前のフォーカスを覚えておき、同じガジェット（無ければ同じ位置）の新しい項目へ戻す。
	// 消えた項目にフォーカスが残ったままにしないため。
	const int32 FocusedIndex = GetFocusedCandidate();
	const FName FocusedId = Presenter->GetCandidateGadgetId(FocusedIndex);

	CandidatesPanel->ClearChildren();
	CandidateEntries.Reset();
	Presenter->RebuildCatalog();

	for (int32 Index = 0; Index < Presenter->GetCandidateCount(); ++Index)
	{
		auto* Entry = CreateWidget<UBoarLoadoutEntry>(GetOwningPlayer(), EntryClass);
		CandidateEntries.Add(Entry);

		if (!Entry)
			continue;

		const auto Data = Presenter->GetCandidate(Index);
		Entry->UseCompactLabRow();
		Entry->Setup(Index, Data.Label, Data.bSelected);
		Entry->SetLockedLook(Data.UnlockState == EBoarGadgetUnlockState::Locked);
		Entry->OnChosen.AddUniqueDynamic(this, &UBoarLoadoutWidget::ChooseCandidate);
		Entry->OnFocused.AddUniqueDynamic(this, &UBoarLoadoutWidget::PreviewCandidate);
		CandidatesPanel->AddChild(Entry);
	}

	if (FocusedIndex != INDEX_NONE && CandidateEntries.Num() > 0)
	{
		const int32 Restored = Presenter->FindCandidate(FocusedId);
		const int32 Index = Restored != INDEX_NONE ? Restored : FMath::Clamp(FocusedIndex, 0, CandidateEntries.Num() - 1);
		FocusEntrySafely(CandidateEntries[Index]);
	}

	if (CandidatesCaption)
		CandidatesCaption->SetText(Presenter->GetCandidatesCaption());

	// 項目を作り直したので、強調対象の登録を新しい項目へ移させる。
	OnTutorialTargetsChanged.Broadcast();
}

void UBoarLoadoutWidget::RefreshCandidateMarkers()
{
	if (!Presenter)
		return;

	// 一覧を作り直さずに「決定済み」の印だけを更新する（フォーカス中の行を失わないため）。
	for (int32 Index = 0; Index < CandidateEntries.Num(); ++Index)
	{
		if (CandidateEntries[Index])
		{
			const auto Data = Presenter->GetCandidate(Index);
			CandidateEntries[Index]->Setup(Index, Data.Label, Data.bSelected);
			CandidateEntries[Index]->SetLockedLook(Data.UnlockState == EBoarGadgetUnlockState::Locked);
		}
	}
}

void UBoarLoadoutWidget::RefreshTabView()
{
	if (!Presenter)
		return;

	const EBoarLabMode Mode = Presenter->GetLabMode();
	for (int32 I = 0; I < LabModeEntries.Num(); ++I)
		if (LabModeEntries[I])
			LabModeEntries[I]->Setup(I, Presenter->GetLabModeLabel(static_cast<EBoarLabMode>(I)), I == static_cast<int32>(Mode));

	// 左列：装備タブは装備枠、解放・試用タブは累計ギアチップ・現在のTest対象の情報。
	SetCollapsed(SlotsArea, Mode != EBoarLabMode::Equip);
	SetCollapsed(InfoArea, Mode == EBoarLabMode::Equip);
	RefreshInfoArea();
	if (CandidatesCaption)
		CandidatesCaption->SetText(Presenter->GetCandidatesCaption());
	if (Heading)
		Heading->SetText(Presenter->IsLabContext()
				? Texts.HeadingLab
				: Texts.HeadingPause);
}

void UBoarLoadoutWidget::RefreshInfoArea()
{
	if (!Presenter)
		return;

	SetCollapsed(PreviewImage, !bPreviewShown);
	SetCollapsed(PreviewCaption, !bPreviewShown);
	SetCollapsed(PreviewNoSignal, !bPreviewShown || !bPreviewNoSignal);
	SetCollapsed(InfoBody, bPreviewShown);
	if (InfoTitle)
		InfoTitle->SetText(bPreviewShown ? PreviewTitleText : Presenter->GetInfoTitle());
	if (InfoBody)
		InfoBody->SetText(Presenter->GetInfoBody());
	if (PreviewCaption)
		PreviewCaption->SetText(PreviewCaptionText);
	if (PreviewNoSignal)
		PreviewNoSignal->SetText(Texts.PreviewNoSignal);
}

void UBoarLoadoutWidget::RefreshInputLabels()
{
	using Lib = UBoarInputDisplayLibrary;
	const FText Confirm = Lib::GetKeyLabel(bGamepadLabels ? EKeys::Gamepad_FaceButton_Right : EKeys::Enter);
	const FText Back = Lib::GetKeyLabel(bGamepadLabels ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Escape);
	const FText Prev = bGamepadLabels
			? Lib::GetKeyLabel(EKeys::Gamepad_LeftShoulder)
			: FText::Format(Texts.ShiftTab, Lib::GetKeyLabel(EKeys::LeftShift), Lib::GetKeyLabel(EKeys::Tab));
	const FText Next = Lib::GetKeyLabel(bGamepadLabels ? EKeys::Gamepad_RightShoulder : EKeys::Tab);

	if (TabPrevKey)
		TabPrevKey->SetText(Prev);
	if (TabNextKey)
		TabNextKey->SetText(Next);

	if (Guide)
	{
		const bool bTabs = Presenter && Presenter->IsLabContext();
		Guide->SetText(bTabs
				? FText::Format(Texts.GuideLab, Prev, Next, Confirm, Back)
				: FText::Format(Texts.GuidePause, Confirm, Back));
	}
}

void UBoarLoadoutWidget::ChooseSlot(int32 Index)
{
	if (!Presenter || !SlotEntries.IsValidIndex(Index))
		return;
	if (Presenter->IsLabContext() && Presenter->GetLabMode() != EBoarLabMode::Equip)
		SwitchLabMode(static_cast<int32>(EBoarLabMode::Equip), false);

	// 候補を先に選んでいたら、決めたスロットへその候補を装備する（結果の表示は候補を選んだときと同じ）。
	const int32 Pending = Presenter->GetPendingCandidate();
	const int32 CandidateIndex = Presenter->ChooseSlot(Index);
	if (Pending != INDEX_NONE)
	{
		ChooseCandidate(Pending);
		return;
	}
	RefreshSlots();
	RefreshCandidateMarkers();
	SetStatus(FText::Format(Texts.ChooseCandidateForSlot, FText::AsNumber(Index + 1)));

	if (CandidateEntries.IsValidIndex(CandidateIndex) && CandidateEntries[CandidateIndex])
		FocusEntrySafely(CandidateEntries[CandidateIndex]);
}

// 操作結果に従って表示とフォーカスを更新します。解放条件や保存結果の判断はPresenterに任せます。
void UBoarLoadoutWidget::ChooseCandidate(int32 Index)
{
	if (!Presenter)
		return;

	const int32 PendingBefore = Presenter->GetPendingCandidate();
	const auto Result = Presenter->ChooseCandidate(Index);
	if (Result.bRefreshCandidates)
	{
		RefreshCandidateMarkers();
		RefreshTabView();
	}
	if (Presenter->GetPendingCandidate() != PendingBefore)
		OnTutorialTargetsChanged.Broadcast();

	// 解放の成功（判定と保存はPresenter・Subsystemが済ませた後）。一覧は解放の通知で作り直されている。
	if (Result.bUnlocked)
	{
		RefreshTabView();
		const int32 Unlocked = Presenter->FindCandidate(Result.UnlockedGadgetId);
		if (Unlocked != INDEX_NONE)
			ShowDetails(Presenter->GetCandidate(Unlocked));
		// 解放演出を開く（解放と保存は済んでいる）。演出が無い構成では、従来どおりこの画面を光らせる（成功の通知は二重に出さない）。
		if (!StartUnlockReveal(Result.UnlockedGadgetId, Unlocked))
			UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Unlock);
		OnGadgetUnlockSaved(Result.UnlockedGadgetId);
	}

	// 装備の変更が成功した後だけ光らせる（失敗・保存失敗では光らせない）。
	if (Result.bEquipped)
		UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Equip);

	if (Result.Status.IsEmpty())
		return;

	SetStatus(Result.Status, Result.bError);

	if (Result.bFocusSlots)
	{
		RefreshSlots();
		RefreshCandidateMarkers();
		FocusInitialChoice();
	}
	else if (Presenter->GetLabMode() != EBoarLabMode::Equip && CandidateEntries.IsValidIndex(Index) && CandidateEntries[Index]
		&& !CandidateEntries[Index]->HasFocusedDescendants())
		FocusEntrySafely(CandidateEntries[Index]);
}

void UBoarLoadoutWidget::ChooseLabMode(int32 Index)
{
	// タブを決定したときは、フォーカスをタブに残す（下へ移動すると新しい一覧に入る）。
	SwitchLabMode(Index, false);
}

void UBoarLoadoutWidget::CycleLabMode(int32 Direction)
{
	if (!Presenter || !Presenter->IsLabContext())
		return;

	const int32 Count = UBoarLoadoutPresenter::LabModeCount;
	SwitchLabMode((static_cast<int32>(Presenter->GetLabMode()) + Direction + Count) % Count, true);
}

void UBoarLoadoutWidget::SwitchLabMode(int32 Index, bool bFocusList)
{
	if (!Presenter)
		return;

	if (Index != static_cast<int32>(Presenter->GetLabMode()))
	{
		// 消える一覧にフォーカスが残らないよう、作り直す前にタブか次の一覧へ移す先を決めておく。
		const bool bListHadFocus = GetFocusedCandidate() != INDEX_NONE;
		if (!Presenter->ChooseLabMode(Index))
			return;

		RebuildCandidates();
		RefreshSlots();
		RefreshTabView();
		SetStatus(Presenter->GetLabModeStatus());
		ShowDetails(Presenter->GetLabMode() == EBoarLabMode::Equip
				? Presenter->GetSlot(Presenter->GetSelectedSlot())
				: Presenter->GetCandidate(0));
		if (bListHadFocus && !bFocusList && LabModeEntries.IsValidIndex(Index))
			FocusEntrySafely(LabModeEntries[Index]);
	}

	if (bFocusList)
		FocusInitialChoice();
}

void UBoarLoadoutWidget::PreviewSlot(int32 Index)
{
	if (Presenter)
		ShowDetails(Presenter->GetSlot(Index));
}

// フォーカス中の候補を詳細欄へ反映し、スクロール範囲内に収めます。装備変更は決定操作で行います。
void UBoarLoadoutWidget::PreviewCandidate(int32 Index)
{
	if (!Presenter || Index < 0 || Index >= Presenter->GetCandidateCount())
		return;

	ShowDetails(Presenter->GetCandidate(Index));

	if (auto* Scroll = Cast<UScrollBox>(CandidatesPanel))
		if (CandidateEntries.IsValidIndex(Index) && CandidateEntries[Index])
			Scroll->ScrollWidgetIntoView(CandidateEntries[Index]);
}

void UBoarLoadoutWidget::ShowDetails(const FBoarLoadoutEntryViewData& Data)
{
	// 詳細の切り替えを、情報パネルを横切る光で見せる。表示内容はPresenterの値のまま。
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Select);

	// 解放・試用タブでは、カーソルを合わせたガジェットの実演を左列に流す（決定する前に見比べられるように）。
	PreviewTitleText = Data.PreviewTitle;
	PreviewCaptionText = Data.PreviewCaption;
	bPreviewNoSignal = Data.bPreviewNoSignal;
	bPreviewShown = Data.bShowPreview && PreviewImage
		&& (bPreviewNoSignal ? PreviewImage->ShowNoSignal() : PreviewImage->ShowPreview(Data.PreviewClip, Data.Portrait));
	RefreshInfoArea();

	if (DetailName)
		DetailName->SetText(Data.Name);

	if (DetailRole)
		DetailRole->SetText(Data.Role);

	if (DetailState)
	{
		DetailState->SetText(Data.State);
		// 文が無い項目では行ごと畳み、説明を名前のすぐ下へ詰める。
		SetCollapsed(DetailState, Data.State.IsEmpty());
		DetailState->SetColorAndOpacity(FSlateColor(Data.UnlockState == EBoarGadgetUnlockState::Unlockable
				? StateUnlockableColor
				: Data.UnlockState == EBoarGadgetUnlockState::Locked
				? StateLockedColor
				: StateNormalColor));
	}

	if (DetailDescription)
		DetailDescription->SetText(Data.Description);

	if (auto* Portrait = Cast<UBoarGadgetPortraitImage>(DetailIcon))
	{
		// 解放状態の見え方（シルエット・ホログラム・カラー）は共通のUI Materialが描く。
		Portrait->SetPortrait(Data.Portrait, Data.UnlockState);
	}
	else if (DetailIcon)
	{
		DetailIcon->SetBrushFromTexture(Data.Icon);
		DetailIcon->SetVisibility(Data.Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		DetailIcon->SetRenderOpacity(Data.UnlockState == EBoarGadgetUnlockState::Locked ? 0.35f : 1.f);
	}

	// 状態は色だけでなく、ラベルとLockの印でも伝える。
	if (PortraitBadge)
	{
		PortraitBadge->SetText(Data.Badge);
		PortraitBadge->SetColorAndOpacity(FSlateColor(Data.UnlockState == EBoarGadgetUnlockState::Unlockable
				? StateUnlockableColor
				: Data.UnlockState == EBoarGadgetUnlockState::Locked
				? StateLockedColor
				: StateNormalColor));
		// ラベルが帯（Border）に入っていれば帯ごと出し入れする。
		UWidget* BadgeRoot = Cast<UBorder>(PortraitBadge->GetParent()) ? static_cast<UWidget*>(PortraitBadge->GetParent()) : PortraitBadge.Get();
		if (BadgeRoot != PortraitBadge)
			PortraitBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
		BadgeRoot->SetVisibility(Data.Badge.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (PortraitLock)
		PortraitLock->SetVisibility(Data.UnlockState == EBoarGadgetUnlockState::Locked
				? ESlateVisibility::HitTestInvisible
				: ESlateVisibility::Collapsed);
}

void UBoarLoadoutWidget::SetStatus(const FText& Text, bool bError)
{
	if (Status)
	{
		Status->SetText(Text);
		Status->SetColorAndOpacity(FSlateColor(bError ? StatusErrorColor : StatusNormalColor));
	}
}

void UBoarLoadoutWidget::Close()
{
	UBoarCRTFeedbackLibrary::StopCRTFeedback(this);
	OnClosed.Broadcast();
}

void UBoarLoadoutWidget::FocusBack()
{
	if (BackButton)
		BackButton->SetKeyboardFocus();
}

bool UBoarLoadoutWidget::IsUnlockRevealActive() const
{
	return UnlockReveal != nullptr;
}

bool UBoarLoadoutWidget::StartUnlockReveal(FName GadgetId, int32 CandidateIndex)
{
	// 解放は1件ずつ。表示中に重ねて開かない（キューは持たない）。
	if (!UnlockRevealClass || !Presenter || UnlockReveal || GadgetId.IsNone() || CandidateIndex == INDEX_NONE || !GetOwningPlayer())
		return false;

	auto* Reveal = CreateWidget<UBoarGadgetUnlockRevealWidget>(GetOwningPlayer(), UnlockRevealClass);
	if (!Reveal)
		return false;

	// 表示する内容はガジェット定義から（解放済みの詳しい説明）。紹介画像が無ければPlaceholderで続ける。
	const FBoarLoadoutEntryViewData View = Presenter->GetCandidate(CandidateIndex);
	FBoarGadgetUnlockRevealData Data;
	Data.GadgetId = GadgetId;
	Data.Name = View.Name;
	Data.Role = View.Role;
	Data.Description = View.Description;
	Data.Portrait = View.Portrait;

	// 画面（Viewport）が無い環境（自動テスト）では表示せずに状態だけ進める。
	if (GetWorld() && GetWorld()->GetGameViewport())
		Reveal->AddToViewport(BoarUILayer::UnlockReveal);
	if (!Reveal->StartReveal(Data))
	{
		Reveal->RemoveFromParent();
		return false;
	}
	Reveal->OnFinished.AddUObject(this, &UBoarLoadoutWidget::HandleUnlockRevealFinished);
	UnlockReveal = Reveal;
	++UnlockRevealStarts;
	PendingFocusEntry.Reset();

	// 表示中はTutorialの強調対象を外す（演出の上に重ねない）。閉じた後に登録し直す。
	OnTutorialTargetsChanged.Broadcast();
	return true;
}

void UBoarLoadoutWidget::RemoveUnlockReveal()
{
	if (UBoarGadgetUnlockRevealWidget* Reveal = UnlockReveal)
	{
		UnlockReveal = nullptr;
		Reveal->OnFinished.RemoveAll(this);
		Reveal->RemoveFromParent();
	}
}

void UBoarLoadoutWidget::HandleUnlockRevealFinished()
{
	const FName GadgetId = UnlockReveal ? UnlockReveal->GetGadgetId() : NAME_None;
	RemoveUnlockReveal();
	if (!Presenter)
		return;

	// 解放タブへ戻り、解放したガジェット（解放済み・カラー）を選んだままにする。解放済みなので決定しても解放し直さない。
	RefreshCandidateMarkers();
	const int32 Index = Presenter->FindCandidate(GadgetId);
	if (CandidateEntries.IsValidIndex(Index) && CandidateEntries[Index])
	{
		ShowDetails(Presenter->GetCandidate(Index));
		FocusEntrySafely(CandidateEntries[Index]);
	}
	else
		FocusInitialChoice();
	OnTutorialTargetsChanged.Broadcast();
}
