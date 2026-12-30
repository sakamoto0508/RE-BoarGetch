#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PostProcessComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/AutomationTest.h"
#include "Rendering/RetroGlobalCVars.h"
#include "Rendering/RetroRenderActor.h"
#include "Rendering/RetroRenderComponent.h"
#include "Rendering/RetroRenderSettings.h"
#include "Rendering/RetroRenderWorldSubsystem.h"

#define RETRO_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "RetroRender." Name, EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

namespace RetroRenderTests
{
	/** Project Settingsを一時的に変え、抜けるときに戻す。ホストのプロジェクトの設定に左右されないようにする。 */
	struct FScopedSettings
	{
		URetroRenderSettings* S = GetMutableDefault<URetroRenderSettings>();
		bool bAuto = S->bAutoApplyInGame, bCRT = S->bDefaultCRTOverlay, bGlobal = S->bAllowGlobalRenderOverrides;
		ERetroRenderPreset Preset = S->DefaultPreset;
		TArray<FSoftObjectPath> Excluded = S->ExcludedMaps;
		TSoftObjectPtr<URetroRenderPresetData> Presets = S->ProjectPresets;
		TArray<TSoftObjectPtr<UMaterialParameterCollection>> Collections = S->AdditionalParameterCollections;
		explicit FScopedSettings(bool bAllowGlobal = true)
		{
			S->bAutoApplyInGame = false; S->bDefaultCRTOverlay = false; S->DefaultPreset = ERetroRenderPreset::OFF;
			S->ExcludedMaps.Reset(); S->ProjectPresets.Reset(); S->AdditionalParameterCollections.Reset();
			S->bAllowGlobalRenderOverrides = bAllowGlobal;
		}
		~FScopedSettings()
		{
			S->bAutoApplyInGame = bAuto; S->bDefaultCRTOverlay = bCRT; S->DefaultPreset = Preset;
			S->ExcludedMaps = Excluded; S->ProjectPresets = Presets; S->AdditionalParameterCollections = Collections;
			S->bAllowGlobalRenderOverrides = bGlobal;
		}
	};

	/** 使い捨てのゲームのWorld。 */
	struct FTestWorld
	{
		UWorld* World = nullptr;
		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}
		~FTestWorld() { Destroy(); }
		void Destroy()
		{
			if (!World) return;
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			World = nullptr;
		}
		URetroRenderComponent* Add(ERetroRenderPreset Preset = ERetroRenderPreset::OFF)
		{
			ARetroRenderActor* Actor = World->SpawnActor<ARetroRenderActor>();
			Actor->Renderer->SetPreset(Preset);
			return Actor->Renderer;
		}
		UMaterialParameterCollectionInstance* MPC() const
		{
			return World->GetParameterCollectionInstance(LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/RetroRender/MPC_Retro.MPC_Retro")));
		}
		float Scalar(FName Name) const
		{
			float Value = -1.f;
			MPC()->GetScalarParameterValue(Name, Value);
			return Value;
		}
	};

	static FString CVar(const TCHAR* Name) { return IConsoleManager::Get().FindConsoleVariable(Name)->GetString(); }
	static const TCHAR* const AA = TEXT("r.AntiAliasingMethod");
	/** プリセットが必ず変える値になるように、テストの間だけAAを1（FXAA）にしておく。 */
	struct FScopedAA
	{
		FString Before = CVar(AA);
		FScopedAA() { IConsoleManager::Get().FindConsoleVariable(AA)->Set(TEXT("1"), ECVF_SetByCode); }
		~FScopedAA() { IConsoleManager::Get().FindConsoleVariable(AA)->Unset(ECVF_SetByCode); }
	};
}
using namespace RetroRenderTests;

