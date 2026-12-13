#include "Core/BoarGameInstance.h"
#include "REBoarGetch.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Core/BoarFacilityGameMode.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"

#if !UE_BUILD_SHIPPING
namespace BoarSaveDebug
{
	/** PIEでの保存失敗の確認用。1にすると、ディスクへ書く前に保存を失敗させます。Shippingには含まれません。 */
	static int32 SimulateSaveFailure = 0;
	static FAutoConsoleVariableRef CVarSimulateSaveFailure(
		TEXT("Boar.Save.SimulateFailure"),
		SimulateSaveFailure,
		TEXT("保存失敗の確認用：1 = すべての保存を失敗させる（ディスクには書かない）、0 = 通常。"),
		ECVF_Cheat);
}
#endif

void UBoarGameInstance::Init()
{
	Super::Init();

	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, SaveUserIndex))
	{
		Progress = Cast<UBoarSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex));
		bSaveLoadFailed = !Progress;
	}

	if (Progress)
		UpdateUnlockedGadgets(Progress);
	else
		Progress = CreateInitialProgress();

	// 読めないセーブは同じ内容の退避コピーを確認できたときだけ新規の進行で上書きしてよい。
	// 退避できなければ従来どおり保存を禁止し、元のファイルを守る。
	if (bSaveLoadFailed)
		bSaveLoadFailed = !BackupUnreadableSave();

	if (bSaveLoadFailed)
		UE_LOG(LogREBoarGetch, Error, TEXT("[Save] 既存のセーブを読み込めず退避もできないため、上書き保存を無効にします。"));
}

bool UBoarGameInstance::BackupUnreadableSave()
{
	// UGameplayStaticsと同じSaveGameSystemを使い、プラットフォームごとの保存先の違いに依存しない。
	ISaveGameSystem* SaveSystem = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	TArray<uint8> RawData;
	if (!SaveSystem || !SaveSystem->LoadGame(false, *SaveSlotName, SaveUserIndex, RawData))
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Save] 読み込めないセーブ %s の中身を取得できないため、退避できません。"), *SaveSlotName);
		return false;
	}

	// 既存の退避ファイルを上書きしないよう、使われていない名前になるまで連番を付ける。
	const FString BaseName = FString::Printf(TEXT("%s_Unreadable_%s"), *SaveSlotName, *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	FString BackupName = BaseName;
	for (int32 Suffix = 1; SaveSystem->DoesSaveGameExist(*BackupName, SaveUserIndex); ++Suffix)
		BackupName = FString::Printf(TEXT("%s_%d"), *BaseName, Suffix);

	// 書き込みの成功だけでは中身を保証できないため、読み戻して元と同じバイト列か確かめる。
	TArray<uint8> Written;
	if (!SaveSystem->SaveGame(false, *BackupName, SaveUserIndex, RawData)
		|| !SaveSystem->LoadGame(false, *BackupName, SaveUserIndex, Written) || Written != RawData)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Save] 読み込めないセーブ %s を %s へ退避できませんでした。"), *SaveSlotName, *BackupName);
		return false;
	}

	UnreadableSaveBackupName = BackupName;
	UE_LOG(LogREBoarGetch, Warning, TEXT("[Save] 読み込めないセーブ %s を %s へ退避し、新しい進行で開始します（元の %s は次の保存で置き換わります）。"),
		*SaveSlotName, *BackupName, *SaveSlotName);
	return true;
}

bool UBoarGameInstance::SaveCandidate(UBoarSaveGame* Candidate)
{
	// ディスク保存が成功してから正本と購読者へ公開する。失敗した候補は現在の進行へ混ぜない。
#if !UE_BUILD_SHIPPING
	const bool bSimulatedFailure = BoarSaveDebug::SimulateSaveFailure != 0;
#else
	constexpr bool bSimulatedFailure = false;
#endif
	if (!Candidate || bSaveLoadFailed || bSimulatedFailure || !UGameplayStatics::SaveGameToSlot(Candidate, SaveSlotName, SaveUserIndex))
	{
		// 自動テスト（AddExpectedError）がこの文言を照合しているため英語のまま。
		UE_LOG(LogREBoarGetch, Error, TEXT("[Save] Progress could not be saved."));
		return false;
	}

	const bool bNewUnlocks = !Progress || Candidate->UnlockedGadgetIds.Num() > Progress->UnlockedGadgetIds.Num();
	Progress = Candidate;

	// 新しい進行が元のスロットへ書けた時点で、退避の案内は役目を終える。
	UnreadableSaveBackupName.Reset();

	if (bNewUnlocks)
	{
		OnGadgetsUnlocked.Broadcast();

		if (auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>())
			Gadgets->OnGadgetsUnlocked.Broadcast();
	}

	OnProgressChanged.Broadcast();
	return true;
}

bool UBoarGameInstance::CommitClearedRun(FStageRunData& Run)
{
	// NEW判定は保存前の履歴で固定し、同じRunの保存再試行でも結果表示を変えない。
	if (!Progress || Run.StageId.IsNone())
		return false;

	Progress->FreezeRunResult(Run);
	UBoarSaveGame* Candidate = DuplicateObject<UBoarSaveGame>(Progress, this);
	if (!Candidate->MergeClearedRun(Run))
		return false;

	UpdateUnlockedGadgets(Candidate);
	return SaveCandidate(Candidate);
}

