#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Core/BoarGameInstance.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "Stage/StageConfig.h"

// 本番のGameInstance BPに登録したGadgetCatalogが、解放・Test Portalの前提どおりに設定されているかを確かめる。
// Assetを読むだけで、セーブや実際のGameInstanceには触れない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetCatalogTest, "REBoarGetch.Spec.GadgetCatalogRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetCatalogTest::RunTest(const FString& Parameters)
{
	const UClass* InstanceClass = LoadClass<UBoarGameInstance>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C"));
	if (!TestNotNull(TEXT("GameInstance BP"), InstanceClass))
		return false;

	const auto* Defaults = InstanceClass->GetDefaultObject<UBoarGameInstance>();
	TArray<FName> Ids;
	const UGadgetDataAsset* Radar = nullptr;

	for (const TSubclassOf<AGadgetBase>& Class : Defaults->GadgetCatalog)
	{
		const UGadgetDataAsset* Def = Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
		if (!TestNotNull(TEXT("Every catalog entry has a definition"), Def))
			continue;

		TestFalse(FString::Printf(TEXT("%s has a GadgetId"), *GetNameSafe(Class)), Def->GadgetId.IsNone());
		TestFalse(FString::Printf(TEXT("%s is listed once"), *Def->GadgetId.ToString()), Ids.Contains(Def->GadgetId));
		Ids.Add(Def->GadgetId);

		// 試用先を持つなら、Test Portalが遷移できる実在のLevelであること。
		if (!Def->TestLevel.IsNull())
			TestTrue(FString::Printf(TEXT("%s test level exists"), *Def->GadgetId.ToString()),
				FPackageName::DoesPackageExist(Def->TestLevel.ToSoftObjectPath().GetLongPackageName()));

		if (Def->GadgetId == TEXT("BoarRadar"))
			Radar = Def;
	}

	// 一覧は固定順。アミの後ろにボアレーダーを置き、既存の並びを崩さない。
	TestTrue(TEXT("Net stays first"), Ids.IsValidIndex(0) && Ids[0] == TEXT("Net"));
	if (!TestNotNull(TEXT("BoarRadar is registered"), Radar))
		return false;

	TestTrue(TEXT("BoarRadar follows Net"), Ids.IndexOfByKey(FName(TEXT("BoarRadar"))) > Ids.IndexOfByKey(FName(TEXT("Net"))));
	TestFalse(TEXT("BoarRadar is not initially unlocked"), Radar->bInitiallyUnlocked);
	TestEqual(TEXT("BoarRadar needs one gear chip"), Radar->RequiredSpecialCoinCount, 1);
	TestEqual(TEXT("BoarRadar name"), Radar->DisplayName.ToString(), FString(TEXT("ボアレーダー")));
	TestEqual(TEXT("BoarRadar role"), Radar->RoleText.ToString(), FString(TEXT("探索")));
	TestEqual(TEXT("BoarRadar test level"), Radar->TestLevel.ToSoftObjectPath().GetLongPackageName(),
		FString(TEXT("/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar")));

	// Stage 1の初回Clear報酬（1枚）だけで解放条件に届くこと。
	const UStageConfig* Stage01 = nullptr;
	for (const UStageConfig* Config : Defaults->StageCatalog)
		if (Config && Config->StageId == TEXT("Stage01"))
			Stage01 = Config;

	if (TestNotNull(TEXT("Stage01 in catalog"), Stage01))
		TestFalse(TEXT("Stage01 grants a first clear gear chip"), Stage01->FirstClearRewardSpecialCoinId.IsNone());

	return true;
}
#endif