RETRO_TEST(FRetroPresetsTest, "Presets.Valid")
bool FRetroPresetsTest::RunTest(const FString&)
{
	const URetroRenderPresetData* Asset = LoadObject<URetroRenderPresetData>(nullptr, TEXT("/RetroRender/DA_RetroPresets.DA_RetroPresets"));
	if (!TestNotNull(TEXT("standard preset asset"), Asset)) return false;
	TestEqual(TEXT("presets in the asset"), Asset->Presets.Num(), 5);
	TSet<FString> Names;
	TSet<const float*> Members;
	const FRetroRenderParameters Probe;
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		Names.Add(D.Name);
		Members.Add(&(Probe.*(D.Member)));
		const FFloatProperty* Property = FindFProperty<FFloatProperty>(FRetroRenderParameters::StaticStruct(), D.Name);
		TestTrue(FString::Printf(TEXT("%s names its own member"), D.Name), Property && Property->ContainerPtrToValuePtr<float>(&Probe) == &(Probe.*(D.Member)));
		TestTrue(FString::Printf(TEXT("%s range"), D.Name), D.Min < D.Max);
		for (int32 i = 0; i < 5; ++i)
		{
			for (const FRetroRenderParameters& P : {MakeDefaultRetroPreset(ERetroRenderPreset(i)), Asset->Presets[i]})
			{
				const float V = P.*(D.Member);
				TestTrue(FString::Printf(TEXT("%s of %s in range (%f)"), D.Name, *RetroPresetName(ERetroRenderPreset(i)), V), FMath::IsFinite(V) && V >= D.Min && V <= D.Max);
			}
		}
	}
	int32 Floats = 0;
	for (TFieldIterator<FFloatProperty> It(FRetroRenderParameters::StaticStruct()); It; ++It) ++Floats;
	TestEqual(TEXT("every float has one descriptor"), Names.Num(), Floats);
	TestEqual(TEXT("no member is described twice"), Members.Num(), Floats);
	for (int32 i = 0; i < 5; ++i)
	{
		ERetroRenderPreset Parsed;
		TestTrue(TEXT("name round trip"), RetroPresetFromName(RetroPresetName(ERetroRenderPreset(i)).ToLower(), Parsed) && Parsed == ERetroRenderPreset(i));
	}
	ERetroRenderPreset Unused;
	TestFalse(TEXT("unknown name"), RetroPresetFromName(TEXT("PS3"), Unused));
	return true;
}

RETRO_TEST(FRetroClampTest, "Parameters.ClampAndInvalid")
bool FRetroClampTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FTestWorld W;
	URetroRenderComponent* C = W.Add(ERetroRenderPreset::PS1);
	const float NaN = std::numeric_limits<float>::quiet_NaN(), Inf = std::numeric_limits<float>::infinity();
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		C->SetParameter(D.Name, D.Max + 1000.f);
		TestEqual(FString::Printf(TEXT("%s upper"), D.Name), C->GetParameters().*(D.Member), D.Max);
		C->SetParameter(D.Name, D.Min - 1000.f);
		TestEqual(FString::Printf(TEXT("%s lower"), D.Name), C->GetParameters().*(D.Member), D.Min);
		for (float Bad : {NaN, Inf, -Inf}) C->SetParameter(D.Name, Bad);
		TestEqual(FString::Printf(TEXT("%s ignores non-finite"), D.Name), C->GetParameters().*(D.Member), D.Min);
	}
	FRetroRenderParameters Bad;
	Bad.Pixelation = NaN; Bad.ColorLevels = Inf; Bad.Contrast = 99.f;
	C->SetPresetParameters(Bad);
	TestEqual(TEXT("NaN becomes the minimum"), C->GetParameters().Pixelation, 0.f);
	TestEqual(TEXT("Inf becomes the minimum"), C->GetParameters().ColorLevels, 2.f);
	TestEqual(TEXT("out of range is clamped"), C->GetParameters().Contrast, 1.5f);
	C->SetParameter(TEXT("NoSuchParameter"), 1.f);
	C->ResetCurrentPreset();
	TestEqual(TEXT("reset returns to the default"), C->GetParameters().PixelResolutionY, 240.f);
	C->SetPreset(ERetroRenderPreset(77));
	TestEqual(TEXT("invalid preset is ignored"), C->GetPreset(), ERetroRenderPreset::PS1);
	return true;
}

