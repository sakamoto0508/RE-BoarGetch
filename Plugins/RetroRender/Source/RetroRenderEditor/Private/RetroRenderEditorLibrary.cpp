#include "RetroRenderEditorLibrary.h"
#include "RetroRenderEditorTypes.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "MaterialShared.h"
#include "Misc/App.h"
#include "RHIGlobals.h"
#include "Materials/MaterialFunction.h"
#include "UObject/Package.h"
#include "ShaderCompiler.h"
#include "RetroLevelMaterials.h"
#include "Editor.h"
#include "Rendering/RetroRenderComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "SRetroRenderPanel.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Framework/Application/SlateApplication.h"

bool URetroRenderEditorLibrary::RenderRetroPanelToPng(const FString& Path, int32 Tab, int32 SelectPreset, const TArray<UTexture2D*>& PreviewTextures, int32 Width, int32 Height)
{
	TSharedRef<SRetroRenderPanel> Panel = SNew(SRetroRenderPanel);
	Panel->SetActiveTab(Tab);
	if (SelectPreset >= 0 && SelectPreset <= 4) Panel->TestSelectPreset(ERetroRenderPreset(SelectPreset));
	if (!PreviewTextures.IsEmpty()) Panel->TestPreviewTextures(PreviewTextures);
	FWidgetRenderer Renderer(true);
	const FVector2D Size(Width, Height);
	// 2回描く。1回目でDetails Viewのレイアウトを決め、2回目で確定したレイアウトを描く。
	UTextureRenderTarget2D* Target = Renderer.DrawWidget(Panel, Size);
	for (int32 Pass = 0; Pass < 4; ++Pass) { FSlateApplication::Get().Tick(); Renderer.DrawWidget(Target, Panel, Size, 0.016f); }
	FlushRenderingCommands();
	FImage Image;
	if (!Target || !FImageUtils::GetRenderTargetImage(Target, Image)) return false;
	return FImageUtils::SaveImageByExtension(*Path, Image);
}

float URetroRenderEditorLibrary::GetCollectionScalar(UObject* WorldContext, UMaterialParameterCollection* Collection, FName Name)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UMaterialParameterCollectionInstance* Instance = World && Collection ? World->GetParameterCollectionInstance(Collection) : nullptr;
	float Value = NAN;
	if (!Instance || !Instance->GetScalarParameterValue(Name, Value)) return NAN;
	return Value;
}

URetroRenderComponent* URetroRenderEditorLibrary::AddTestRetroComponent(AActor* Host)
{
	if (!Host) return nullptr;
	URetroRenderComponent* Component = NewObject<URetroRenderComponent>(Host, NAME_None, RF_Transient);
	Component->RegisterComponent();
	return Component;
}

void URetroRenderEditorLibrary::RemoveTestComponent(UActorComponent* Component)
{
	if (Component) Component->DestroyComponent();
}

FString URetroRenderEditorLibrary::RunLevelMaterialScan(bool bDryRun)
{
	return RetroLevelMaterials::RunLevelScan(bDryRun);
}

TArray<FString> URetroRenderEditorLibrary::FindUnpatchedLevelMaterials()
{
	return RetroLevelMaterials::FindUnpatched(GEditor ? GEditor->GetEditorWorldContext().World() : nullptr);
}

int32 URetroRenderEditorLibrary::GetRemainingShaderJobs()
{
	return GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0;
}

void URetroRenderEditorLibrary::FinishShaderCompilation()
{
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
}

namespace RetroGraph
{
	static FString Pin(const FExpressionInput& In)
	{
		return FString::Printf(TEXT("%s\t%d\t%d\t%d\t%d\t%d\t%d"), In.Expression ? *In.Expression->GetName() : TEXT("-"), In.OutputIndex, In.Mask, In.MaskR, In.MaskG, In.MaskB, In.MaskA);
	}

	/** 1行1件の書き出し。キー（種類・ノード名・ピン番号）と値の組。 */
	static TArray<TPair<FString, FString>> Lines(UMaterial* Material)
	{
		TArray<TPair<FString, FString>> Result;
		for (UMaterialExpression* E : Material->GetExpressions())
		{
			if (!E) continue;
			Result.Emplace(TEXT("N\t") + E->GetName(), E->GetClass()->GetName());
			for (FExpressionInputIterator It{E}; It; ++It) Result.Emplace(FString::Printf(TEXT("I\t%s\t%d"), *E->GetName(), It.Index), Pin(*It.Input));
			if (const UMaterialExpressionTextureSample* Sample = Cast<UMaterialExpressionTextureSample>(E)) Result.Emplace(TEXT("M\t") + E->GetName(), FString::FromInt(int32(Sample->MipValueMode)));
		}
		for (int32 P = 0; P < MP_MAX; ++P)
		{
			if (const FExpressionInput* In = Material->GetExpressionInputForProperty(EMaterialProperty(P))) Result.Emplace(FString::Printf(TEXT("P\t%d"), P), Pin(*In));
		}
		Result.Sort([](const TPair<FString, FString>& A, const TPair<FString, FString>& B) { return A.Key < B.Key; });
		return Result;
	}
}

