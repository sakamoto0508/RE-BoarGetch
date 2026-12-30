#if WITH_DEV_AUTOMATION_TESTS

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "ObjectTools.h"
#include "Rendering/RetroRenderActor.h"
#include "Rendering/RetroRenderComponent.h"
#include "Rendering/RetroRenderSettings.h"
#include "RetroRenderEditorTypes.h"
#include "SRetroRenderPanel.h"

#define RETRO_EDITOR_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "RetroRender.Editor." Name, EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace RetroRenderEditorTests
{
	/** テストが作るAssetの置き場所。終わったら消す。 */
	static const FString Root = TEXT("/Game/RetroRenderAutomation");

	static void DeleteAsset(UObject* Asset)
	{
		if (Asset) ObjectTools::ForceDeleteObjects({Asset}, false);
		const FString Folder = FPackageName::LongPackageNameToFilename(Root);
		IFileManager::Get().DeleteDirectory(*Folder, false, false); // 空のときだけ消える
	}

	static FMD5Hash FileHash(const TCHAR* Package)
	{
		return FMD5Hash::HashFile(*FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension()));
	}
}
using namespace RetroRenderEditorTests;

RETRO_EDITOR_TEST(FRetroProjectPresetTest, "ProjectPresets")
bool FRetroProjectPresetTest::RunTest(const FString&)
{
	URetroRenderSettings* Settings = GetMutableDefault<URetroRenderSettings>();
	TGuardValue<TSoftObjectPtr<URetroRenderPresetData>> Guard(Settings->ProjectPresets, nullptr);
	TGuardValue<bool> GlobalGuard(Settings->bAllowGlobalRenderOverrides, false);
	const FMD5Hash Standard = FileHash(TEXT("/RetroRender/DA_RetroPresets"));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

	// PresetDataを個別に設定したComponentを使うと、Project Settings（DefaultGame.ini）には書き込まない。
	URetroRenderComponent* Component = NewObject<URetroRenderComponent>(World->SpawnActor<AActor>());
	Component->PresetData = nullptr;
	FRetroRenderParameters Values = MakeDefaultRetroPreset(ERetroRenderPreset::PS2);
	Values.Saturation = 1.75f;
	FString Error;
	const FString Path = Root / TEXT("DA_TestPresets");
	TestFalse(TEXT("the plugin's own presets are refused"), SRetroRenderPanel::SaveProjectPreset(*Component, ERetroRenderPreset::PS2, Values, TEXT("/RetroRender/DA_RetroPresets"), Error));
	TestTrue(TEXT("a project preset asset is created"), SRetroRenderPanel::SaveProjectPreset(*Component, ERetroRenderPreset::PS2, Values, Path, Error));
	URetroRenderPresetData* Data = LoadObject<URetroRenderPresetData>(nullptr, *(Path + TEXT(".DA_TestPresets")));
	if (TestNotNull(TEXT("asset"), Data))
	{
		TestTrue(TEXT("file is written"), FPackageName::DoesPackageExist(Path));
		TestEqual(TEXT("saved value"), Data->Presets[int32(ERetroRenderPreset::PS2)].Saturation, 1.75f);
		TestEqual(TEXT("other presets start from the standard values"), Data->Presets[int32(ERetroRenderPreset::PS1)].Saturation, MakeDefaultRetroPreset(ERetroRenderPreset::PS1).Saturation);
		Settings->ProjectPresets = Data;
		ARetroRenderActor* Actor = World->SpawnActor<ARetroRenderActor>();
		Actor->Renderer->SetPreset(ERetroRenderPreset::PS2);
		TestEqual(TEXT("components use the project presets"), Actor->Renderer->GetParameters().Saturation, 1.75f);
		Settings->ProjectPresets.Reset();
		Actor->Renderer->ReregisterComponent();
	}
	TestTrue(TEXT("the plugin's own presets are unchanged"), FileHash(TEXT("/RetroRender/DA_RetroPresets")) == Standard);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	Settings->ProjectPresets.Reset();
	DeleteAsset(Data);
	return true;
}