RETRO_TEST(FRetroOverlayTest, "Component.CRTOverlay")
bool FRetroOverlayTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FTestWorld W;
	URetroRenderComponent* C = W.Add(ERetroRenderPreset::PS1);
	const FRetroRenderParameters PS1 = C->GetEffectiveParameters();
	C->SetPreset(ERetroRenderPreset::CRT);
	const FRetroRenderParameters CRT = C->GetEffectiveParameters();
	C->SetPreset(ERetroRenderPreset::PS1);
	C->SetCRTOverlay(true);
	const FRetroRenderParameters Both = C->GetEffectiveParameters();
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		TestEqual(FString::Printf(TEXT("%s"), D.Name), Both.*(D.Member), (D.bCRTLayer ? CRT : PS1).*(D.Member));
	}
	TestEqual(TEXT("the preset's own values are unchanged"), C->GetParameters().ScanlineStrength, PS1.ScanlineStrength);
	C->SetPreset(ERetroRenderPreset::OFF);
	TestTrue(TEXT("OFF with the overlay still shows the CRT layer"), C->IsRetroActive());
	TestEqual(TEXT("OFF with the overlay uses the CRT scanlines"), C->GetEffectiveParameters().ScanlineStrength, CRT.ScanlineStrength);
	TestEqual(TEXT("OFF with the overlay does not pixelate"), C->GetEffectiveParameters().Pixelation, 0.f);
	C->SetRetroEnabled(false);
	TestFalse(TEXT("disabling turns off the overlay too"), C->IsRetroActive());
	TestTrue(TEXT("disabling keeps the overlay setting"), C->IsCRTOverlay());
	C->SetRetroEnabled(true);
	C->SetCRTOverlay(false);
	TestFalse(TEXT("OFF without the overlay has no effect"), C->IsRetroActive());
	return true;
}

RETRO_TEST(FRetroEnableTest, "Component.EnableDisableRepeated")
bool FRetroEnableTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FScopedAA Scoped;
	FTestWorld W;
	const float SnapBefore = W.Scalar(TEXT("VertexSnapStrength"));
	URetroRenderComponent* C = W.Add(ERetroRenderPreset::PS1);
	if (!TestTrue(TEXT("ready"), C->IsReady())) return false;
	UPostProcessComponent* PP = C->GetOwner()->FindComponentByClass<UPostProcessComponent>();
	TestEqual(TEXT("snap written"), W.Scalar(TEXT("VertexSnapStrength")), 1.f);
	TestEqual(TEXT("AA off"), CVar(AA), FString(TEXT("0")));
	for (int32 i = 0; i < 200; ++i)
	{
		C->SetPreset(ERetroRenderPreset(i % 5));
		C->SetCRTOverlay(i % 3 == 0);
		C->SetRetroEnabled(i % 7 != 0);
	}
	C->SetPreset(ERetroRenderPreset::PS1);
	C->SetRetroEnabled(false);
	TestEqual(TEXT("post process is off"), PP->BlendWeight, 0.f);
	TestFalse(TEXT("post process is disabled"), bool(PP->bEnabled));
	TestEqual(TEXT("snap restored"), W.Scalar(TEXT("VertexSnapStrength")), SnapBefore);
	TestEqual(TEXT("AA restored"), CVar(AA), FString(TEXT("1")));
	TestFalse(TEXT("no request is left"), RetroGlobalCVars::IsHeld(AA));
	TestEqual(TEXT("preset is kept"), C->GetPreset(), ERetroRenderPreset::PS1);
	C->SetRetroEnabled(true);
	TestEqual(TEXT("post process is on again"), PP->BlendWeight, 1.f);
	TArray<UPostProcessComponent*> All;
	C->GetOwner()->GetComponents(All);
	TestEqual(TEXT("still one post process component"), All.Num(), 1);
	TestEqual(TEXT("still one blendable"), PP->Settings.WeightedBlendables.Array.Num(), 1);
	for (int32 i = 0; i < 20; ++i) C->ReregisterComponent();
	All.Reset();
	C->GetOwner()->GetComponents(All);
	TestEqual(TEXT("one post process component after re-registering"), All.Num(), 1);
	TestTrue(TEXT("still the owner after re-registering"), C->IsWorldOwner());
	C->GetOwner()->Destroy();
	TestEqual(TEXT("snap restored on destruction"), W.Scalar(TEXT("VertexSnapStrength")), SnapBefore);
	TestEqual(TEXT("AA restored on destruction"), CVar(AA), FString(TEXT("1")));
	return true;
}

