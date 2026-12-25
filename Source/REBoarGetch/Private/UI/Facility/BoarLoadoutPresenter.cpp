#include "UI/Facility/BoarLoadoutPresenter.h"
#include "Gadget/GadgetComponent.h"
#include "Core/BoarGameInstance.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Player/BoarPlayerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"

namespace
{
	const UGadgetDataAsset* Definition(TSubclassOf<AGadgetBase> Class)
	{
		return Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
	}

	FText GadgetName(TSubclassOf<AGadgetBase> Class, const FBoarLoadoutTexts& Texts)
	{
		if (!Class)
			return Texts.EmptySlotName;

		const auto* Def = Definition(Class);
		return Def && !Def->DisplayName.IsEmpty() ? Def->DisplayName : Texts.UnnamedGadget;
	}
} // namespace

// 再表示時の購読を解除してから、装備Componentと進捗Subsystemを接続します。研究所モードは実際の滞在状態も確認します。
bool UBoarLoadoutPresenter::Initialize(APlayerController* Owner, bool bRequestedLabContext)
{
	Shutdown();
	const auto* Player = Owner ? Cast<ABoarPlayerCharacter>(Owner->GetPawn()) : nullptr;
	Gadgets = Player ? Player->GetGadgetComponent() : nullptr;
	const auto* Instance = Owner && Owner->GetWorld()
			? Owner->GetWorld()->GetGameInstance<UBoarGameInstance>()
			: nullptr;

	Progress = Instance ? Instance->GetSubsystem<UBoarGadgetSubsystem>() : nullptr;
	bLabContext = bRequestedLabContext && Progress && Progress->IsInGadgetLab();
	LabMode = EBoarLabMode::Equip;
	SelectedSlot = 0;
	bSlotChosen = false;

	if (!Gadgets || !Progress)
		return false;

	Gadgets->OnGadgetLoadoutChanged.AddUniqueDynamic(this, &UBoarLoadoutPresenter::HandleSlotsChanged);
	Progress->OnGadgetsUnlocked.AddUniqueDynamic(this, &UBoarLoadoutPresenter::HandleCandidatesChanged);
	RebuildCatalog();
	return true;
}

// 装備変更・解放通知の購読を解除します。永続進捗の所有権はSubsystem側に残します。
void UBoarLoadoutPresenter::Shutdown()
{
	if (Gadgets)
		Gadgets->OnGadgetLoadoutChanged.RemoveDynamic(this, &UBoarLoadoutPresenter::HandleSlotsChanged);

	if (Progress)
		Progress->OnGadgetsUnlocked.RemoveDynamic(this, &UBoarLoadoutPresenter::HandleCandidatesChanged);

	Gadgets = nullptr;
	Progress = nullptr;
	Candidates.Reset();
}

void UBoarLoadoutPresenter::HandleSlotsChanged()
{
	OnSlotsChanged.Broadcast();
}

void UBoarLoadoutPresenter::HandleCandidatesChanged()
{
	RebuildCatalog();
	OnCandidatesChanged.Broadcast();
}

int32 UBoarLoadoutPresenter::GetSlotCount() const
{
	return UGadgetComponent::GetGadgetSlotCount();
}

// 抽象クラス・未定義・重複GadgetIdを除いてカタログ順に並べます。装備・Test対象のタブは解放済みだけにし、
// 先頭に「空にする・解除」の行を置きます。解放のタブはカタログのすべて（未解放を含む）を並べます。
void UBoarLoadoutPresenter::RebuildCatalog()
{
	Candidates.Reset();
	// 一覧を作り直すと添字が変わり得るため、装備先待ちの候補は取り消す。
	PendingCandidate = INDEX_NONE;

	const bool bUnlockList = bLabContext && LabMode == EBoarLabMode::Unlock;
	if (!bUnlockList)
		Candidates.Add(nullptr);

	if (!Progress)
		return;

	TSet<FName> Seen;

	for (const auto& Class : Progress->GetCatalog())
	{
		const auto* Def = Definition(Class);
		if (!Class || Class->HasAnyClassFlags(CLASS_Abstract) || !Def || Def->GadgetId.IsNone() || Seen.Contains(
			Def->GadgetId))
			continue;

		Seen.Add(Def->GadgetId);
		if (bUnlockList || Progress->IsGadgetUnlocked(Def->GadgetId))
			Candidates.Add(Class);
	}
}