RETRO_EDITOR_TEST(FRetroTextureToolTest, "TextureUtility")
bool FRetroTextureToolTest::RunTest(const FString&)
{
	UPackage* Package = CreatePackage(*(Root / TEXT("T_Test")));
	UTexture2D* T = NewObject<UTexture2D>(Package, TEXT("T_Test"), RF_Public | RF_Standalone);
	TArray<uint8> Pixels;
	Pixels.Init(128, 512 * 256 * 4);
	T->Source.Init(512, 256, 1, 1, TSF_BGRA8, Pixels.GetData());
	T->Filter = TF_Trilinear;
	T->MipGenSettings = TMGS_Sharpen3;
	URetroTextureOptions* Options = NewObject<URetroTextureOptions>();
	Options->bSaveAfterApply = false;
	Options->MaxTextureSize = ERetroTextureSize::S128;
	TestEqual(TEXT("applied"), RetroTextureUtility::Apply(RetroTextureUtility::Plan({T}, *Options, false), *Options), 1);
	TestTrue(TEXT("settings"), T->Filter == TF_Nearest && T->MaxTextureSize == 128 && T->MipGenSettings == TMGS_NoMipmaps);
	TestTrue(TEXT("second run has nothing to do"), RetroTextureUtility::Plan({T}, *Options, false)[0].bSkip);
	Options->MaxTextureSize = ERetroTextureSize::S64;
	RetroTextureUtility::Apply(RetroTextureUtility::Plan({T}, *Options, false), *Options);
	TestEqual(TEXT("applied again with another size"), T->MaxTextureSize, 64);
	TestEqual(TEXT("reverted"), RetroTextureUtility::Revert(RetroTextureUtility::Plan({T}, *Options, true), false), 1);
	TestTrue(TEXT("the first original is restored"), T->Filter == TF_Trilinear && T->MaxTextureSize == 0 && T->MipGenSettings == TMGS_Sharpen3);
	TestTrue(TEXT("nothing left to revert"), RetroTextureUtility::Plan({T}, *Options, true)[0].bSkip);
	T->PreEditChange(nullptr);
	T->CompressionSettings = TC_Normalmap;
	TestTrue(TEXT("normal maps are skipped"), RetroTextureUtility::Plan({T}, *Options, false)[0].bSkip);
	T->ClearFlags(RF_Public | RF_Standalone);
	Package->SetDirtyFlag(false);
	return true;
}

RETRO_EDITOR_TEST(FRetroMeshBakerTest, "MeshBaker")
bool FRetroMeshBakerTest::RunTest(const FString&)
{
	UStaticMesh* Source = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!TestNotNull(TEXT("source"), Source)) return false;
	const int32 Before = Source->GetNumTriangles(0);
	URetroDecimateOptions* Options = NewObject<URetroDecimateOptions>();
	Options->OutputFolder.Path = Root;
	Options->PercentTriangles = .25f;
	const RetroMeshBaker::FResult First = RetroMeshBaker::Bake(Source, *Options);
	TestTrue(TEXT("baked with fewer triangles"), First.Baked.IsValid() && First.BakedTriangles > 0 && First.BakedTriangles < Before);
	TestEqual(TEXT("the source is untouched"), Source->GetNumTriangles(0), Before);
	Options->PercentTriangles = .5f;
	TestEqual(TEXT("an existing bake is kept"), RetroMeshBaker::Bake(Source, *Options).BakedTriangles, First.BakedTriangles);
	Options->bOverwriteExisting = true;
	const RetroMeshBaker::FResult Again = RetroMeshBaker::Bake(Source, *Options);
	TestTrue(TEXT("overwriting reduces from the original, not from the bake"), Again.BakedTriangles > First.BakedTriangles && Again.BakedTriangles < Before);
	DeleteAsset(Again.Baked.Get());
	return true;
}

#endif
