#include "Rendering/RetroRenderComponent.h"
#include "Rendering/RetroGlobalCVars.h"
#include "Rendering/RetroRenderSettings.h"
#include "Rendering/RetroRenderWorldSubsystem.h"
#include "Components/PostProcessComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/PackageName.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogRetroRender, Log, All);

namespace RetroRenderState
{
	// Worldごとに、そのWorldを動かしているComponent。弱参照なので、破棄された担当は空きとして扱う。
	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<URetroRenderComponent>>& Owners()
	{
		static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<URetroRenderComponent>> Map;
		return Map;
	}
}

URetroRenderComponent::URetroRenderComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bTickInEditor = false;
	// 共有アセットはプラグインのコンテンツ（/RetroRender/）に同梱。プロジェクト固有の MPC は
	// URetroRenderSettings::AdditionalParameterCollections（DefaultGame.ini）で追加する。
	Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/RetroRender/M_RetroPost.M_RetroPost")));
	PresetData = TSoftObjectPtr<URetroRenderPresetData>(FSoftObjectPath(TEXT("/RetroRender/DA_RetroPresets.DA_RetroPresets")));
	ParameterCollection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/RetroRender/MPC_Retro.MPC_Retro")));
}

bool URetroRenderComponent::IsGameWorld() const
{
	const UWorld* World = GetWorld();
	return World && World->IsGameWorld();
}

bool URetroRenderComponent::CanRunInWorld() const
{
	const UWorld* World = GetWorld();
	if (!World || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || IsRunningCommandlet()) return false;
	if (World->GetNetMode() == NM_DedicatedServer) return false;
	return World->IsGameWorld() || (World->WorldType == EWorldType::Editor && bPreviewInEditor);
}

void URetroRenderComponent::OnRegister()
{
	Super::OnRegister();
	if (CanRunInWorld()) Setup();
}

void URetroRenderComponent::OnUnregister()
{
	Teardown();
	Super::OnUnregister();
}

void URetroRenderComponent::BeginPlay()
{
	Super::BeginPlay();
	// 遅延スポーンでは、登録された後にInitialPresetが設定される。SetPresetは両方を変えるので、違うのはその場合だけ。
	CurrentPreset = InitialPreset;
	// パイプラインのCVarはゲームのViewportの大きさを使う。Viewportは登録時には無いことがあり、BeginPlayまでには用意される。
	Apply();
}

URetroRenderComponent* URetroRenderComponent::FindWorldOwner(const UWorld* World)
{
	const TWeakObjectPtr<URetroRenderComponent>* Owner = RetroRenderState::Owners().Find(const_cast<UWorld*>(World));
	return Owner && Owner->IsValid() && (*Owner)->IsRegistered() ? Owner->Get() : nullptr;
}

bool URetroRenderComponent::IsWorldOwner() const
{
	const TWeakObjectPtr<URetroRenderComponent>* Owner = RetroRenderState::Owners().Find(GetWorld());
	return Owner && Owner->Get() == this;
}

TSoftObjectPtr<URetroRenderPresetData> URetroRenderComponent::ResolvePresetData() const
{
	const TSoftObjectPtr<URetroRenderPresetData>& Project = GetDefault<URetroRenderSettings>()->ProjectPresets;
	const bool bPluginDefault = PresetData == GetDefault<URetroRenderComponent>()->PresetData;
	return bPluginDefault && !Project.IsNull() && FPackageName::DoesPackageExist(Project.ToSoftObjectPath().GetLongPackageName()) ? Project : PresetData;
}

void URetroRenderComponent::LoadDefaults()
{
	const URetroRenderPresetData* Data = ResolvePresetData().LoadSynchronous();
	Defaults = (Data && Data->Presets.Num() == 5) ? Data->Presets : GetDefault<URetroRenderPresetData>()->Presets;
}

