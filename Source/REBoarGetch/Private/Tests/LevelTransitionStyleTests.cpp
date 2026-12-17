#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "ACFTransitionTypes.h"
#include "Stage/BoarLevelTransitionLibrary.h"
#include "Stage/HubPortal.h"
#include "Stage/StageEntrance.h"
#include "Title/BoarTitlePlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "Blueprint/UserWidget.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelTransitionStyleTest, "REBoarGetch.Spec.LevelTransitionStyle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLevelTransitionStyleTest::RunTest(const FString& Parameters)
{
	// 種類ごとに、Project Settingsの対応する項目を読む（値はiniで変わるので、対応だけを確かめる）。
	UBoarLevelTransitionSettings* Settings = NewObject<UBoarLevelTransitionSettings>(GetTransientPackage());
	Settings->Portal.Effect = EACFTransitionEffect::BlackFade;
	Settings->Menu.Effect = EACFTransitionEffect::DigitalGlitch;
	Settings->StageDeparture.Effect = EACFTransitionEffect::WireframeConversion;
	Settings->ReturnToLobby.Effect = EACFTransitionEffect::HologramTransfer;
	TestEqual(TEXT("Portal entry"), static_cast<int32>(Settings->GetEntry(EBoarLevelTransitionStyle::Portal).Effect), static_cast<int32>(EACFTransitionEffect::BlackFade));
	TestEqual(TEXT("Menu entry"), static_cast<int32>(Settings->GetEntry(EBoarLevelTransitionStyle::Menu).Effect), static_cast<int32>(EACFTransitionEffect::DigitalGlitch));
	TestEqual(TEXT("Stage departure entry"), static_cast<int32>(Settings->GetEntry(EBoarLevelTransitionStyle::StageDeparture).Effect), static_cast<int32>(EACFTransitionEffect::WireframeConversion));
	TestEqual(TEXT("Return to lobby entry"), static_cast<int32>(Settings->GetEntry(EBoarLevelTransitionStyle::ReturnToLobby).Effect), static_cast<int32>(EACFTransitionEffect::HologramTransfer));
	TestEqual(TEXT("Runtime lookup reads the project settings"), static_cast<int32>(UBoarLevelTransitionLibrary::GetTransitionEffect(EBoarLevelTransitionStyle::ReturnToLobby)),
		static_cast<int32>(GetDefault<UBoarLevelTransitionSettings>()->ReturnToLobby.Effect));

	// ポータルは既定でProject SettingsのPortalを使い、個別に上書きするときの初期値は12。
	const AHubPortal* Portal = GetDefault<AHubPortal>();
	TestFalse(TEXT("Portal uses the project setting by default"), Portal->bOverrideTransition);
	TestEqual(TEXT("Portal reads the Portal entry by default"), static_cast<int32>(Portal->TransitionStyle), static_cast<int32>(EBoarLevelTransitionStyle::Portal));
	TestEqual(TEXT("Portal override starts at ACF 12"), static_cast<int32>(Portal->Transition.Effect), 12);

	const AStageEntrance* Entrance = GetDefault<AStageEntrance>();
	TestFalse(TEXT("Stage entrance uses the project setting by default"), Entrance->bOverrideTransition);
	TestEqual(TEXT("Stage entrance override starts at ACF 30"), static_cast<int32>(Entrance->Transition.Effect), 30);

	// タイトルは、専用Controller（BP_PC_Title）がLobbyをメニュー遷移の演出で開く。Widgetは表示だけで、素のOpenLevelを持たない。
	const UBlueprint* TitleController = LoadObject<UBlueprint>(nullptr, TEXT("/Game/REBoarGetch/BP/Title/BP_PC_Title.BP_PC_Title"));
	if (!TestNotNull(TEXT("BP_PC_Title loads"), TitleController) || !TestNotNull(TEXT("BP_PC_Title is compiled"), TitleController->GeneratedClass.Get()))
		return false;

	UClass* TitleControllerClass = TitleController->GeneratedClass;
	TestTrue(TEXT("BP_PC_Title uses the title controller"), TitleControllerClass->IsChildOf(ABoarTitlePlayerController::StaticClass()));

	const FSoftObjectProperty* LobbyProperty = FindFProperty<FSoftObjectProperty>(TitleControllerClass, TEXT("LobbyLevel"));
	if (TestNotNull(TEXT("Title controller has LobbyLevel"), LobbyProperty))
	{
		const FSoftObjectPtr Lobby = LobbyProperty->GetPropertyValue_InContainer(TitleControllerClass->GetDefaultObject());
		TestTrue(TEXT("Title opens L_Lobby"), Lobby.ToSoftObjectPath().ToString().Contains(TEXT("L_Lobby")));
	}

	const UBlueprint* TitleMode = LoadObject<UBlueprint>(nullptr, TEXT("/Game/REBoarGetch/BP/Title/BP_GM_Title.BP_GM_Title"));
	const AGameModeBase* TitleModeDefaults = TitleMode && TitleMode->GeneratedClass ? Cast<AGameModeBase>(TitleMode->GeneratedClass->GetDefaultObject()) : nullptr;
	if (TestNotNull(TEXT("BP_GM_Title loads"), TitleModeDefaults))
	{
		TestTrue(TEXT("BP_GM_Title spawns the title controller"), TitleModeDefaults->PlayerControllerClass && TitleModeDefaults->PlayerControllerClass->IsChildOf(ABoarTitlePlayerController::StaticClass()));
		TestTrue(TEXT("BP_GM_Title spawns no pawn"), TitleModeDefaults->DefaultPawnClass == nullptr);
	}

	const UBlueprint* Title = LoadObject<UBlueprint>(nullptr, TEXT("/Game/REBoarGetch/BP/WBP/Title/WBP_Title.WBP_Title"));
	if (!TestNotNull(TEXT("WBP_Title loads"), Title))
		return false;

	for (const UEdGraph* Graph : Title->UbergraphPages)
	{
		for (const UEdGraphNode* Node : Graph->Nodes)
		{
			const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node);
			if (!Call)
				continue;

			const FName Name = Call->FunctionReference.GetMemberName();
			TestFalse(TEXT("No plain OpenLevel in WBP_Title"), Name == TEXT("OpenLevel") || Name == TEXT("OpenLevelBySoftObjectPtr"));
			TestFalse(TEXT("WBP_Title does not travel by itself"), Name == GET_FUNCTION_NAME_CHECKED(UBoarLevelTransitionLibrary, OpenLevelWithTransition));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelTravelGuardTest, "REBoarGetch.Spec.LevelTravelGuard",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLevelTravelGuardTest::RunTest(const FString& Parameters)
{
	// 実際には遷移せず、Worldごとに1回だけ受け付ける判定だけを確かめる。
	UWorld* First = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LevelTravelGuard_First"));
	UWorld* Second = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LevelTravelGuard_Second"));

	TestTrue(TEXT("最初の要求は受け付ける"), UBoarLevelTransitionLibrary::TryClaimLevelTravel(First));
	TestFalse(TEXT("同じLevelからの2回目は無視する"), UBoarLevelTransitionLibrary::TryClaimLevelTravel(First));
	TestTrue(TEXT("新しいLevelでは再び受け付ける"), UBoarLevelTransitionLibrary::TryClaimLevelTravel(Second));
	TestFalse(TEXT("新しいLevelでも2回目は無視する"), UBoarLevelTransitionLibrary::TryClaimLevelTravel(Second));
	TestTrue(TEXT("Worldが分からないときは止めない"), UBoarLevelTransitionLibrary::TryClaimLevelTravel(nullptr));

	for (UWorld* World : {First, Second})
	{
		World->DestroyWorld(false);
	}

	return true;
}
#endif
