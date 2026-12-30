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
#include "Kismet/GameplayStatics.h"
#include "Components/TextBlock.h"
#include "UI/CRT/BoarCRTMenuEntry.h"
#include "UI/Facility/BoarGadgetUnlockRevealWidget.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "UI/Facility/BoarLoadoutWidget.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"

// ガジェットギアの解放演出の回帰テスト。
// 演出は「解放と保存が成功した、新しい解放」でだけ1回開き、保存失敗・解放済み・ギアチップ条件の達成・開き直しでは開かない。
// スキップ・確認・画面の破棄で、演出の状態とSEが残らず、解放状態とギアチップは保存どおりに保たれることを確かめる。
// 保存の成功を確かめるため専用のスロットへ書き、終了時に消す（ユーザーのセーブには触れない）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetUnlockRevealTest, "REBoarGetch.Spec.GadgetUnlockReveal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	const TCHAR* RevealNetPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
	const TCHAR* RevealRadarPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C");
	const TCHAR* RevealLoadoutPath = TEXT("/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C");
}

bool FBoarGadgetUnlockRevealTest::RunTest(const FString& Parameters)
{
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, RevealNetPath);
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, RevealRadarPath);
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	const auto LoadoutClass = LoadClass<UBoarLoadoutWidget>(nullptr, RevealLoadoutPath);
	if (!TestTrue(TEXT("本編のガジェット・Player・装備画面"), NetClass && RadarClass && PlayerClass && LoadoutClass))
		return false;
	auto* RadarDef = const_cast<UGadgetDataAsset*>(RadarClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition());
	const UGadgetDataAsset* NetDef = NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	if (!TestTrue(TEXT("ガジェット定義"), NetDef && RadarDef))
		return false;
	TestTrue(TEXT("装備画面に解放演出が設定されている"), LoadoutClass->GetDefaultObject<UBoarLoadoutWidget>()->UnlockRevealClass != nullptr);
	const FName NetId = NetDef->GadgetId;
	const FName RadarId = RadarDef->GadgetId;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	const FString SlotName = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->SaveSlotName = SlotName;
	Instance->GadgetCatalog = {NetClass, RadarClass};
	Instance->InitializeStandalone();
	Instance->bSaveLoadFailed = false;
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		UGameplayStatics::DeleteGameInSlot(SlotName, 0);
	};

	// 必要枚数はメモリ上だけ変える（スコープを抜けると戻る。Packageは保存しない）。
	TGuardValue<int32> RadarNeed(RadarDef->RequiredSpecialCoinCount, 1);
	Instance->Progress->UnlockedGadgetIds = {NetId};
	Instance->Progress->SpecialCoinIds.Reset();

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass);
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	if (!TestTrue(TEXT("Lab・Controller・Player"), PC && Player && Gadgets && World->GetAuthGameMode<ABoarFacilityGameMode>()))
		return false;
	World->AddController(PC);
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	Player->GetGadgetComponent()->InitializeResolvedLoadout({NetClass, nullptr, nullptr, nullptr}, Gadgets, true);
	// CreateWidget(PC)はPlayerが付いたControllerにしか作らない。画面（Viewport）は無いまま、LocalPlayerだけを付ける。
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	LocalPlayer->PlayerController = PC;
	PC->Player = LocalPlayer;
	ON_SCOPE_EXIT
	{
		PC->Player = nullptr;
		LocalPlayer->PlayerController = nullptr;
	};

	// 研究所の装備画面を解放タブで開く（画面は無いのでSlateだけ作ってNativeConstructを通す）。
	// Slateの部品はここで持つ（手放すとNativeDestructが走る）。
	TArray<TSharedRef<SWidget>> SlateWidgets;
	auto OpenLoadout = [&]()
	{
		auto* Widget = CreateWidget<UBoarLoadoutWidget>(PC, LoadoutClass);
		if (Widget)
		{
			Widget->SetLabContext(true);
			Widget->SetInitialLabMode(EBoarLabMode::Unlock);
			SlateWidgets.Add(Widget->TakeWidget());
		}
		return Widget;
	};
	UBoarLoadoutWidget* Loadout = OpenLoadout();
	if (!TestTrue(TEXT("装備画面（解放タブ）"), Loadout && Loadout->Presenter && Loadout->Presenter->GetLabMode() == EBoarLabMode::Unlock))
		return false;
	ON_SCOPE_EXIT { Loadout->NativeDestruct(); };
	const int32 RadarIndex = Loadout->Presenter->FindCandidate(RadarId);
	const int32 NetIndex = Loadout->Presenter->FindCandidate(NetId);

	// 条件未達成：解放しない・演出なし。
	Loadout->ChooseCandidate(RadarIndex);
	TestEqual(TEXT("条件未達成では演出なし"), Loadout->UnlockRevealStarts, 0);

	// ギアチップの条件を満たしただけ（進行の通知・一覧の作り直し）：演出なし。
	Instance->Progress->SpecialCoinIds = {TEXT("C1")};
	Loadout->Presenter->RebuildCatalog();
	TestEqual(TEXT("条件の達成だけでは演出なし"), Loadout->UnlockRevealStarts, 0);
	TestFalse(TEXT("条件の達成だけでは解放されない"), Gadgets->IsGadgetUnlocked(RadarId));

	// 解放済み（初期解放のアミ）を決定：演出なし。
	Loadout->ChooseCandidate(NetIndex);
	TestEqual(TEXT("解放済みでは演出なし"), Loadout->UnlockRevealStarts, 0);

	// 保存失敗：解放されず、演出も開かない。
	Instance->bSaveLoadFailed = true;
	AddExpectedError(TEXT("\\[Save\\] Progress could not be saved\\."), EAutomationExpectedErrorFlags::Contains, 1);
	Loadout->ChooseCandidate(RadarIndex);
	TestEqual(TEXT("保存失敗では演出なし"), Loadout->UnlockRevealStarts, 0);
	TestFalse(TEXT("保存失敗では解放されない"), Gadgets->IsGadgetUnlocked(RadarId));
	Instance->bSaveLoadFailed = false;

	// 新しい解放と保存の成功：演出を1回だけ開く。連続した決定でも重ねない。
	Loadout->ChooseCandidate(RadarIndex);
	UBoarGadgetUnlockRevealWidget* Reveal = Loadout->UnlockReveal;
	TestTrue(TEXT("解放と保存が成功"), Gadgets->IsGadgetUnlocked(RadarId));
	TestEqual(TEXT("演出を1回開く"), Loadout->UnlockRevealStarts, 1);
	if (!TestNotNull(TEXT("演出の画面"), Reveal))
		return false;
	TestTrue(TEXT("演出の対象は解放したガジェット"), Reveal->GetGadgetId() == RadarId && Loadout->IsUnlockRevealActive());
	TestEqual(TEXT("出現から始まる"), Reveal->GetPhase(), EBoarUnlockRevealPhase::Opening);
	Loadout->ChooseCandidate(RadarIndex);
	Loadout->ChooseCandidate(RadarIndex);
	TestEqual(TEXT("連続した決定で重ならない"), Loadout->UnlockRevealStarts, 1);
	TestTrue(TEXT("同じ演出のまま"), Loadout->UnlockReveal == Reveal);
	TestFalse(TEXT("表示中に同じ演出をもう一度始めない"), Reveal->StartReveal(FBoarGadgetUnlockRevealData()));

	// 解放の仕様は変えない：ギアチップは減らない・自動で装備しない・自動でTest対象にしない。
	TestEqual(TEXT("ギアチップは減らない"), Gadgets->GetSpecialCoinCount(), 1);
	TestTrue(TEXT("自動で装備しない"), Player->GetGadgetComponent()->GetGadgetSlotClass(1) == nullptr
		&& !Instance->Progress->GadgetLoadout.Contains(RadarId));
	TestTrue(TEXT("自動でTest対象にしない"), Gadgets->GetSelectedTestGadget().IsNone());

	// 操作表記：演出中はスキップ、確認待ちは確認。確認ボタンはラボと同じ枠で、確認待ちの間だけ選択中の見た目にする。
	// 画面が無いので、Slateだけ作ってNativeConstructで部品を探させる。
	SlateWidgets.Add(Reveal->TakeWidget());
	if (!TestTrue(TEXT("操作表記と確認ボタンの枠"), Reveal->GuideText && Reveal->ConfirmFrame))
		return false;
	const FString SkipGuide = Reveal->GuideText->GetText().ToString();
	TestTrue(TEXT("演出中の表記はスキップ"), SkipGuide.EndsWith(FText::FormatNamed(Reveal->SkipFormat, TEXT("Key"), FText::GetEmpty()).ToString()));
	TestFalse(TEXT("演出中は確認ボタンを選択中にしない"), Reveal->ConfirmFrame->IsSelected());

	// 途中の時刻：段階は時間で進み、形成のSEは鳴らした分だけ（未設定でも進む）。
	Reveal->Advance(Reveal->MaterializeStart() + 0.01f);
	TestEqual(TEXT("時間で実体化まで進む"), Reveal->GetPhase(), EBoarUnlockRevealPhase::Materialize);
	TestFalse(TEXT("成功の前は成功SEを鳴らさない"), Reveal->bSuccessPlayed);

	// スキップ：確認待ちへ。成功のフィードバックは1回だけ。もう一度スキップしても変わらない。
	Reveal->SkipToConfirm();
	TestEqual(TEXT("スキップで確認待ち"), Reveal->GetPhase(), EBoarUnlockRevealPhase::AwaitConfirm);
	TestTrue(TEXT("確認待ちで表記が確認に替わる"), Reveal->GuideText->GetText().ToString().EndsWith(FText::FormatNamed(Reveal->ConfirmFormat, TEXT("Key"), FText::GetEmpty()).ToString()));
	TestTrue(TEXT("確認待ちで確認ボタンが選択中"), Reveal->ConfirmFrame->IsSelected());
	TestTrue(TEXT("スキップでも成功を伝える"), Reveal->bSuccessPlayed);
	TestNull(TEXT("形成のSEを残さない"), Reveal->BuildSoundComponent.Get());
	Reveal->SkipToConfirm();
	TestEqual(TEXT("確認待ちのまま"), Reveal->GetPhase(), EBoarUnlockRevealPhase::AwaitConfirm);
	TestTrue(TEXT("確認待ちは自動で閉じない"), Loadout->IsUnlockRevealActive());

	// 確認：1回だけ閉じ、解放タブの解放したガジェットへ戻る（解放済みの表示）。
	int32 Finished = 0;
	Reveal->OnFinished.AddLambda([&Finished] { ++Finished; });
	Reveal->CloseDuration = 0.f;
	Reveal->Confirm();
	Reveal->Confirm();
	TestEqual(TEXT("確認は1回だけ"), Finished, 1);
	TestFalse(TEXT("閉じたら背後の画面を操作できる"), Loadout->IsUnlockRevealActive());
	TestEqual(TEXT("閉じた演出は待機に戻る"), Reveal->GetPhase(), EBoarUnlockRevealPhase::Idle);
	TestTrue(TEXT("解放タブのまま"), Loadout->Presenter->GetLabMode() == EBoarLabMode::Unlock);
	TestTrue(TEXT("解放済みの表示"),
		Loadout->Presenter->GetCandidate(RadarIndex).UnlockState == EBoarGadgetUnlockState::Unlocked);
	Loadout->ChooseCandidate(RadarIndex);
	TestEqual(TEXT("閉じた後に決定しても解放し直さない"), Loadout->UnlockRevealStarts, 1);

	// 装備・試用タブへすぐ反映する。
	TestTrue(TEXT("装備タブへ"), Loadout->Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Equip)));
	TestTrue(TEXT("装備候補に出る"), Loadout->Presenter->FindCandidate(RadarId) != INDEX_NONE);
	TestTrue(TEXT("試用タブへ"), Loadout->Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Test)));
	TestTrue(TEXT("試用候補に出る"), Loadout->Presenter->FindCandidate(RadarId) != INDEX_NONE);

	// 保存どおり：再読み込みしても解放済み、ギアチップはそのまま。
	if (const auto* Saved = Cast<UBoarSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
	{
		TestTrue(TEXT("解放は保存されている"), Saved->UnlockedGadgetIds.Contains(RadarId));
		TestEqual(TEXT("ギアチップは保存どおり"), Saved->SpecialCoinIds.Num(), 1);
	}
	else
		AddError(TEXT("保存したスロットを読み込めない"));

	// 開き直し（研究所への再入場・解放タブの再表示）：解放済みなので演出は開かない。
	UBoarLoadoutWidget* Reopened = OpenLoadout();
	if (!TestNotNull(TEXT("開き直した装備画面"), Reopened))
		return false;
	TestEqual(TEXT("開き直しでは演出なし"), Reopened->UnlockRevealStarts, 0);
	TestFalse(TEXT("開き直しでは演出なし（表示）"), Reopened->IsUnlockRevealActive());

	// 演出の途中で装備画面ごと閉じられた（UIFlowの強制終了・Level遷移）：演出を外し、解放は保存済みのまま。
	TestTrue(TEXT("演出を開ける（検証用に直接）"), Reopened->StartUnlockReveal(RadarId, Reopened->Presenter->FindCandidate(RadarId)));
	UBoarGadgetUnlockRevealWidget* Interrupted = Reopened->UnlockReveal;
	Reopened->NativeDestruct();
	TestFalse(TEXT("破棄で演出を外す"), Reopened->IsUnlockRevealActive());
	if (Interrupted)
	{
		TestFalse(TEXT("破棄の後は確認できない"), Interrupted->OnFinished.IsBound());
		Interrupted->NativeDestruct();
		TestEqual(TEXT("演出の状態を残さない"), Interrupted->GetPhase(), EBoarUnlockRevealPhase::Idle);
		TestNull(TEXT("SEを残さない"), Interrupted->BuildSoundComponent.Get());
	}
	TestTrue(TEXT("破棄しても解放は保たれる"), Gadgets->IsGadgetUnlocked(RadarId));
	return true;
}
#endif