void URetroRenderComponent::Setup()
{
	if (MID) return;
	UWorld* World = GetWorld();
	TWeakObjectPtr<URetroRenderComponent>& Owner = RetroRenderState::Owners().FindOrAdd(World);
	if (Owner.IsValid() && Owner.Get() != this && Owner->IsRegistered())
	{
		UE_LOG(LogRetroRender, Warning, TEXT("%s: %s already drives this world; this component stays inactive (one per world)."),
			*GetPathName(), *Owner->GetPathName());
		return;
	}
	Owner = this;
	LoadDefaults();
	if (Working.Num() != 5) Working = Defaults;
	Collection = ParameterCollection.LoadSynchronous();
	Collections.Reset();
	if (Collection) Collections.Add(Collection);
	// プロジェクト設定の追加 MPC → コンポーネント個別の追加 MPC の順。存在しないパッケージは黙って飛ばす
	// （git 管理外のアセットパックが無い環境でも動くように）。
	TArray<TSoftObjectPtr<UMaterialParameterCollection>> AllShared = GetDefault<URetroRenderSettings>()->AdditionalParameterCollections;
	AllShared.Append(SharedCollections);
	for (const TSoftObjectPtr<UMaterialParameterCollection>& Shared : AllShared)
	{
		if (Shared.IsNull() || !FPackageName::DoesPackageExist(Shared.ToSoftObjectPath().GetLongPackageName())) continue;
		if (UMaterialParameterCollection* Loaded = Shared.LoadSynchronous()) Collections.AddUnique(Loaded);
	}
	UMaterialInterface* Base = Material.LoadSynchronous();
	if (!Base || Base->GetMaterial()->MaterialDomain != MD_PostProcess)
	{
		UE_LOG(LogRetroRender, Error, TEXT("Post process material missing/invalid. Check that the RetroRender plugin content (/RetroRender/M_RetroPost) is present."));
		RetroRenderState::Owners().Remove(World);
		Collections.Reset();
		return;
	}
	if (!Collection) UE_LOG(LogRetroRender, Warning, TEXT("MPC_Retro missing: geometry features (vertex snap, affine, texel snap) disabled."));
	CurrentPreset = InitialPreset;
	// 登録している間、MIDとBlendableは1つずつだけ使い回す（Levelの既存のVolumeには混ぜない）。
	MID = UMaterialInstanceDynamic::Create(Base, this);
	PostProcess = NewObject<UPostProcessComponent>(GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	PostProcess->bUnbound = true;
	PostProcess->Priority = 1000;
	PostProcess->BlendWeight = 0;
	PostProcess->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, MID));
	PostProcess->RegisterComponentWithWorld(GetWorld());
	RememberCollections();
	if (IsGameWorld()) ViewportResizedHandle = FViewport::ViewportResizedEvent.AddUObject(this, &URetroRenderComponent::OnViewportResized);
	Apply();
}

void URetroRenderComponent::Teardown()
{
	// MIDを持つのは担当だけ。待機中のComponentは何も変えていないので、戻すものも無い。
	if (!MID) return;
	UWorld* World = GetWorld();
	FViewport::ViewportResizedEvent.Remove(ViewportResizedHandle);
	ViewportResizedHandle.Reset();
	ApplyPipeline(FRetroRenderParameters(), false);
	RetroGlobalCVars::ReleaseAll(this);
	RestoreCollections();
	CollectionScalars.Reset();
	Collections.Reset();
	if (PostProcess) PostProcess->DestroyComponent();
	PostProcess = nullptr;
	MID = nullptr;
	if (IsWorldOwner()) RetroRenderState::Owners().Remove(World);
	if (World && !World->bIsTearingDown) ScheduleHandover(World);
}

void URetroRenderComponent::ScheduleHandover(UWorld* World)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld = TWeakObjectPtr<UWorld>(World)](float)
	{
		UWorld* Target = WeakWorld.Get();
		if (!Target || Target->bIsTearingDown || FindWorldOwner(Target)) return false;
		for (TObjectIterator<URetroRenderComponent> It; It; ++It)
		{
			if (It->GetWorld() != Target || !It->IsRegistered() || It->IsBeingDestroyed() || !It->CanRunInWorld()) continue;
			UE_LOG(LogRetroRender, Log, TEXT("%s takes over this world."), *It->GetPathName());
			It->Setup();
			break;
		}
		return false;
	}));
}