// 装備定義を表示用のテキストとアイコンに変換し、Viewへモデルの詳細を持ち込ませません。
FBoarLoadoutEntryViewData UBoarLoadoutPresenter::BuildDetails(TSubclassOf<AGadgetBase> Class) const
{
	FBoarLoadoutEntryViewData Data;
	const auto* Def = Definition(Class);
	Data.Name = GadgetName(Class, Texts);
	Data.Role = Def ? Def->RoleText : FText::GetEmpty();
	Data.Description = Def ? Def->Description : Texts.EmptySlotDescription;
	Data.Icon = Def ? Def->DisplayIcon.Get() : nullptr;
	Data.Portrait = Def ? (Def->PortraitImage ? Def->PortraitImage.Get() : Data.Icon) : nullptr;
	Data.UnlockState = GetUnlockState(Class);
	return Data;
}

EBoarGadgetUnlockState UBoarLoadoutPresenter::GetUnlockState(TSubclassOf<AGadgetBase> Class) const
{
	const auto* Def = Definition(Class);
	if (!Def || !Progress || Progress->IsGadgetUnlocked(Def->GadgetId))
		return EBoarGadgetUnlockState::Unlocked;

	return Progress->CanUnlockGadget(Def->GadgetId) ? EBoarGadgetUnlockState::Unlockable : EBoarGadgetUnlockState::Locked;
}

FText UBoarLoadoutPresenter::GetRequirementText(TSubclassOf<AGadgetBase> Class) const
{
	const auto* Def = Definition(Class);
	if (!Def || !Progress)
		return FText::GetEmpty();

	const int32 Have = Progress->GetSpecialCoinCount();
	const int32 Need = Def->RequiredSpecialCoinCount;
	switch (GetUnlockState(Class))
	{
	case EBoarGadgetUnlockState::Unlocked:
		return Texts.RequirementUnlocked;
	case EBoarGadgetUnlockState::Unlockable:
		return FText::Format(Texts.RequirementMet,
			FText::AsNumber(Need), FText::AsNumber(Have));
	default:
		return FText::Format(Texts.RequirementUnmet,
			FText::AsNumber(Need), FText::AsNumber(Have), FText::AsNumber(FMath::Max(Need - Have, 0)));
	}
}

FText UBoarLoadoutPresenter::GetEquippedSlotsText(TSubclassOf<AGadgetBase> Class) const
{
	if (!Class || !Gadgets)
		return FText::GetEmpty();

	TArray<FText> Numbers;
	for (int32 Slot = 0; Slot < GetSlotCount(); ++Slot)
		if (Gadgets->GetGadgetSlotClass(Slot) == Class)
			Numbers.Add(FText::AsNumber(Slot + 1));
	return FText::Join(Texts.SlotNumberSeparator, Numbers);
}

FBoarLoadoutEntryViewData UBoarLoadoutPresenter::GetSlot(int32 Index) const
{
	const TSubclassOf<AGadgetBase> Class = Gadgets ? Gadgets->GetGadgetSlotClass(Index) : nullptr;
	auto Data = BuildDetails(Class);
	const FText Directions[] = {Texts.SlotDirectionUp, Texts.SlotDirectionLeft, Texts.SlotDirectionRight, Texts.SlotDirectionDown};

	if (Index >= 0 && Index < GetSlotCount())
	{
		Data.Label = FText::Format(Texts.SlotLabel, FText::AsNumber(Index + 1),
			Directions[Index], Data.Name);
		Data.State = Class
				? FText::Format(Texts.SlotState, FText::AsNumber(Index + 1))
				: FText::Format(Texts.SlotEmptyState, FText::AsNumber(Index + 1));
	}
	// 「編集中のスロット」はスロットを決定してからだけ示す（決める前から印があると、どこへ装備されるか誤解させる）。
	Data.bSelected = bSlotChosen && Index == SelectedSlot;
	return Data;
}

