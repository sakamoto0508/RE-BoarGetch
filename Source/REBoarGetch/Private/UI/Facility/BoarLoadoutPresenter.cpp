#include "UI/Facility/BoarLoadoutPresenter.h"
#include "Gadget/GadgetComponent.h"
#include "Core/BoarGameInstance.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Player/BoarPlayerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"

#define LOCTEXT_NAMESPACE "BoarLoadoutPresenter"

namespace
{
	const UGadgetDataAsset* Definition(TSubclassOf<AGadgetBase> Class)
	{
		return Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
	}

	FText GadgetName(TSubclassOf<AGadgetBase> Class)
	{
		if (!Class)
			return LOCTEXT("EmptySlotName", "空き");

		const auto* Def = Definition(Class);
		return Def && !Def->DisplayName.IsEmpty() ? Def->DisplayName : LOCTEXT("UnnamedGadget", "名称未設定");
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

// 先頭の空き候補を確保し、抽象クラス・未定義・重複GadgetIdを除いてカタログ順に並べます。
void UBoarLoadoutPresenter::RebuildCatalog()
{
	Candidates.Reset();
	Candidates.Add(nullptr);
	// 一覧を作り直すと添字が変わり得るため、装備先待ちの候補は取り消す。
	PendingCandidate = INDEX_NONE;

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
		Candidates.Add(Class);
	}
}

// 装備定義を表示用のテキストとアイコンに変換し、Viewへモデルの詳細を持ち込ませません。
FBoarLoadoutEntryViewData UBoarLoadoutPresenter::BuildDetails(TSubclassOf<AGadgetBase> Class) const
{
	FBoarLoadoutEntryViewData Data;
	const auto* Def = Definition(Class);
	Data.Name = GadgetName(Class);
	Data.Role = Def ? Def->RoleText : FText::GetEmpty();
	Data.Description = Def ? Def->Description : LOCTEXT("EmptySlotDescription", "このスロットには何も装備しません。");
	Data.Icon = Def ? Def->DisplayIcon.Get() : nullptr;
	return Data;
}

FBoarLoadoutEntryViewData UBoarLoadoutPresenter::GetSlot(int32 Index) const
{
	auto Data = BuildDetails(Gadgets ? Gadgets->GetGadgetSlotClass(Index) : nullptr);
	const TCHAR* Directions[] = {TEXT("↑"), TEXT("←"), TEXT("→"), TEXT("↓")};

	if (Index >= 0 && Index < GetSlotCount())
		Data.Label = FText::Format(LOCTEXT("SlotLabel", "Slot {0} {1}  /  {2}"), FText::AsNumber(Index + 1),
			FText::AsCultureInvariant(Directions[Index]), Data.Name);
	Data.bSelected = Index == SelectedSlot;
	return Data;
}

FName UBoarLoadoutPresenter::GetCandidateGadgetId(int32 Index) const
{
	const auto* Def = Candidates.IsValidIndex(Index) ? Definition(Candidates[Index]) : nullptr;
	return Def ? Def->GadgetId : NAME_None;
}

FBoarLoadoutEntryViewData UBoarLoadoutPresenter::GetCandidate(int32 Index) const
{
	if (!Progress || !Candidates.IsValidIndex(Index))
		return {};

	auto Data = BuildDetails(Candidates[Index]);
	const auto* Def = Definition(Candidates[Index]);
	FText Label = Index == 0
			? (LabMode == EBoarLabMode::Test
				? LOCTEXT("ClearTestTarget", "Test対象を解除")
				: LabMode == EBoarLabMode::Unlock
				? LOCTEXT("ChooseUnlockTarget", "解放したいGadgetを選択")
				: LOCTEXT("ClearSlot", "スロットを空にする"))
			: GadgetName(Candidates[Index]);

	if (Def && !Progress->IsGadgetUnlocked(Def->GadgetId))
		Label = FText::Format(LOCTEXT("LockedCandidate", "LOCKED  {0}  /  Coin {1} / {2}"), Label,
			FText::AsNumber(Progress->GetSpecialCoinCount()),
			FText::AsNumber(Def->RequiredSpecialCoinCount));
	Data.Label = Label;
	// Test対象の選択中はTest対象を、装備の変更中は編集中のスロットに今装備しているガジェットを「決定済み」として示す。
	Data.bSelected = LabMode == EBoarLabMode::Test
			? Def && Def->GadgetId == Progress->GetSelectedTestGadget()
			: LabMode == EBoarLabMode::Equip && Gadgets && Candidates[Index] == Gadgets->GetGadgetSlotClass(SelectedSlot);
	return Data;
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
	return true;
}

FText UBoarLoadoutPresenter::GetLabModeLabel(EBoarLabMode Mode)
{
	switch (Mode)
	{
	case EBoarLabMode::Unlock:
		return LOCTEXT("LabModeUnlock", "ガジェットを解放");
	case EBoarLabMode::Test:
		return LOCTEXT("LabModeTest", "Test対象を選択");
	default:
		return LOCTEXT("LabModeEquip", "装備を変更");
	}
}

FText UBoarLoadoutPresenter::GetLabModeStatus() const
{
	return LabMode == EBoarLabMode::Unlock
			? LOCTEXT("LabStatusUnlock", "累計Coin条件を満たすGadgetを選択すると解放します。Coinは消費しません。")
			: LabMode == EBoarLabMode::Test
			? LOCTEXT("LabStatusTest", "装備Slotとは別にTest対象を選択します。")
			: LOCTEXT("LabStatusEquip", "Slotを選び、装備候補を決定してください。");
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
		// 失敗の理由（解放済み・Coin不足・保存失敗）を分けて伝える。判定はSubsystemの条件をそのまま使う。
		if (!Def)
		{
			SetStatus(LOCTEXT("UnlockNoTarget", "解放するGadgetを選んでください。"), true);
			return Result;
		}

		const bool bAlreadyUnlocked = Progress->IsGadgetUnlocked(Def->GadgetId);
		const bool bCanUnlock = Progress->CanUnlockGadget(Def->GadgetId);
		const bool bOK = bCanUnlock && Progress->UnlockGadgetInLab(Def->GadgetId);
		Result.bUnlocked = bOK;
		SetStatus(bOK
				? LOCTEXT("UnlockSaved", "解放・保存しました。Coinは消費しません。")
				: bAlreadyUnlocked
				? LOCTEXT("UnlockAlready", "このGadgetは解放済みです。")
				: !bCanUnlock
				? FText::Format(LOCTEXT("UnlockNotEnoughCoin", "累計Coinが足りません（{0} / {1}）。"),
					FText::AsNumber(Progress->GetSpecialCoinCount()), FText::AsNumber(Def->RequiredSpecialCoinCount))
				: LOCTEXT("UnlockSaveFailed", "解放を保存できませんでした。もう一度選ぶと再試行します。"),
			!bOK);
		return Result;
	}

