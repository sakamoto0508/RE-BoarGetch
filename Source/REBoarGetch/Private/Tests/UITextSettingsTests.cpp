#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUITextSettings.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "UI/StageSelect/BoarStageSelectPresenter.h"

// UIの文をエディタで変えたとき、画面へ届くことを確かめる。文面そのものは調整で変わるため、ここでは固定しない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextSettingsTest, "REBoarGetch.Spec.UITextSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextSettingsTest::RunTest(const FString&)
{
	const FText Custom = FText::AsCultureInvariant(TEXT("差し替えた文"));

	// 画面ごとの文：Widgetから渡した文を、Presenterの表示データに使う。
	FBoarLoadoutTexts LoadoutTexts;
	LoadoutTexts.LabModeTest = Custom;
	LoadoutTexts.EmptySlotName = Custom;
	auto* Loadout = NewObject<UBoarLoadoutPresenter>();
	Loadout->SetTexts(LoadoutTexts);
	TestEqual(TEXT("装備画面のタブ名"), Loadout->GetLabModeLabel(EBoarLabMode::Test).ToString(), Custom.ToString());
	TestEqual(TEXT("空のスロット名"), Loadout->GetSlot(0).Name.ToString(), Custom.ToString());

	FBoarStageSelectTexts StageTexts;
	StageTexts.NoStage = Custom;
	auto* StageSelect = NewObject<UBoarStageSelectPresenter>();
	StageSelect->SetTexts(StageTexts);
	TestEqual(TEXT("ステージ選択の状態"), StageSelect->GetSelectedStage().Status.ToString(), Custom.ToString());

	// 共通設定：変更はすぐ反映し、設定から消した項目も空欄にしない。
	auto* Settings = GetMutableDefault<UBoarUITextSettings>();
	const TMap<FKey, FText> SavedKeys = Settings->KeyLabels;
	const TMap<EBoarArchetype, FText> SavedTypes = Settings->BoarTypeNames;
	ON_SCOPE_EXIT
	{
		Settings->KeyLabels = SavedKeys;
		Settings->BoarTypeNames = SavedTypes;
	};

	const UEnum* Types = StaticEnum<EBoarArchetype>();
	for (int32 Index = 0; Index < Types->NumEnums() - 1; ++Index)
		TestTrue(TEXT("種類の表示名が設定にある: ") + Types->GetNameStringByIndex(Index),
			Settings->BoarTypeNames.Contains(static_cast<EBoarArchetype>(Types->GetValueByIndex(Index))));

	Settings->KeyLabels.Add(EKeys::Enter, Custom);
	Settings->BoarTypeNames.Add(EBoarArchetype::Normal, Custom);
	TestEqual(TEXT("キーの表記"), UBoarInputDisplayLibrary::GetKeyLabel(EKeys::Enter).ToString(), Custom.ToString());
	TestEqual(TEXT("種類の表示名"), UBoarUITextSettings::GetBoarTypeName(EBoarArchetype::Normal).ToString(), Custom.ToString());

	Settings->KeyLabels.Empty();
	Settings->BoarTypeNames.Empty();
	TestFalse(TEXT("設定に無いキーも空欄にしない"), UBoarInputDisplayLibrary::GetKeyLabel(EKeys::Enter).IsEmpty());
	TestFalse(TEXT("設定に無い種類も空欄にしない"), UBoarUITextSettings::GetBoarTypeName(EBoarArchetype::Normal).IsEmpty());
	return true;
}
#endif