void URetroRenderComponent::OnViewportResized(FViewport* Viewport, uint32)
{
	const UWorld* World = GetWorld();
	const UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
	if (Client && Client->Viewport == Viewport) Apply();
}

void URetroRenderComponent::RememberCollections()
{
	CollectionScalars.Reset();
	UWorld* World = GetWorld();
	for (UMaterialParameterCollection* C : Collections)
	{
		UMaterialParameterCollectionInstance* Instance = World ? World->GetParameterCollectionInstance(C) : nullptr;
		if (!Instance) continue;
		for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
		{
			float Value = 0.f;
			if (D.Target != ERetroParameterTarget::Collection || !Instance->GetScalarParameterValue(D.Name, Value)) continue;
			CollectionScalars.Add({C, D.Name, D.Member, Value});
		}
	}
}

void URetroRenderComponent::WriteCollections(const FRetroRenderParameters& Values)
{
	UWorld* World = GetWorld();
	for (FCollectionScalar& Scalar : CollectionScalars)
	{
		UMaterialParameterCollection* C = Scalar.Collection.Get();
		UMaterialParameterCollectionInstance* Instance = World && C ? World->GetParameterCollectionInstance(C) : nullptr;
		if (!Instance) continue;
		// 効果が無かった間に他から変えられた値を、次に戻す先にする。
		if (!Scalar.Written) Instance->GetScalarParameterValue(Scalar.Name, Scalar.Previous);
		Scalar.Written = Values.*(Scalar.Member);
		Instance->SetScalarParameterValue(Scalar.Name, *Scalar.Written);
	}
}

void URetroRenderComponent::RestoreCollections()
{
	UWorld* World = GetWorld();
	for (FCollectionScalar& Scalar : CollectionScalars)
	{
		UMaterialParameterCollection* C = Scalar.Collection.Get();
		UMaterialParameterCollectionInstance* Instance = World && C ? World->GetParameterCollectionInstance(C) : nullptr;
		float Current = 0.f;
		if (Instance && Scalar.Written && Instance->GetScalarParameterValue(Scalar.Name, Current) && Current == *Scalar.Written)
		{
			Instance->SetScalarParameterValue(Scalar.Name, Scalar.Previous);
		}
		Scalar.Written.Reset();
	}
}

FRetroRenderParameters URetroRenderComponent::GetParameters() const
{
	return Working.IsValidIndex(int32(CurrentPreset)) ? Working[int32(CurrentPreset)] : FRetroRenderParameters();
}

FRetroRenderParameters URetroRenderComponent::GetEffectiveParameters() const
{
	FRetroRenderParameters P = GetParameters();
	if (bCRTOverlay && CurrentPreset != ERetroRenderPreset::CRT && Working.IsValidIndex(int32(ERetroRenderPreset::CRT)))
	{
		ApplyRetroCRTLayer(P, Working[int32(ERetroRenderPreset::CRT)]);
	}
	return P;
}

void URetroRenderComponent::SetPreset(ERetroRenderPreset NewPreset)
{
	if (uint8(NewPreset) > 4) return;
	CurrentPreset = NewPreset;
	InitialPreset = NewPreset;
	Apply();
}

void URetroRenderComponent::SetRetroEnabled(bool bEnable)
{
	bRetroEnabled = bEnable;
	Apply();
}

void URetroRenderComponent::SetCRTOverlay(bool bEnable)
{
	bCRTOverlay = bEnable;
	Apply();
}

void URetroRenderComponent::SetParameter(FName Name, float Value)
{
	if (!Working.IsValidIndex(int32(CurrentPreset)) || !FMath::IsFinite(Value)) return;
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		if (Name == D.Name)
		{
			Working[int32(CurrentPreset)].*(D.Member) = FMath::Clamp(Value, D.Min, D.Max);
			Apply();
			return;
		}
	}
}

void URetroRenderComponent::SetPresetParameters(const FRetroRenderParameters& Values)
{
	if (!Working.IsValidIndex(int32(CurrentPreset))) return;
	FRetroRenderParameters Clamped = Values;
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		float& V = Clamped.*(D.Member);
		V = FMath::IsFinite(V) ? FMath::Clamp(V, D.Min, D.Max) : D.Min;
	}
	Working[int32(CurrentPreset)] = Clamped;
	Apply();
}