FString URetroRenderEditorLibrary::SnapshotMaterialGraph(UMaterial* Material)
{
	FString Text;
	if (Material) for (const TPair<FString, FString>& Line : RetroGraph::Lines(Material)) Text += Line.Key + TEXT("=") + Line.Value + TEXT("\n");
	return Text;
}

bool URetroRenderEditorLibrary::RestoreMaterialGraph(UMaterial* Material, const FString& Snapshot)
{
	if (!Material || Snapshot.IsEmpty()) return false;
	TMap<FString, FString> Saved;
	TArray<FString> Rows;
	Snapshot.ParseIntoArrayLines(Rows);
	for (const FString& Row : Rows)
	{
		FString Key, Value;
		if (Row.Split(TEXT("="), &Key, &Value)) Saved.Add(Key, Value);
	}
	TMap<FString, UMaterialExpression*> Nodes;
	TArray<UMaterialExpression*> Extra;
	for (UMaterialExpression* E : Material->GetExpressions())
	{
		if (!E) continue;
		Nodes.Add(E->GetName(), E);
		if (!Saved.Contains(TEXT("N\t") + E->GetName())) Extra.Add(E);
	}
	for (const TPair<FString, FString>& Line : Saved)
	{
		if (Line.Key.StartsWith(TEXT("N\t")) && !Nodes.Contains(Line.Key.Mid(2))) return false;
	}
	Material->Modify();
	auto Restore = [&Saved, &Nodes](const FString& Key, FExpressionInput& In)
	{
		const FString* Value = Saved.Find(Key);
		TArray<FString> F;
		if (!Value || Value->ParseIntoArray(F, TEXT("\t"), false) != 7) return;
		In.Expression = Nodes.FindRef(F[0]);
		In.OutputIndex = FCString::Atoi(*F[1]);
		In.SetMask(FCString::Atoi(*F[2]), FCString::Atoi(*F[3]), FCString::Atoi(*F[4]), FCString::Atoi(*F[5]), FCString::Atoi(*F[6]));
	};
	for (const TPair<FString, UMaterialExpression*>& Node : Nodes)
	{
		for (FExpressionInputIterator It{Node.Value}; It; ++It) Restore(FString::Printf(TEXT("I\t%s\t%d"), *Node.Key, It.Index), *It.Input);
		if (UMaterialExpressionTextureSample* Sample = Cast<UMaterialExpressionTextureSample>(Node.Value))
		{
			if (const FString* Mode = Saved.Find(TEXT("M\t") + Node.Key)) Sample->MipValueMode = ETextureMipValueMode(FCString::Atoi(**Mode));
		}
	}
	for (int32 P = 0; P < MP_MAX; ++P)
	{
		if (FExpressionInput* In = Material->GetExpressionInputForProperty(EMaterialProperty(P))) Restore(FString::Printf(TEXT("P\t%d"), P), *In);
	}
	if (!Extra.IsEmpty()) RemoveRetroExpressions(Material, Extra);
	Material->PreEditChange(nullptr);
	Material->PostEditChange();
	return SnapshotMaterialGraph(Material) == Snapshot;
}

TArray<FString> URetroRenderEditorLibrary::GetMaterialCompileErrors(UMaterial* Material, bool& bChecked)
{
	bChecked = false;
	if (!Material) return {TEXT("No material.")};
	// -NullRHIのコマンドレットでは描画用のリソース自体が無い。
	FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform);
	if (!Resource) return {};
	if (FApp::CanEverRender())
	{
		Resource->FinishCompilation();
		bChecked = Resource->IsGameThreadShaderMapComplete() || !Resource->GetCompileErrors().IsEmpty();
	}
	return Resource->GetCompileErrors();
}