RETRO_TEST(FRetroMPCTest, "State.ParameterCollection")
bool FRetroMPCTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FTestWorld W;
	// ゲームが実行中に変えていた値（Assetの既定値ではない）へ戻ること
	W.MPC()->SetScalarParameterValue(TEXT("TextureMipBias"), .5f);
	URetroRenderComponent* C = W.Add(ERetroRenderPreset::N64);
	TestEqual(TEXT("written"), W.Scalar(TEXT("TextureMipBias")), 1.5f);
	C->SetPreset(ERetroRenderPreset::OFF);
	TestEqual(TEXT("OFF returns the runtime value"), W.Scalar(TEXT("TextureMipBias")), .5f);
	W.MPC()->SetScalarParameterValue(TEXT("TextureMipBias"), .75f);
	C->SetPreset(ERetroRenderPreset::N64);
	C->GetOwner()->Destroy();
	TestEqual(TEXT("a value changed while OFF is the one restored"), W.Scalar(TEXT("TextureMipBias")), .75f);
	C = W.Add(ERetroRenderPreset::N64);
	W.MPC()->SetScalarParameterValue(TEXT("TextureMipBias"), 3.f);
	C->SetPreset(ERetroRenderPreset::OFF);
	TestEqual(TEXT("a value changed by others while active is kept"), W.Scalar(TEXT("TextureMipBias")), 3.f);
	return true;
}

RETRO_TEST(FRetroCVarTest, "State.ConsoleVariables")
bool FRetroCVarTest::RunTest(const FString&)
{
	const TCHAR* Name = TEXT("RetroRender.Test.Value");
	IConsoleManager& M = IConsoleManager::Get();
	IConsoleVariable* Var = M.RegisterConsoleVariable(Name, 5, TEXT("RetroRender automation test"));
	const UObject* A = GetDefault<URetroRenderComponent>();
	const UObject* B = GetDefault<ARetroRenderActor>();
	using namespace RetroGlobalCVars;
	Request(A, Name, TEXT("1"));
	TestEqual(TEXT("applied"), Var->GetInt(), 1);
	Request(B, Name, TEXT("2"));
	TestEqual(TEXT("latest request wins"), Var->GetInt(), 2);
	Release(B, Name);
	TestEqual(TEXT("previous request returns"), Var->GetInt(), 1);
	Release(A, Name);
	TestEqual(TEXT("original returns"), Var->GetInt(), 5);
	TestFalse(TEXT("nothing is held"), IsHeld(Name));
	Release(A, Name);
	TestEqual(TEXT("releasing twice does nothing"), Var->GetInt(), 5);

	Request(A, Name, TEXT("1"));
	Request(B, Name, TEXT("2"));
	Release(A, Name);
	TestEqual(TEXT("releasing the older request keeps the newer"), Var->GetInt(), 2);
	Release(B, Name);
	TestEqual(TEXT("original returns after out-of-order release"), Var->GetInt(), 5);

	Request(A, Name, TEXT("1"));
	Var->Set(7, ECVF_SetByScalability);
	TestEqual(TEXT("a weaker change does not win while held"), Var->GetInt(), 1);
	Release(A, Name);
	TestEqual(TEXT("the weaker change made meanwhile shows up"), Var->GetInt(), 7);

	Request(A, Name, TEXT("1"));
	Var->Set(8, ECVF_SetByCode);
	Release(A, Name);
	TestEqual(TEXT("a change by other code is kept"), Var->GetInt(), 8);
	Request(A, Name, TEXT("1"));
	Release(A, Name);
	TestEqual(TEXT("a value set by code before is restored"), Var->GetInt(), 8);

	Request(A, Name, TEXT("1"));
	Var->Set(9, ECVF_SetByConsole);
	TestEqual(TEXT("the console wins"), Var->GetInt(), 9);
	Request(A, Name, TEXT("3"));
	Release(A, Name);
	TestEqual(TEXT("the console value stays after release"), Var->GetInt(), 9);
	Var->Unset(ECVF_SetByConsole);
	TestEqual(TEXT("the console value hid the restored value"), Var->GetInt(), 8);
	M.UnregisterConsoleObject(Var, false);
	return true;
}

