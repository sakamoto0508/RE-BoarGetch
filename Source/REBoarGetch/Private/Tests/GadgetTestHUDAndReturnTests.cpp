#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Core/BoarFacilityGameMode.h"
#include "Core/BoarGameMode.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Stage/HubPortal.h"
#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "UI/Gameplay/BoarHUDWidget.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

// ガジェット試用エリアの「施設へ戻る」と「試用中の装備HUD」を確かめる。
// HUDの見た目（暗くした枠・捕獲数の非表示）はローカルのPlayerControllerが要るためPIEで確かめる。

namespace
{
	/** 試用の検証用に使い捨てるWorld。 */
	struct FGadgetTestWorld
	{
		UWorld* World;

		FGadgetTestWorld()
		{
			const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}

		~FGadgetTestWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	};

	const TCHAR* PlayerBlueprintPath = TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C");
	const TCHAR* NetBlueprintPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
}

// どのHUDを生成するか：試用装備のある試用施設だけ、ステージと同じ装備HUDを使う。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetTestHUDClassTest, "REBoarGetch.Spec.GadgetTest.HUDClass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetTestHUDClassTest::RunTest(const FString& Parameters)
{
	FGadgetTestWorld Fixture;
	const TSubclassOf<UBoarHUDWidget> FacilityHUD = UBoarHUDWidget::StaticClass();
	const TSubclassOf<UBoarHUDWidget> GadgetHUD = LoadClass<UBoarHUDWidget>(
		nullptr, TEXT("/Game/REBoarGetch/BP/WBP/Gameplay/WBP_PlayerHUD_CRT.WBP_PlayerHUD_CRT_C"));
	if (!TestNotNull(TEXT("ステージの装備HUD"), GadgetHUD.Get()))
		return false;

	auto* Stage = Fixture.World->SpawnActor<ABoarGameMode>();
	auto* Facility = Fixture.World->SpawnActor<ABoarFacilityGameMode>();
	auto* Test = Fixture.World->SpawnActor<ABoarFacilityGameMode>();
	auto* EmptyTest = Fixture.World->SpawnActor<ABoarFacilityGameMode>();
	if (!Stage || !Facility || !Test || !EmptyTest)
		return false;
	Test->bGadgetTest = true;
	Test->TestGadgetSlots = {AGadgetBase::StaticClass()};
	EmptyTest->bGadgetTest = true;

	const auto Select = [&](const AGameModeBase* Mode, TSubclassOf<UBoarHUDWidget> TestHUD)
	{
		return ABoarPlayerController::SelectHUDWidgetClass(Mode, FacilityHUD, TestHUD);
	};
	TestTrue(TEXT("GameMode無しは通常のHUD"), Select(nullptr, GadgetHUD) == FacilityHUD);
	TestTrue(TEXT("ステージは通常のHUD"), Select(Stage, GadgetHUD) == FacilityHUD);
	TestTrue(TEXT("試用でない施設は施設のHUD"), Select(Facility, GadgetHUD) == FacilityHUD);
	TestTrue(TEXT("試用装備の無い試用施設は施設のHUD"), Select(EmptyTest, GadgetHUD) == FacilityHUD);
	TestTrue(TEXT("試用施設は装備HUD"), Select(Test, GadgetHUD) == GadgetHUD);
	TestTrue(TEXT("装備HUD未設定なら施設のHUDのまま"), Select(Test, nullptr) == FacilityHUD);

	// 施設用PlayerController（Lab・試用エリアで共通）に、試用中の装備HUDが設定されていること。
	const UClass* LobbyPC = LoadClass<ABoarPlayerController>(nullptr, TEXT("/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby.BP_PC_Lobby_C"));
	if (TestNotNull(TEXT("施設用PlayerController"), LobbyPC))
	{
		const FClassProperty* Property = FindFProperty<FClassProperty>(ABoarPlayerController::StaticClass(), TEXT("GadgetTestHUDWidgetClass"));
		TestTrue(TEXT("試用中はステージと同じ装備HUD"), Property &&
			Property->GetPropertyValue_InContainer(LobbyPC->GetDefaultObject()) == GadgetHUD.Get());
	}

	// 装備HUDに、選べないスロットを暗くする枠が4つとも設定されていること。
	const FArrayProperty* Frames = FindFProperty<FArrayProperty>(UBoarHUDWidget::StaticClass(), TEXT("GadgetSlotFrameWidgetNames"));
	if (TestNotNull(TEXT("枠の名前の設定項目"), Frames))
	{
		FScriptArrayHelper Names(Frames, Frames->ContainerPtrToValuePtr<void>(GadgetHUD->GetDefaultObject()));
		TestEqual(TEXT("枠の名前は4スロット分"), Names.Num(), UGadgetComponent::GetGadgetSlotCount());
	}
	return true;
}