bool UBoarGameInstance::SaveLastAttemptedStage(FName StageId)
{
	if (!Progress || StageId.IsNone())
		return false;

	UBoarSaveGame* Candidate = DuplicateObject<UBoarSaveGame>(Progress, this);
	Candidate->LastAttemptedStageId = StageId;
	return SaveCandidate(Candidate);
}

UBoarSaveGame* UBoarGameInstance::CreateInitialProgress()
{
	UBoarSaveGame* Initial = NewObject<UBoarSaveGame>(this);
	UpdateUnlockedGadgets(Initial);
	return Initial;
}

bool UBoarGameInstance::ResetProgress()
{
	// 先にファイルを消すと、新しい進行を書けなかったときに元の進行まで失う。
	// 通常の保存と同じく、初期状態の候補で上書きできてから正本を差し替える。古い進行への参照が残らないので、次の保存で復活もしない。
	if (!SaveCandidate(CreateInitialProgress()))
		return false;

	// Progressの外にある、前の進行を前提にした一時的な選択も捨てる。
	ClearTestGadget();
	OnArchiveDisplaysChanged.Broadcast();
	UE_LOG(LogREBoarGetch, Log, TEXT("[Save] 進行データを初期状態に戻しました（スロット %s）。"), *SaveSlotName);
	return true;
}

bool UBoarGameInstance::SaveGadgetLoadout(const TArray<FName>& Ids)
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	if (!Progress || !Gadgets || !Gadgets->IsLoadoutValid(Ids))
		return false;

	UBoarSaveGame* Candidate = DuplicateObject<UBoarSaveGame>(Progress, this);
	Candidate->GadgetLoadout = Ids;
	Candidate->bHasSavedLoadout = true;
	return SaveCandidate(Candidate);
}

const TArray<TObjectPtr<UStageConfig>>& UBoarGameInstance::GetStageCatalog(const UObject* WorldContext)
{
	static const TArray<TObjectPtr<UStageConfig>> Empty;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const auto* Instance = World ? World->GetGameInstance<UBoarGameInstance>() : nullptr;
	return Instance ? Instance->StageCatalog : Empty;
}

bool UBoarGameInstance::IsStageUnlocked(const UStageConfig* Config) const
{
	return Config && (Config->UnlockCondition.RequiredClearedStageId.IsNone()
		|| (Progress && Progress->ClearedStageIds.Contains(Config->UnlockCondition.RequiredClearedStageId)));
}

bool UBoarGameInstance::SaveArchiveDisplays(const TArray<FName>& Ids)
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>() : nullptr;
	if (!Progress || !Mode || !Mode->bArchive)
		return false;

	auto* Candidate = DuplicateObject<UBoarSaveGame>(Progress, this);
	if (!Candidate->SetArchiveDisplays(Ids) || !SaveCandidate(Candidate))
		return false;

	OnArchiveDisplaysChanged.Broadcast();
	return true;
}

TArray<FName> UBoarGameInstance::GetArchiveDisplayIds() const
{
	if (Progress)
		return Progress->ResolveArchiveDisplays();

	TArray<FName> Empty;
	Empty.SetNum(UBoarSaveGame::ArchiveDisplaySlotCount);
	return Empty;
}

bool UBoarGameInstance::AssignArchiveDisplay(int32 Slot, FName Id)
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarFacilityGameMode>() : nullptr;
	if (!Progress || !Mode || !Mode->bArchive)
		return false;

	auto* Candidate = DuplicateObject<UBoarSaveGame>(Progress, this);
	if (!Candidate->AssignArchiveDisplay(Slot, Id) || !SaveCandidate(Candidate))
		return false;

	OnArchiveDisplaysChanged.Broadcast();
	return true;
}

bool UBoarGameInstance::IsGadgetUnlocked(FName GadgetId) const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->IsGadgetUnlocked(GadgetId) : false;
}

TSubclassOf<AGadgetBase> UBoarGameInstance::FindGadgetClass(FName Id) const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->FindGadgetClass(Id) : nullptr;
}

int32 UBoarGameInstance::GetSpecialCoinCount() const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->GetSpecialCoinCount() : 0;
}

bool UBoarGameInstance::CanUnlockGadget(FName Id) const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->CanUnlockGadget(Id) : false;
}

bool UBoarGameInstance::IsInGadgetLab() const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->IsInGadgetLab() : false;
}

FName UBoarGameInstance::GetSelectedTestGadget() const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->GetSelectedTestGadget() : NAME_None;
}

TSoftObjectPtr<UWorld> UBoarGameInstance::GetSelectedTestLevel() const
{
	const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets ? Gadgets->GetSelectedTestLevel() : TSoftObjectPtr<UWorld>();
}

bool UBoarGameInstance::UnlockGadgetInLab(FName Id)
{
	auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets && Gadgets->UnlockGadgetInLab(Id);
}

bool UBoarGameInstance::SelectTestGadget(FName Id)
{
	auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>();
	return Gadgets && Gadgets->SelectTestGadget(Id);
}

void UBoarGameInstance::ClearTestGadget()
{
	if (auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>())
		Gadgets->ClearTestGadget();
}

void UBoarGameInstance::UpdateUnlockedGadgets(UBoarSaveGame* Candidate) const
{
	if (const auto* Gadgets = GetSubsystem<UBoarGadgetSubsystem>())
		Gadgets->UpdateInitialUnlocks(Candidate);
}
