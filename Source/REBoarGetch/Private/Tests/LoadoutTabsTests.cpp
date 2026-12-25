#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarFacilityGameMode.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "GadgetDataAsset.h"
#include "Save/BoarSaveGame.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "UI/Facility/BoarLoadoutWidget.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"

// Gadget Labの装備画面のタブ（装備・解放・試用）と、Pauseの装備画面の回帰テスト。
// ユーザーのセーブに触れないよう、存在しない専用スロットを使い、書き込みも失敗させる（保存失敗の扱いもここで確かめる）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarLoadoutTabsTest, "REBoarGetch.Spec.LoadoutTabs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	const TCHAR* NetPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
	const TCHAR* RadarPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C");
	const TCHAR* LoadoutWidgetPath = TEXT("/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C");

	TArray<FName> CandidateIds(const UBoarLoadoutPresenter* Presenter)
	{
		TArray<FName> Ids;
		for (int32 Index = 0; Index < Presenter->GetCandidateCount(); ++Index)
			Ids.Add(Presenter->GetCandidateGadgetId(Index));
		return Ids;
	}

	bool IsShown(const UUserWidget* Widget, FName Name)
	{
		const UWidget* Found = Widget && Widget->WidgetTree ? Widget->WidgetTree->FindWidget(Name) : nullptr;
		return Found && Found->GetVisibility() != ESlateVisibility::Collapsed && Found->GetVisibility() != ESlateVisibility::Hidden;
	}
}