int32 URetroRenderEditorLibrary::RemoveRetroExpressions(UObject* Owner, const TArray<UMaterialExpression*>& Expressions)
{
	UMaterial* Material = Cast<UMaterial>(Owner);
	UMaterialFunction* Function = Cast<UMaterialFunction>(Owner);
	if (!Material && !Function) return 0;
	FMaterialExpressionCollection& Collection = Material ? Material->GetExpressionCollection() : Function->GetExpressionCollection();
	TArray<UMaterialExpression*> All;
	for (UMaterialExpression* E : Collection.Expressions) All.Add(E);
	TArray<UMaterialExpression*> Remove = Expressions.IsEmpty() ? All : Expressions;
	Owner->Modify();
	int32 Count = 0;
	for (UMaterialExpression* X : Remove)
	{
		if (!X || X->GetOuter() != Owner) continue;
		for (UMaterialExpression* E : All)
		{
			if (!E) continue;
			for (FExpressionInputIterator It{E}; It; ++It) if (It->Expression == X) It->Expression = nullptr;
		}
		if (Material)
		{
			for (int32 P = 0; P < MP_MAX; ++P)
			{
				if (FExpressionInput* In = Material->GetExpressionInputForProperty(EMaterialProperty(P))) if (In->Expression == X) In->Expression = nullptr;
			}
		}
		Collection.RemoveExpression(X);
		if (X->IsRooted()) UE_LOG(LogTemp, Warning, TEXT("[Retro] %s is rooted; detached without garbage marking"), *X->GetName());
		X->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		++Count;
	}
	Owner->MarkPackageDirty();
	return Count;
}

FString URetroRenderEditorLibrary::RetroTextures(const TArray<UTexture2D*>& Textures, int32 MaxSize, bool bPointFiltering, bool bDisableMipmaps,
	bool bSkipNormalMaps, bool bApply, bool bSave)
{
	URetroTextureOptions* Options = NewObject<URetroTextureOptions>();
	Options->MaxTextureSize = MaxSize <= 64 ? ERetroTextureSize::S64 : MaxSize <= 128 ? ERetroTextureSize::S128 : MaxSize <= 256 ? ERetroTextureSize::S256 : ERetroTextureSize::S512;
	Options->bPointFiltering = bPointFiltering;
	Options->bDisableMipmaps = bDisableMipmaps;
	Options->bSkipNormalMaps = bSkipNormalMaps;
	Options->bSaveAfterApply = bSave;
	const TArray<RetroTextureUtility::FPlanItem> Plan = RetroTextureUtility::Plan(Textures, *Options, false);
	FString Report = RetroTextureUtility::Describe(Plan, false);
	if (bApply) Report = FString::Printf(TEXT("Applied to %d textures.\n"), RetroTextureUtility::Apply(Plan, *Options)) + Report;
	return Report;
}

FString URetroRenderEditorLibrary::RevertRetroTextures(const TArray<UTexture2D*>& Textures, bool bApply, bool bSave)
{
	const TArray<RetroTextureUtility::FPlanItem> Plan = RetroTextureUtility::Plan(Textures, *GetDefault<URetroTextureOptions>(), true);
	FString Report = RetroTextureUtility::Describe(Plan, true);
	if (bApply) Report = FString::Printf(TEXT("Reverted %d textures.\n"), RetroTextureUtility::Revert(Plan, bSave)) + Report;
	return Report;
}

TArray<UStaticMesh*> URetroRenderEditorLibrary::BakeRetroMeshes(const TArray<UStaticMesh*>& Meshes, FString& Report, float PercentTriangles,
	int32 TargetTriangles, int32 MinimumTriangles, float HardAngleThreshold, bool bRecalculateNormals, const FString& OutputFolder, bool bOverwriteExisting)
{
	URetroDecimateOptions* Options = NewObject<URetroDecimateOptions>();
	Options->Mode = TargetTriangles > 0 ? ERetroDecimateMode::TargetTriangles : ERetroDecimateMode::Percent;
	Options->PercentTriangles = PercentTriangles;
	Options->TargetTriangleCount = FMath::Max(TargetTriangles, 4);
	Options->MinimumTriangles = MinimumTriangles;
	Options->HardAngleThreshold = HardAngleThreshold;
	Options->bRecalculateNormals = bRecalculateNormals;
	Options->OutputFolder.Path = OutputFolder;
	Options->bOverwriteExisting = bOverwriteExisting;
	TArray<RetroMeshBaker::FResult> Results;
	TArray<UStaticMesh*> Baked;
	for (UStaticMesh* Mesh : Meshes)
	{
		Results.Add(RetroMeshBaker::Bake(Mesh, *Options));
		Baked.Add(Results.Last().Baked.Get());
	}
	Report = RetroMeshBaker::Describe(Results);
	return Baked;
}