RETRO_TEST(FRetroPermissionTest, "State.GlobalOverridesNeedPermission")
bool FRetroPermissionTest::RunTest(const FString&)
{
	FScopedSettings Settings(false);
	FScopedAA Scoped;
	FTestWorld W;
	W.Add(ERetroRenderPreset::PS1);
	TestEqual(TEXT("AA is untouched without permission"), CVar(AA), FString(TEXT("1")));
	TestFalse(TEXT("nothing is requested"), RetroGlobalCVars::IsHeld(AA));
	return true;
}

RETRO_TEST(FRetroWorldsTest, "World.IndependentAndDestroyed")
bool FRetroWorldsTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FScopedAA Scoped;
	FTestWorld One, Two;
	const float Original = One.Scalar(TEXT("VertexSnapStrength"));
	URetroRenderComponent* A = One.Add(ERetroRenderPreset::PS1);
	URetroRenderComponent* B = Two.Add(ERetroRenderPreset::PS2);
	TestTrue(TEXT("each world has its own owner"), A->IsWorldOwner() && B->IsWorldOwner());
	TestEqual(TEXT("world one snaps"), One.Scalar(TEXT("VertexSnapStrength")), 1.f);
	TestEqual(TEXT("world two does not"), Two.Scalar(TEXT("VertexSnapStrength")), 0.f);
	B->SetPreset(ERetroRenderPreset::PS1);
	Two.Destroy();
	TestEqual(TEXT("AA stays off for the remaining world"), CVar(AA), FString(TEXT("0")));
	TestTrue(TEXT("the remaining world is still driven"), A->IsWorldOwner() && One.Scalar(TEXT("VertexSnapStrength")) != Original);
	One.Destroy();
	TestEqual(TEXT("AA returns with the last world"), CVar(AA), FString(TEXT("1")));
	return true;
}

RETRO_TEST(FRetroHandoverTest, "World.OwnershipHandover")
bool FRetroHandoverTest::RunTest(const FString&)
{
	TSharedRef<FScopedSettings> Settings = MakeShared<FScopedSettings>();
	TSharedRef<FTestWorld> W = MakeShared<FTestWorld>();
	AddExpectedMessagePlain(TEXT("already drives this world"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 1);
	URetroRenderComponent* First = W->Add(ERetroRenderPreset::PS1);
	TWeakObjectPtr<URetroRenderComponent> Second = W->Add(ERetroRenderPreset::N64);
	TestTrue(TEXT("first drives"), First->IsWorldOwner());
	TestFalse(TEXT("second waits"), Second->IsReady());
	Second->SetPreset(ERetroRenderPreset::PS2);
	Second->SetPreset(ERetroRenderPreset::N64);
	TestEqual(TEXT("the waiting component changes nothing"), W->Scalar(TEXT("TextureMipBias")), 0.f);
	First->GetOwner()->Destroy();
	TestNull(TEXT("no owner until the next tick"), URetroRenderComponent::FindWorldOwner(W->World));
	const int32 Start = GFrameCounter;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Settings, W, Second, Start]()
	{
		if (GFrameCounter < uint64(Start) + 3) return false;
		TestTrue(TEXT("second takes over"), Second.IsValid() && Second->IsWorldOwner() && Second->IsReady());
		TestEqual(TEXT("second applies its preset"), W->Scalar(TEXT("TextureMipBias")), 1.5f);
		W->Destroy();
		return true;
	}));
	return true;
}

RETRO_TEST(FRetroCloudTest, "State.VolumetricClouds")
bool FRetroCloudTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FTestWorld W;
	auto AddCloud = [&W](bool bVisible)
	{
		AActor* Actor = W.World->SpawnActor<AActor>();
		UVolumetricCloudComponent* Cloud = NewObject<UVolumetricCloudComponent>(Actor);
		Cloud->SetVisibility(bVisible);
		Cloud->RegisterComponent();
		return Cloud;
	};
	UVolumetricCloudComponent* Shown = AddCloud(true);
	UVolumetricCloudComponent* Hidden = AddCloud(false);
	URetroRenderComponent* C = W.Add(ERetroRenderPreset::PS1);
	TestFalse(TEXT("cloud is hidden"), Shown->IsVisible());
	C->SetPreset(ERetroRenderPreset::N64);
	C->SetPreset(ERetroRenderPreset::PS2);
	TestTrue(TEXT("cloud returns"), Shown->IsVisible());
	TestFalse(TEXT("a cloud the level had hidden stays hidden"), Hidden->IsVisible());
	C->SetPreset(ERetroRenderPreset::PS1);
	C->GetOwner()->Destroy();
	TestTrue(TEXT("cloud returns on destruction"), Shown->IsVisible());
	return true;
}