bool FBoarLoadoutTabsTest::RunTest(const FString& Parameters)
{
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, NetPath);
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, RadarPath);
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!TestTrue(TEXT("本編のガジェットとPlayer"), NetClass && RadarClass && PlayerClass))
		return false;
	const UGadgetDataAsset* NetDef = NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	const UGadgetDataAsset* RadarDef = RadarClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	if (!TestTrue(TEXT("ガジェット定義"), NetDef && RadarDef))
		return false;
	const FName NetId = NetDef->GadgetId;
	const FName RadarId = RadarDef->GadgetId;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	Instance->SaveSlotName = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->GadgetCatalog = {NetClass, RadarClass};
	Instance->InitializeStandalone();
	Instance->bSaveLoadFailed = true;
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	// 必要枚数はメモリ上だけ変える（スコープを抜けると戻る。Packageは保存しない）。
	TGuardValue<int32> RadarNeed(const_cast<UGadgetDataAsset*>(RadarDef)->RequiredSpecialCoinCount, 2);
	Instance->Progress->UnlockedGadgetIds = {NetId};
	Instance->Progress->SpecialCoinIds.Reset();

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass);
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	if (!TestTrue(TEXT("Lab・Controller・Player"), PC && Player && Gadgets && World->GetAuthGameMode<ABoarFacilityGameMode>()))
		return false;
	PC->Possess(Player);
	Player->GetGadgetComponent()->InitializeResolvedLoadout({NetClass, nullptr, nullptr, nullptr}, Gadgets, true);

	auto* Presenter = NewObject<UBoarLoadoutPresenter>();
	if (!TestTrue(TEXT("Labで接続"), Presenter->Initialize(PC, true) && Presenter->IsLabContext()))
		return false;

	// 装備タブ：解放済みだけ（先頭は空にする行）。未解放のレーダーは出さない。
	TestEqual(TEXT("装備タブが既定"), static_cast<int32>(Presenter->GetLabMode()), static_cast<int32>(EBoarLabMode::Equip));
	TestTrue(TEXT("装備タブは空＋解放済みだけ"), CandidateIds(Presenter) == TArray<FName>({NAME_None, NetId}));
	TestFalse(TEXT("スロットを決める前は編集中の印を出さない"), Presenter->GetSlot(0).bSelected);
	TestTrue(TEXT("装備中のスロットを行に出す"), Presenter->GetCandidate(1).Label.ToString().Contains(TEXT("装備中")));

	// 解放タブ：カタログのすべて。状態は「解放済み」「条件未達成」「解放できる」を見分ける。
	TestTrue(TEXT("解放タブへ"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Unlock)));
	TestTrue(TEXT("解放タブはカタログのすべて（空の行なし）"), CandidateIds(Presenter) == TArray<FName>({NetId, RadarId}));
	TestTrue(TEXT("解放済み"), Presenter->GetCandidate(0).UnlockState == EBoarGadgetUnlockState::Unlocked && Presenter->GetCandidate(0).bSelected);
	const FBoarLoadoutEntryViewData Locked = Presenter->GetCandidate(1);
	TestTrue(TEXT("条件未達成"), Locked.UnlockState == EBoarGadgetUnlockState::Locked && !Locked.bSelected);
	TestTrue(TEXT("条件未達成の理由（あと何枚）を出す"), Locked.State.ToString().Contains(TEXT("あと 2枚")));
	TestTrue(TEXT("表記はギアチップ"), Locked.State.ToString().Contains(TEXT("ギアチップ")) && !Locked.State.ToString().Contains(TEXT("Coin")));
	TestTrue(TEXT("左列は累計ギアチップ"), Presenter->GetInfoBody().ToString().StartsWith(TEXT("0 枚")));

	// 解放タブの左列：解放済みは映像、未解放は砂嵐だけ（映像は渡さない）。どちらも下に枚数を出す。
	const FBoarLoadoutEntryViewData Done = Presenter->GetCandidate(0);
	TestTrue(TEXT("解放済みは映像と所持枚数"), Done.bShowPreview && !Done.bPreviewNoSignal && Done.PreviewClip.IsPlayable()
		&& Done.PreviewCaption.ToString().Contains(TEXT("0")) && !Done.PreviewTitle.IsEmpty());
	TestTrue(TEXT("未解放は砂嵐だけで、映像を渡さない"), Locked.bShowPreview && Locked.bPreviewNoSignal && !Locked.PreviewClip.Sheet);
	TestTrue(TEXT("未解放は所持・必要枚数"), Locked.PreviewCaption.ToString().Contains(TEXT("所持 0 ／ 必要 2")));

	const FBoarLoadoutActionResult AlreadyUnlocked = Presenter->ChooseCandidate(0);
	TestTrue(TEXT("解放済みは解放し直さない"), !AlreadyUnlocked.bUnlocked && !AlreadyUnlocked.bError && !AlreadyUnlocked.Status.IsEmpty());
	const FBoarLoadoutActionResult NotEnough = Presenter->ChooseCandidate(1);
	TestTrue(TEXT("条件未達成は解放しない"), !NotEnough.bUnlocked && NotEnough.bError && !Gadgets->IsGadgetUnlocked(RadarId));

	Instance->Progress->SpecialCoinIds = {TEXT("C1"), TEXT("C2")};
	TestTrue(TEXT("解放できる"), Presenter->GetCandidate(1).UnlockState == EBoarGadgetUnlockState::Unlockable);
	TestTrue(TEXT("解放できても、解放するまでは砂嵐"), Presenter->GetCandidate(1).bPreviewNoSignal);
	AddExpectedError(TEXT("\\[Save\\] Progress could not be saved\\."), EAutomationExpectedErrorFlags::Contains, 1);
	const FBoarLoadoutActionResult SaveFailed = Presenter->ChooseCandidate(1);
	TestTrue(TEXT("保存に失敗したら成功に見せない"), !SaveFailed.bUnlocked && SaveFailed.bError && SaveFailed.UnlockedGadgetId.IsNone());
	TestFalse(TEXT("保存失敗では解放されない"), Gadgets->IsGadgetUnlocked(RadarId));
	TestEqual(TEXT("ギアチップは減らない"), Gadgets->GetSpecialCoinCount(), 2);

	// 解放済みになれば、装備・試用タブにも自動で出る（GadgetIdで分岐しない）。
	Instance->Progress->UnlockedGadgetIds.Add(RadarId);
	Presenter->RebuildCatalog();
	TestTrue(TEXT("解放後は解放済みの表示"), Presenter->GetCandidate(1).UnlockState == EBoarGadgetUnlockState::Unlocked);
	TestTrue(TEXT("解放すると映像に替わる"), !Presenter->GetCandidate(1).bPreviewNoSignal && Presenter->GetCandidate(1).PreviewClip.IsPlayable());

	// 試用タブ：解放済みだけ。フォーカス（表示データの取得）だけでは対象を変えず、決定で変える。
	TestTrue(TEXT("試用タブへ"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Test)));
	TestTrue(TEXT("試用タブは解除＋解放済み"), CandidateIds(Presenter) == TArray<FName>({NAME_None, NetId, RadarId}));
	TestTrue(TEXT("未選択を示す"), Presenter->GetInfoBody().ToString().StartsWith(TEXT("未選択")));
	Presenter->GetCandidate(2);
	TestTrue(TEXT("見ただけでは変わらない"), Gadgets->GetSelectedTestGadget().IsNone());
	TestTrue(TEXT("試用プレビューはガジェットの行だけ"), Presenter->GetCandidate(1).bShowPreview && Presenter->GetCandidate(2).bShowPreview
		&& !Presenter->GetCandidate(0).bShowPreview);
	const FBoarLoadoutActionResult Picked = Presenter->ChooseCandidate(Presenter->FindCandidate(RadarId));
	TestTrue(TEXT("決定でTest対象にする"), !Picked.bError && Gadgets->GetSelectedTestGadget() == RadarId);
	TestTrue(TEXT("現在のTest対象を示す"), Presenter->GetCandidate(2).bSelected
		&& Presenter->GetInfoBody().ToString().StartsWith(RadarDef->DisplayName.ToString()));
	TestTrue(TEXT("Test対象の選択は装備を変えない"), Player->GetGadgetComponent()->GetGadgetSlotClass(1) == nullptr);

	// 装備タブへ戻る：レーダーも候補に出る。候補を先に選ぶと装備先待ち、戻るで取り消せる。
	TestTrue(TEXT("装備タブへ"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Equip)));
	TestTrue(TEXT("解放したガジェットが装備候補に出る"), CandidateIds(Presenter) == TArray<FName>({NAME_None, NetId, RadarId}));
	TestFalse(TEXT("装備タブでは試用プレビューを出さない"), Presenter->GetCandidate(1).bShowPreview);
	const FBoarLoadoutActionResult Pending = Presenter->ChooseCandidate(2);
	TestTrue(TEXT("装備先待ち"), Pending.bFocusSlots && Presenter->GetPendingCandidate() == 2);
	TestTrue(TEXT("戻るで取り消す"), Presenter->CancelPendingCandidate() && Presenter->GetPendingCandidate() == INDEX_NONE);
	TestFalse(TEXT("待っていなければ何もしない"), Presenter->CancelPendingCandidate());
	TestEqual(TEXT("スロットを決める"), Presenter->ChooseSlot(1), 0);
	TestTrue(TEXT("編集中のスロットの印"), Presenter->GetSlot(1).bSelected && !Presenter->GetSlot(0).bSelected);
	TestTrue(TEXT("タブを変えると編集中の印は消える"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Unlock))
		&& !Presenter->IsSlotChosen());
	Presenter->Shutdown();

	// Pauseの装備画面：タブ（解放・試用）は使えず、未解放は出さない。
	Instance->Progress->UnlockedGadgetIds = {NetId};
	TestTrue(TEXT("Pauseで接続"), Presenter->Initialize(PC, false) && !Presenter->IsLabContext());
	TestFalse(TEXT("Pauseでは解放タブにできない"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Unlock)));
	TestTrue(TEXT("Pauseは解放済みだけ"), CandidateIds(Presenter) == TArray<FName>({NAME_None, NetId}));
	TestTrue(TEXT("Pauseの見出しは装備候補"), Presenter->GetCandidatesCaption().ToString() == TEXT("装備候補")
		&& Presenter->GetInfoTitle().IsEmpty());
	Presenter->Shutdown();

	// 画面（WBP）：Labは最初のタブを指定でき、タブの欄と強調対象（今のタブ以外へのタブ・今のタブの候補）を返す。
	// CreateWidget(PC)はPlayerが付いたControllerにしか作らない。画面（Viewport）は無いまま、LocalPlayerだけを付ける。
	const TSubclassOf<UBoarLoadoutWidget> WidgetClass = LoadClass<UBoarLoadoutWidget>(nullptr, LoadoutWidgetPath);
	if (!TestNotNull(TEXT("装備画面のWBP"), WidgetClass.Get()))
		return false;
	PC->SetAsLocalPlayerController();
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	LocalPlayer->PlayerController = PC;
	PC->Player = LocalPlayer;
	// BeginPlay前のWorldではControllerの一覧に入らず、WidgetのOwning Player（LocalPlayer経由）を引けないため明示的に加える。
	World->AddController(PC);
	ON_SCOPE_EXIT
	{
		PC->Player = nullptr;
		LocalPlayer->PlayerController = nullptr;
	};

	Instance->Progress->SpecialCoinIds = {TEXT("C1"), TEXT("C2")};
	auto* Lab = CreateWidget<UBoarLoadoutWidget>(PC, WidgetClass);
	if (!TestNotNull(TEXT("Labの装備画面"), Lab))
		return false;
	Lab->SetLabContext(true);
	Lab->SetInitialLabMode(EBoarLabMode::Unlock);
	Lab->TakeWidget();
	EBoarLabMode Mode = EBoarLabMode::Equip;
	TArray<TPair<EBoarLabMode, UWidget*>> OtherTabs;
	TestTrue(TEXT("Labはタブを持つ"), Lab->GetLabModeTargets(Mode, OtherTabs));
	TestTrue(TEXT("指定したタブで開く"), Mode == EBoarLabMode::Unlock);
	TestEqual(TEXT("今のタブ以外の2つを強調対象にする"), OtherTabs.Num(), 2);
	TArray<TPair<FName, UWidget*>> Entries;
	Lab->GetCandidateEntries(Entries);
	TestTrue(TEXT("解放タブの候補（未解放を含む）"), Entries.Num() == 2 && Entries[1].Key == RadarId);
	TestTrue(TEXT("タブの欄を出す"), IsShown(Lab, TEXT("TabBar")));
	TestTrue(TEXT("解放タブは情報の列"), IsShown(Lab, TEXT("InfoArea")) && !IsShown(Lab, TEXT("SlotsArea")));
	Lab->RemoveFromParent();

	auto* Pause = CreateWidget<UBoarLoadoutWidget>(PC, WidgetClass);
	if (!TestNotNull(TEXT("Pauseの装備画面"), Pause))
		return false;
	Pause->SetInitialLabMode(EBoarLabMode::Test);
	Pause->TakeWidget();
	TestFalse(TEXT("Pauseはタブを持たない"), Pause->GetLabModeTargets(Mode, OtherTabs));
	TestFalse(TEXT("Pauseはタブの欄を出さない"), IsShown(Pause, TEXT("TabBar")));
	TestTrue(TEXT("Pauseは装備枠の列"), IsShown(Pause, TEXT("SlotsArea")) && !IsShown(Pause, TEXT("InfoArea")));
	Pause->GetCandidateEntries(Entries);
	TestTrue(TEXT("Pauseの候補は解放済みだけ"), Entries.Num() == 1 && Entries[0].Key == NetId);
	Pause->RemoveFromParent();
	return true;
}
#endif