FName UBoarLoadoutPresenter::GetCandidateGadgetId(int32 Index) const
{
	const auto* Def = Candidates.IsValidIndex(Index) ? Definition(Candidates[Index]) : nullptr;
	return Def ? Def->GadgetId : NAME_None;
}

int32 UBoarLoadoutPresenter::FindCandidate(FName GadgetId) const
{
	if (GadgetId.IsNone())
		return INDEX_NONE;
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		if (GetCandidateGadgetId(Index) == GadgetId)
			return Index;
	return INDEX_NONE;
}

FBoarLoadoutEntryViewData UBoarLoadoutPresenter::GetCandidate(int32 Index) const
{
	if (!Progress || !Candidates.IsValidIndex(Index))
		return {};

	const TSubclassOf<AGadgetBase> Class = Candidates[Index];
	auto Data = BuildDetails(Class);
	const auto* Def = Definition(Class);
	const FName SelectedTest = Progress->GetSelectedTestGadget();

	if (bLabContext && LabMode == EBoarLabMode::Unlock)
	{
		// 一覧の行は短く「名前＋状態」。必要枚数と理由は詳細欄の状態行に出す（行幅を超えて省略されないように）。
		Data.Label = FText::Format(Data.UnlockState == EBoarGadgetUnlockState::Unlocked
				? Texts.UnlockRowDone
				: Data.UnlockState == EBoarGadgetUnlockState::Unlockable
				? Texts.UnlockRowReady
				: Texts.UnlockRowLocked,
			Data.Name, FText::AsNumber(Progress->GetSpecialCoinCount()), FText::AsNumber(Def ? Def->RequiredSpecialCoinCount : 0));
		Data.State = GetRequirementText(Class);
		Data.bSelected = Data.UnlockState == EBoarGadgetUnlockState::Unlocked;
		Data.Badge = Data.UnlockState == EBoarGadgetUnlockState::Unlocked
				? Texts.BadgeUnlocked
				: Data.UnlockState == EBoarGadgetUnlockState::Unlockable
				? Texts.BadgeUnlockable
				: Texts.BadgeLocked;
		// 未解放の間は、名前と大まかな用途だけを公開する（詳しい説明は解放後）。
		if (Def && Data.UnlockState != EBoarGadgetUnlockState::Unlocked)
			Data.Description = Def->TeaserText.IsEmpty() ? Def->RoleText : Def->TeaserText;

		// 解放するまでは砂嵐だけを出し、映像も紹介画像も渡さない（シルエットで隠している中身を明かさないため）。
		const bool bUnlocked = Data.UnlockState == EBoarGadgetUnlockState::Unlocked;
		Data.bShowPreview = Def != nullptr;
		Data.bPreviewNoSignal = Data.bShowPreview && !bUnlocked;
		if (Data.bShowPreview)
		{
			if (bUnlocked)
				Data.PreviewClip = Def->PreviewClip;
			Data.PreviewTitle = Texts.InfoTitleUnlockPreview;
			Data.PreviewCaption = FText::Format(bUnlocked ? Texts.UnlockPreviewCaptionDone : Texts.UnlockPreviewCaption,
				FText::AsNumber(Progress->GetSpecialCoinCount()), FText::AsNumber(Def->RequiredSpecialCoinCount));
		}
		return Data;
	}

	if (bLabContext && LabMode == EBoarLabMode::Test)
	{
		const bool bCurrent = Def && Def->GadgetId == SelectedTest;
		Data.Label = !Class
				? Texts.ClearTestTarget
				: bCurrent
				? FText::Format(Texts.TestRowCurrent, Data.Name)
				: Data.Name;
		Data.State = !Class
				? Texts.TestClearState
				: bCurrent
				? Texts.TestCurrentState
				: Def->TestLevel.IsNull()
				? Texts.TestNoLevelState
				: Texts.TestPickState;
		if (!Class)
			Data.Description = Texts.TestClearDescription;
		Data.bShowPreview = Def != nullptr;
		if (Def)
		{
			Data.PreviewClip = Def->PreviewClip;
			Data.PreviewTitle = Texts.InfoTitlePreview;
			Data.PreviewCaption = Texts.PreviewCaption;
		}
		Data.bSelected = Class ? bCurrent : SelectedTest.IsNone();
		return Data;
	}

	// 装備の変更：どのスロットに装備中かを行にも出す。印は「編集中のスロットに今装備しているもの」。
	const FText EquippedSlots = GetEquippedSlotsText(Class);
	Data.Label = !Class
			? Texts.ClearSlot
			: EquippedSlots.IsEmpty()
			? Data.Name
			: FText::Format(Texts.EquipRowEquipped, Data.Name, EquippedSlots);
	Data.State = !Class
			? Texts.ClearSlotState
			: EquippedSlots.IsEmpty()
			? Texts.NotEquippedState
			: FText::Format(Texts.EquippedState, EquippedSlots);
	Data.bSelected = bSlotChosen && Gadgets && Class == Gadgets->GetGadgetSlotClass(SelectedSlot);
	return Data;
}