void URetroRenderComponent::ResetCurrentPreset()
{
	if (Working.IsValidIndex(int32(CurrentPreset)) && Defaults.IsValidIndex(int32(CurrentPreset)))
	{
		Working[int32(CurrentPreset)] = Defaults[int32(CurrentPreset)];
	}
	Apply();
}

void URetroRenderComponent::Apply()
{
	if (!MID || !PostProcess) return;
	const bool bActive = IsRetroActive();
	const FRetroRenderParameters P = bActive ? GetEffectiveParameters() : FRetroRenderParameters();
	for (const FRetroParameterDescriptor& D : GetRetroParameterDescriptors())
	{
		if (D.Target == ERetroParameterTarget::Post) MID->SetScalarParameterValue(D.Name, P.*(D.Member));
	}
	if (bActive) WriteCollections(P);
	else RestoreCollections();
	MID->SetVectorParameterValue(TEXT("FogColor"), P.FogColor);

	// 最近の見た目を切る上書きは自前のポストプロセスに持たせる。LevelのVolumeの値は変えない。
	FPostProcessSettings& S = PostProcess->Settings;
	const FWeightedBlendables Blendables = S.WeightedBlendables;
	S = FPostProcessSettings();
	S.WeightedBlendables = Blendables;
	if (P.bSimplifyLighting)
	{
		S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::None;
		S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.f;
	}
	if (P.bDisableModernPostFX)
	{
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.f;
		S.bOverride_LensFlareIntensity = true; S.LensFlareIntensity = 0.f;
		S.bOverride_LocalExposureHighlightContrastScale = true; S.LocalExposureHighlightContrastScale = 1.f;
		S.bOverride_LocalExposureShadowContrastScale = true; S.LocalExposureShadowContrastScale = 1.f;
	}
	// OFFのときは描画の評価から外し、元のポストプロセスとカメラの設定がそのまま効くようにする。
	PostProcess->BlendWeight = bActive ? 1.f : 0.f;
	PostProcess->bEnabled = bActive;
	ApplyPipeline(P, bActive);
}

void URetroRenderComponent::ApplyPipeline(const FRetroRenderParameters& P, bool bActive)
{
	// 雲は一時的な表示の切り替えだけにする（Modify()を呼ばず、Levelに保存されないように）。
	if (bActive && P.bHideVolumetricClouds)
	{
		if (HiddenClouds.IsEmpty())
		{
			for (TObjectIterator<UVolumetricCloudComponent> It; It; ++It)
			{
				if (It->GetWorld() == GetWorld() && It->IsVisible())
				{
					It->SetVisibility(false);
					HiddenClouds.Add(*It);
				}
			}
		}
	}
	else
	{
		for (const TWeakObjectPtr<USceneComponent>& Cloud : HiddenClouds) if (Cloud.IsValid()) Cloud->SetVisibility(true);
		HiddenClouds.Reset();
	}

	// 全体に効くCVarは、ゲームのWorldからだけ、共有の要求スタックを通して変える（解除時に戻る）。
	if (!IsGameWorld()) return;
	// プロセス全体に効くため、プロジェクトが明示的に許可したときだけ変える。
	const bool bAllowed = GetDefault<URetroRenderSettings>()->bAllowGlobalRenderOverrides;
	if (bActive && !bAllowed && (P.bDisableTemporalAA || P.bLowResolutionRender))
	{
		UE_CALL_ONCE([]() { UE_LOG(LogRetroRender, Log, TEXT("The preset asks for anti-aliasing / screen percentage changes, but Project Settings > Retro Render > Allow Global Render Overrides is off. These CVars are left untouched.")); });
	}
	bActive = bActive && bAllowed;
	if (bActive && P.bDisableTemporalAA) RetroGlobalCVars::Request(this, TEXT("r.AntiAliasingMethod"), TEXT("0"));
	else RetroGlobalCVars::Release(this, TEXT("r.AntiAliasingMethod"));

	FIntPoint ViewSize(0, 0);
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport()) if (Viewport->Viewport) ViewSize = Viewport->Viewport->GetSizeXY();
	const float LowResPercent = ViewSize.Y > 0 ? 100.f * FMath::Max(P.PixelResolutionY, 60.f) / ViewSize.Y : 100.f;
	if (bActive && P.bLowResolutionRender && LowResPercent < 100.f)
	{
		// Viewportが仮想解像度以下なら、プロジェクトの設定のままにする（100%より大きく描かないため）。
		RetroGlobalCVars::Request(this, TEXT("r.ScreenPercentage"), FString::SanitizeFloat(FMath::Max(LowResPercent, 10.f)));
		RetroGlobalCVars::Request(this, TEXT("r.Upscale.Quality"), TEXT("0"));
	}
	else
	{
		RetroGlobalCVars::Release(this, TEXT("r.ScreenPercentage"));
		RetroGlobalCVars::Release(this, TEXT("r.Upscale.Quality"));
	}
}