/** 遅延スポーンでInitialPresetを変えてから開始したActor。 */
static ARetroRenderActor* SpawnDeferredN64(FTestWorld& W)
{
	URetroRenderComponent::FindWorldOwner(W.World)->GetOwner()->Destroy();
	ARetroRenderActor* Actor = W.World->SpawnActorDeferred<ARetroRenderActor>(ARetroRenderActor::StaticClass(), FTransform::Identity);
	Actor->Renderer->InitialPreset = ERetroRenderPreset::N64;
	Actor->FinishSpawning(FTransform::Identity);
	Actor->DispatchBeginPlay();
	return Actor;
}

RETRO_TEST(FRetroSubsystemTest, "World.SubsystemAPI")
bool FRetroSubsystemTest::RunTest(const FString&)
{
	FScopedSettings Settings;
	FTestWorld W;
	URetroRenderWorldSubsystem* S = W.World->GetSubsystem<URetroRenderWorldSubsystem>();
	if (!TestNotNull(TEXT("subsystem"), S)) return false;
	S->OnWorldBeginPlay(*W.World);
	TestNull(TEXT("nothing is spawned with the plugin defaults"), S->GetRenderer());
	S->DisableRetroRender();
	TestNull(TEXT("disabling does not create a renderer"), S->GetRenderer());
	URetroRenderComponent* C = S->GetOrCreateRenderer();
	if (!TestNotNull(TEXT("created"), C)) return false;
	TestFalse(TEXT("a created renderer has no effect"), C->IsRetroActive());
	S->EnableRetroRender(ERetroRenderPreset::PS2, true);
	TestTrue(TEXT("the same renderer is used"), S->GetRenderer() == C && C->GetPreset() == ERetroRenderPreset::PS2 && C->IsCRTOverlay() && C->IsRetroActive());
	S->DisableRetroRender();
	TestFalse(TEXT("disabled"), C->IsRetroActive());

	FTestWorld Auto;
	Settings.S->bAutoApplyInGame = true;
	Settings.S->DefaultPreset = ERetroRenderPreset::PS1;
	Settings.S->bDefaultCRTOverlay = true;
	S = Auto.World->GetSubsystem<URetroRenderWorldSubsystem>();
	S->OnWorldBeginPlay(*Auto.World);
	TestTrue(TEXT("auto apply uses the project default"), S->GetRenderer() && S->GetRenderer()->GetPreset() == ERetroRenderPreset::PS1 && S->GetRenderer()->IsCRTOverlay());

	// Actorの既定（PS1）以外の既定プリセットも、そのまま使われること
	FTestWorld Other;
	Settings.S->DefaultPreset = ERetroRenderPreset::PS2;
	Other.World->GetSubsystem<URetroRenderWorldSubsystem>()->OnWorldBeginPlay(*Other.World);
	TestEqual(TEXT("auto apply with another preset"), URetroRenderComponent::FindWorldOwner(Other.World)->GetPreset(), ERetroRenderPreset::PS2);
	ARetroRenderActor* Deferred = SpawnDeferredN64(Other);
	TestEqual(TEXT("deferred spawn uses InitialPreset at BeginPlay"), Deferred->Renderer->GetPreset(), ERetroRenderPreset::N64);

	FTestWorld Excluded;
	Settings.S->ExcludedMaps.Add(FSoftObjectPath(Excluded.World));
	S = Excluded.World->GetSubsystem<URetroRenderWorldSubsystem>();
	S->OnWorldBeginPlay(*Excluded.World);
	TestNull(TEXT("excluded map"), S->GetRenderer());
	return true;
}

#endif