FText UBoarLoadoutPresenter::GetCandidatesCaption() const
{
	if (bLabContext && LabMode == EBoarLabMode::Unlock)
		return Texts.CaptionUnlock;
	if (bLabContext && LabMode == EBoarLabMode::Test)
		return Texts.CaptionTest;
	return Texts.CaptionEquip;
}

FText UBoarLoadoutPresenter::GetInfoTitle() const
{
	if (bLabContext && LabMode == EBoarLabMode::Unlock)
		return Texts.InfoTitleUnlock;
	if (bLabContext && LabMode == EBoarLabMode::Test)
		return Texts.InfoTitleTest;
	return FText::GetEmpty();
}

FText UBoarLoadoutPresenter::GetInfoBody() const
{
	if (!Progress)
		return FText::GetEmpty();

	if (bLabContext && LabMode == EBoarLabMode::Unlock)
		return FText::Format(Texts.InfoBodyUnlock,
			FText::AsNumber(Progress->GetSpecialCoinCount()));

	if (bLabContext && LabMode == EBoarLabMode::Test)
	{
		const FName Selected = Progress->GetSelectedTestGadget();
		const FText Name = Selected.IsNone() ? Texts.NoTestTarget : GadgetName(Progress->FindGadgetClass(Selected), Texts);
		return FText::Format(Texts.InfoBodyTest, Name);
	}
	return FText::GetEmpty();
}

// 編集対象スロットを記録し、現在の装備に対応する候補へフォーカスを移すための添字を返します。
int32 UBoarLoadoutPresenter::ChooseSlot(int32 Index)
{
	if (Index < 0 || Index >= GetSlotCount())
		return INDEX_NONE;

	SelectedSlot = Index;
	bSlotChosen = true;
	int32 CandidateIndex = Gadgets ? Candidates.IndexOfByKey(Gadgets->GetGadgetSlotClass(Index)) : 0;
	return CandidateIndex == INDEX_NONE ? 0 : CandidateIndex;
}

bool UBoarLoadoutPresenter::ChooseLabMode(int32 Index)
{
	if (!bLabContext || Index < 0 || Index >= LabModeCount)
		return false;

	LabMode = static_cast<EBoarLabMode>(Index);
	PendingCandidate = INDEX_NONE;
	// タブを変えたら、編集中のスロットの印も消す（装備タブへ戻ったらスロットの選択からやり直す）。
	bSlotChosen = false;
	RebuildCatalog();
	return true;
}

bool UBoarLoadoutPresenter::CancelPendingCandidate()
{
	if (PendingCandidate == INDEX_NONE)
		return false;
	PendingCandidate = INDEX_NONE;
	return true;
}

FText UBoarLoadoutPresenter::GetLabModeLabel(EBoarLabMode Mode) const
{
	switch (Mode)
	{
	case EBoarLabMode::Unlock:
		return Texts.LabModeUnlock;
	case EBoarLabMode::Test:
		return Texts.LabModeTest;
	default:
		return Texts.LabModeEquip;
	}
}