#if WITH_EDITOR
void URetroRenderComponent::ReloadPresetData()
{
	if (MID) LoadDefaults();
}

void URetroRenderComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	const FName Name = Event.GetMemberPropertyName();
	if (Name == GET_MEMBER_NAME_CHECKED(URetroRenderComponent, InitialPreset)) CurrentPreset = InitialPreset;
	if (Name == GET_MEMBER_NAME_CHECKED(URetroRenderComponent, bPreviewInEditor))
	{
		UWorld* World = GetWorld();
		if (!bPreviewInEditor) Teardown();
		// プレビューを入れ直したらBlendableを作り直す。ここではOnRegisterが再び呼ばれるとは限らないため。
		else if (IsRegistered() && World && World->WorldType == EWorldType::Editor) Setup();
	}
	Apply();
}
#endif

// UIを使わずに実行中に切り替えるコンソールコマンド：Retro.Preset PS1／Retro.CRT 1／Retro.Set VertexSnapStrength 0.5
namespace RetroConsole
{
	template <typename F> void ForEach(UWorld* World, F&& Fn)
	{
		for (TObjectIterator<URetroRenderComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered()) Fn(**It);
		}
	}
	/** 描画Componentが無いゲームのWorldでは、用意してから操作する（自動適用がオフのプロジェクトでも、コマンドだけで試せるように）。 */
	static void EnsureRenderer(UWorld* World)
	{
		if (URetroRenderWorldSubsystem* Subsystem = World ? World->GetSubsystem<URetroRenderWorldSubsystem>() : nullptr) Subsystem->GetOrCreateRenderer();
	}
	static FAutoConsoleCommandWithWorldAndArgs EnableCmd(TEXT("Retro.Enable"), TEXT("Retro.Enable 0|1 : turn every retro effect off / on, keeping the preset and overlay settings"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() == 1) ForEach(World, [On = Args[0].ToBool()](URetroRenderComponent& C) { C.SetRetroEnabled(On); });
		}));
	static FAutoConsoleCommandWithWorldAndArgs PresetCmd(TEXT("Retro.Preset"), TEXT("Retro.Preset OFF|PS1|N64|PS2|CRT"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ERetroRenderPreset Preset;
			if (Args.Num() != 1 || !RetroPresetFromName(Args[0], Preset)) return;
			EnsureRenderer(World);
			ForEach(World, [Preset](URetroRenderComponent& C) { C.SetPreset(Preset); });
		}));
	static FAutoConsoleCommandWithWorldAndArgs CRTCmd(TEXT("Retro.CRT"), TEXT("Retro.CRT 0|1 : overlay the CRT layer on the current preset"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1) return;
			EnsureRenderer(World);
			ForEach(World, [On = Args[0].ToBool()](URetroRenderComponent& C) { C.SetCRTOverlay(On); });
		}));
	static FAutoConsoleCommandWithWorldAndArgs SetCmd(TEXT("Retro.Set"), TEXT("Retro.Set <Parameter> <Value> : edit the current preset"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() == 2) ForEach(World, [&Args](URetroRenderComponent& C) { C.SetParameter(FName(*Args[0]), FCString::Atof(*Args[1])); });
		}));
}