// 試用の一時装備：空きスロットは選べない（現在の装備を維持する）。通常の装備では空きスロットも選べる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetTestSlotSelectionTest, "REBoarGetch.Spec.GadgetTest.SlotSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetTestSlotSelectionTest::RunTest(const FString& Parameters)
{
	FGadgetTestWorld Fixture;
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, PlayerBlueprintPath);
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, NetBlueprintPath);
	if (!TestNotNull(TEXT("Player Blueprint"), PlayerClass) || !TestNotNull(TEXT("アミ Blueprint"), NetClass))
		return false;

	auto* TestPlayer = Fixture.World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(0, 0, 100), FRotator::ZeroRotator);
	auto* StagePlayer = Fixture.World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(500, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("試用のPlayer"), TestPlayer) || !TestNotNull(TEXT("通常のPlayer"), StagePlayer))
		return false;

	// 試用の一時装備（Slot 1だけ）。
	UGadgetComponent* TestGadgets = TestPlayer->GetGadgetComponent();
	if (!TestTrue(TEXT("一時装備で初期化"), TestGadgets->InitializeResolvedLoadout({NetClass, nullptr, nullptr, nullptr}, nullptr, true)))
		return false;
	TestTrue(TEXT("試す対象のSlotは選べる"), TestGadgets->IsSlotSelectable(0));
	TestFalse(TEXT("空きSlotは選べない"), TestGadgets->IsSlotSelectable(2));
	TestFalse(TEXT("空きSlotへは装備が入れ替わらない"), TestGadgets->WouldSwitchChangeGadget(2));
	TestFalse(TEXT("空きSlotへの切替は拒否"), TestGadgets->SwitchGadgetBySlot(2));
	TestEqual(TEXT("選択中のSlotは変わらない"), TestGadgets->GetCurrentGadgetSlotIndex(), 0);
	TestTrue(TEXT("試用ガジェットを持ったまま"), IsValid(TestGadgets->GetCurrentGadget()) &&
		TestGadgets->GetCurrentGadget()->IsA(NetClass));
	TestPlayer->SwitchGadgetSlot(3);
	TestEqual(TEXT("入力経由でも空きSlotへは切り替わらない"), TestGadgets->GetCurrentGadgetSlotIndex(), 0);

	const TArray<bool> Expected = {true, false, false, false};
	TestTrue(TEXT("HUDへ渡す選べるSlot"), UBoarHUDPresenterComponent::GetGadgetSlotAvailability(TestGadgets) == Expected);
	TestTrue(TEXT("装備Componentが無ければ空"), UBoarHUDPresenterComponent::GetGadgetSlotAvailability(nullptr).IsEmpty());

	// 通常の装備：空きSlotを選ぶと素手になる（従来どおり）。
	UGadgetComponent* StageGadgets = StagePlayer->GetGadgetComponent();
	if (!TestTrue(TEXT("通常の装備で初期化"), StageGadgets->InitializeResolvedLoadout({NetClass, nullptr, nullptr, nullptr}, nullptr, false)))
		return false;
	TestTrue(TEXT("通常の装備では空きSlotも選べる"), StageGadgets->IsSlotSelectable(2));
	TestTrue(TEXT("空きSlotへ切り替えられる"), StageGadgets->SwitchGadgetBySlot(2));
	TestEqual(TEXT("空きSlotを選択"), StageGadgets->GetCurrentGadgetSlotIndex(), 2);
	TestNull(TEXT("素手になる"), StageGadgets->GetCurrentGadget());
	TestTrue(TEXT("通常の装備はすべて選べる"),
		UBoarHUDPresenterComponent::GetGadgetSlotAvailability(StageGadgets) == TArray<bool>({true, true, true, true}));
	return true;
}

// 施設へ戻るPortal：移動用Portalはすべて「触れたら遷移」。Interact必須はData Validationで警告する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetTestReturnPortalTest, "REBoarGetch.Spec.GadgetTest.ReturnPortal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetTestReturnPortalTest::RunTest(const FString& Parameters)
{
	// 試用エリア・施設・ロビーに置いた移動用Portalが、Interact無しで遷移すること。
	for (const TCHAR* MapPath : {
		TEXT("/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar.L_GadgetTest_Radar"),
		TEXT("/Game/REBoarGetch/Levels/Test/L_GadgetTest_Net.L_GadgetTest_Net"),
		TEXT("/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass.L_GadgetLab_Redesign_ArtPass"),
		TEXT("/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign.L_Lobby_Redesign")})
	{
		const UWorld* Map = LoadObject<UWorld>(nullptr, MapPath);
		if (!TestNotNull(MapPath, Map) || !TestNotNull(MapPath, Map->PersistentLevel.Get()))
			continue;

		int32 TravelPortals = 0;
		for (const AActor* Actor : Map->PersistentLevel->Actors)
		{
			const AHubPortal* Portal = Cast<AHubPortal>(Actor);
			if (!Portal || Portal->Action != EHubPortalAction::Travel)
				continue;
			++TravelPortals;
			TestFalse(FString::Printf(TEXT("%s %s は触れたら遷移する"), MapPath, *Portal->GetActorNameOrLabel()),
				Portal->bRequiresInteraction);
		}
		TestTrue(FString::Printf(TEXT("%s に移動用Portalがある"), MapPath), TravelPortals > 0);
	}

#if WITH_EDITOR
	FGadgetTestWorld Fixture;
	auto* Portal = Fixture.World->SpawnActor<AHubPortal>();
	if (!TestNotNull(TEXT("Portal"), Portal))
		return false;

	const auto CountInteractionWarnings = [Portal]()
	{
		FDataValidationContext Context;
		Portal->IsDataValid(Context);
		int32 Count = 0;
		for (const FDataValidationContext::FIssue& Issue : Context.GetIssues())
			Count += Issue.Severity == EMessageSeverity::Warning && Issue.Message.ToString().Contains(TEXT("Requires Interaction"));
		return Count;
	};
	Portal->bRequiresInteraction = true;
	TestEqual(TEXT("Interact必須の移動用Portalは警告"), CountInteractionWarnings(), 1);
	Portal->bRequiresInteraction = false;
	TestEqual(TEXT("触れたら遷移なら警告しない"), CountInteractionWarnings(), 0);
	Portal->bRequiresInteraction = true;
	Portal->Action = EHubPortalAction::Loadout;
	TestEqual(TEXT("移動以外のPortalは対象外"), CountInteractionWarnings(), 0);
#endif
	return true;
}
#endif