	if (bLabContext && LabMode == EBoarLabMode::Test)
	{
		const bool bOK = Progress->SelectTestGadget(Def ? Def->GadgetId : NAME_None);
		Result.bRefreshCandidates = true;
		SetStatus(!bOK
				? LOCTEXT("TestLocked", "未解放のGadgetはTestできません。")
				: !Def
				? LOCTEXT("TestCleared", "Test対象を解除しました。")
				: Def->TestLevel.IsNull()
				? LOCTEXT("TestSelectedNoLevel", "Test対象を選択しました。専用Levelは未登録です。")
				: LOCTEXT("TestSelected", "Test対象を選択しました。画面を閉じてTest Portalへ進んでください。"),
			!bOK);
		return Result;
	}

	// 未解放の候補は装備できない。何も起きないと押せたか分からないので、理由を出す。
	if (Candidates[Index] && (!Def || !Progress->IsGadgetUnlocked(Def->GadgetId)))
	{
		SetStatus(LOCTEXT("EquipLocked", "未解放のGadgetは装備できません。Gadget Labで解放してください。"), true);
		return Result;
	}
	// スロットを決める前に候補を選んだら、装備先を勝手に決めずにスロットを選ばせる（選んだスロットへ装備する）。
	if (!bSlotChosen)
	{
		PendingCandidate = Index;
		SetStatus(LOCTEXT("ChooseTargetSlot", "装備するスロットを選んでください。"));
		Result.bFocusSlots = true;
		return Result;
	}
	PendingCandidate = INDEX_NONE;

	if (!Gadgets->SetGadgetSlot(SelectedSlot, Candidates[Index]))
	{
		SetStatus(LOCTEXT("EquipFailed", "装備を変更できませんでした。"), true);
		return Result;
	}

	const bool bSaved = Gadgets->WasLastLoadoutSaveSuccessful();

	SetStatus(Gadgets->IsTemporaryLoadout()
			? LOCTEXT("EquipTemporary", "Test用の装備を変更しました。通常の装備設定は維持されます。")
			: bSaved
			? LOCTEXT("EquipSaved", "装備を変更・保存しました。")
			: LOCTEXT("EquipSaveFailed", "装備は変更されましたが保存に失敗しました。同じ候補を選ぶと再試行します。"),
		!bSaved);
	Result.bFocusSlots = true;
	Result.bEquipped = bSaved || Gadgets->IsTemporaryLoadout();
	return Result;
}

#undef LOCTEXT_NAMESPACE