FText UBoarLoadoutPresenter::GetLabModeStatus() const
{
	return LabMode == EBoarLabMode::Unlock && bLabContext
			? Texts.LabStatusUnlock
			: LabMode == EBoarLabMode::Test && bLabContext
			? Texts.LabStatusTest
			: Texts.LabStatusEquip;
}

// 研究所の解放・Test対象選択・通常装備変更を振り分け、結果とViewに必要な更新指示を返します。
FBoarLoadoutActionResult UBoarLoadoutPresenter::ChooseCandidate(int32 Index)
{
	FBoarLoadoutActionResult Result;
	auto SetStatus = [&Result](const FText& Text, bool bError = false)
	{
		Result.Status = Text;
		Result.bError = bError;
	};

	if (!Gadgets || !Progress || !Candidates.IsValidIndex(Index))
		return Result;

	const auto* Def = Definition(Candidates[Index]);

	if (bLabContext && LabMode == EBoarLabMode::Unlock)
	{
		// 失敗の理由（解放済み・ギアチップ不足・保存失敗）を分けて伝える。判定はSubsystemの条件をそのまま使う。
		if (!Def)
			return Result;

		if (Progress->IsGadgetUnlocked(Def->GadgetId))
		{
			SetStatus(FText::Format(Texts.UnlockAlready, GadgetName(Candidates[Index], Texts)));
			return Result;
		}
		if (!Progress->CanUnlockGadget(Def->GadgetId))
		{
			SetStatus(FText::Format(Texts.UnlockNotEnough,
				FText::AsNumber(Progress->GetSpecialCoinCount()), FText::AsNumber(Def->RequiredSpecialCoinCount)), true);
			return Result;
		}

		// 解放と保存の成否はSubsystemが決める。成功（保存済み）のときだけ成功として返す（解放演出を付けるならこの成功の後）。
		const bool bOK = Progress->UnlockGadgetInLab(Def->GadgetId);
		Result.bUnlocked = bOK;
		Result.UnlockedGadgetId = bOK ? Def->GadgetId : NAME_None;
		SetStatus(bOK
				? FText::Format(Texts.UnlockSaved, GadgetName(Candidates[Index], Texts))
				: Texts.UnlockSaveFailed,
			!bOK);
		return Result;
	}

	if (bLabContext && LabMode == EBoarLabMode::Test)
	{
		const bool bOK = Progress->SelectTestGadget(Def ? Def->GadgetId : NAME_None);
		Result.bRefreshCandidates = true;
		SetStatus(!bOK
				? Texts.TestLocked
				: !Def
				? Texts.TestCleared
				: Def->TestLevel.IsNull()
				? Texts.TestSelectedNoLevel
				: Texts.TestSelected,
			!bOK);
		return Result;
	}

	// 未解放の候補は一覧に出さないが、解放状態が後から変わった場合に備えて装備前にも確かめる。
	if (Candidates[Index] && (!Def || !Progress->IsGadgetUnlocked(Def->GadgetId)))
	{
		SetStatus(Texts.EquipLocked, true);
		return Result;
	}
	// スロットを決める前に候補を選んだら、装備先を勝手に決めずにスロットを選ばせる（選んだスロットへ装備する）。
	if (!bSlotChosen)
	{
		PendingCandidate = Index;
		SetStatus(Texts.ChooseTargetSlot);
		Result.bFocusSlots = true;
		return Result;
	}
	PendingCandidate = INDEX_NONE;

	if (!Gadgets->SetGadgetSlot(SelectedSlot, Candidates[Index]))
	{
		SetStatus(Texts.EquipFailed, true);
		return Result;
	}

	const bool bSaved = Gadgets->WasLastLoadoutSaveSuccessful();

	SetStatus(Gadgets->IsTemporaryLoadout()
			? Texts.EquipTemporary
			: bSaved
			? Texts.EquipSaved
			: Texts.EquipSaveFailed,
		!bSaved && !Gadgets->IsTemporaryLoadout());
	Result.bFocusSlots = true;
	Result.bEquipped = bSaved || Gadgets->IsTemporaryLoadout();
	return Result;
}
