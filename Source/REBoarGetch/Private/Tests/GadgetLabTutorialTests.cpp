#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/BoarPlayerController.h"
#include "Stage/BoarLevelDestination.h"
#include "Tutorial/BoarGadgetLabTutorialComponent.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"

// Gadget Lab・ボアレーダー試用の初見チュートリアルが、本番のCatalog・PlayerControllerの設定どおりに接続されているかを確かめる。
// Assetを読むだけで、セーブや表示には触れない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetLabTutorialSetupTest, "REBoarGetch.Spec.GadgetLabTutorialSetup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetLabTutorialSetupTest::RunTest(const FString& Parameters)
{
	// 装備画面のモード別の強調対象は、モードを名前に含めて「解放する」「Test対象に選ぶ」を見分ける。装備は従来と同じ名前。
	using namespace BoarTutorialFocusTarget;
	TestEqual(TEXT("Equip item keeps the Pause loadout name"), LoadoutLabGadget(LabModeEquip, TEXT("BoarRadar")), FName(TEXT("Loadout.Gadget.BoarRadar")));
	TestEqual(TEXT("Unlock item"), LoadoutLabGadget(LabModeUnlock, TEXT("BoarRadar")), FName(TEXT("Loadout.Unlock.BoarRadar")));
	TestEqual(TEXT("Test item"), LoadoutLabGadget(LabModeTest, TEXT("BoarRadar")), FName(TEXT("Loadout.Test.BoarRadar")));
	TestEqual(TEXT("Mode switch"), LoadoutLabMode(LabModeUnlock), FName(TEXT("Loadout.Mode.Unlock")));
	TestEqual(TEXT("No gadget, no target"), LoadoutLabGadget(LabModeTest, NAME_None), FName(NAME_None));

	const auto* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, TEXT("/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog.DA_TutorialCatalog"));
	if (!TestNotNull(TEXT("Tutorial catalog"), Catalog))
		return false;

	// C++が要求するIDはすべて、使える定義として1行ずつある（無い・重複は要求が拒否され、案内が黙って出なくなる）。
	const FName Ids[] = {
		BoarGadgetLabTutorial::LabEnter, BoarGadgetLabTutorial::Interact, BoarGadgetLabTutorial::UnlockMode,
		BoarGadgetLabTutorial::UnlockRadar, BoarGadgetLabTutorial::EquipMode, BoarGadgetLabTutorial::EquipRadar,
		BoarGadgetLabTutorial::EquipRadarSlot, BoarGadgetLabTutorial::TestMode, BoarGadgetLabTutorial::SelectRadarTest,
		BoarGadgetLabTutorial::TestPortal, BoarGadgetLabTutorial::UseRadar, BoarGadgetLabTutorial::RadarReaction,
		BoarGadgetLabTutorial::SwitchToNet};
	for (const FName Id : Ids)
	{
		const FBoarTutorialDefinition* Definition = Catalog->FindDefinition(Id);
		if (!TestNotNull(*FString::Printf(TEXT("%s is defined once"), *Id.ToString()), Definition))
			continue;
		TestTrue(*FString::Printf(TEXT("%s is usable"), *Id.ToString()), Definition->IsUsable());
		TestEqual(*FString::Printf(TEXT("%s is a facility tutorial"), *Id.ToString()), Definition->Scope, EBoarTutorialScope::Facility);
	}

	// 説明を閉じただけで進まないもの（実際の操作の成立で終わる）と、停止の有無。
	const FBoarTutorialDefinition* UseRadar = Catalog->FindDefinition(BoarGadgetLabTutorial::UseRadar);
	const FBoarTutorialDefinition* Reaction = Catalog->FindDefinition(BoarGadgetLabTutorial::RadarReaction);
	const FBoarTutorialDefinition* SwitchToNet = Catalog->FindDefinition(BoarGadgetLabTutorial::SwitchToNet);
	const FBoarTutorialDefinition* Interact = Catalog->FindDefinition(BoarGadgetLabTutorial::Interact);
	if (UseRadar && Reaction && SwitchToNet && Interact)
	{
		TestTrue(TEXT("UseRadar pauses and closes on confirm"), UseRadar->bPausesGameplay && UseRadar->Completion == EBoarTutorialCompletion::Confirm);
		TestNotNull(TEXT("UseRadar shows the gadget input"), UseRadar->InputAction.Get());
		TestFalse(TEXT("Reaction does not interrupt the radar hold"), Reaction->bPausesGameplay);
		TestEqual(TEXT("Reaction is timed"), Reaction->Completion, EBoarTutorialCompletion::Timed);
		TestFalse(TEXT("SwitchToNet does not pause"), SwitchToNet->bPausesGameplay);
		TestEqual(TEXT("SwitchToNet completes on the actual switch"), SwitchToNet->Completion, EBoarTutorialCompletion::Practice);
		TestEqual(TEXT("Interact completes on the accepted interaction"), Interact->Completion, EBoarTutorialCompletion::Practice);
	}

	// 研究所の判定とLobbyの入口の目印は、Portalと共通の行き先アセットで決まる。
	const UClass* ControllerClass = LoadClass<ABoarPlayerController>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_BoarPlayerController.BP_BoarPlayerController_C"));
	if (!TestNotNull(TEXT("PlayerController BP"), ControllerClass))
		return false;
	const UBoarGadgetLabTutorialComponent* Connector = ControllerClass->GetDefaultObject<ABoarPlayerController>()->GadgetLabTutorial;
	if (TestNotNull(TEXT("GadgetLabTutorial component"), Connector))
		TestTrue(TEXT("GadgetLabDestination points at a level"), Connector->GadgetLabDestination && !Connector->GadgetLabDestination->Level.IsNull());

	return true;
}
#endif
