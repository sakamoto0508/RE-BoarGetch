#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RetroRenderEditorLibrary.generated.h"

class UTexture2D;
class UStaticMesh;
class UMaterial;
class UMaterialFunction;
class UMaterialExpression;

/** Retro RenderのEditorツールを、ScriptとBlueprintから使う入口（Retro Renderパネルと同じ処理を通る）。 */
UCLASS()
class URetroRenderEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** TextureにPS1風の設定を適用する。MaxSizeは64／128／256／512。Textureごとの予定・結果の報告を返す。bApply=falseなら予定を出すだけ。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Textures")
	static FString RetroTextures(const TArray<UTexture2D*>& Textures, int32 MaxSize = 256, bool bPointFiltering = true, bool bDisableMipmaps = true,
		bool bSkipNormalMaps = true, bool bApply = false, bool bSave = true);
	/** RetroTexturesで変えた設定を、メタデータに残した元の値へ戻す。bApply=falseなら予定を出すだけ。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Textures")
	static FString RevertRetroTextures(const TArray<UTexture2D*>& Textures, bool bApply = false, bool bSave = true);
	/**
	 * MaterialまたはMaterial Functionから、ノードの接続を外して取り除く（Expressionsが空なら全て）。
	 * MaterialEditingLibrary.DeleteMaterialExpressionと違い、ノードを強制的にGarbageにしない。UE 5.8ではRoot Setから
	 * 参照されているノードでassertが起きるため。外したノードはTransient Packageへ移す。
	 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static int32 RemoveRetroExpressions(UObject* MaterialOrFunction, const TArray<UMaterialExpression*>& Expressions);
	/**
	 * Materialのグラフの接続を、1行1件の文字列に書き出す（ノード名・クラス、全ての入力ピン、Materialの各プロパティ、TextureのMipの取り方）。
	 * 隠れているピンや成分マスクも含むので、文字列が同じならグラフの接続は同じ。組み込みの前後の比較と、失敗したときの復元に使う。
	 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static FString SnapshotMaterialGraph(UMaterial* Material);
	/** SnapshotMaterialGraphの状態へ接続を戻し、後から増えたノードを取り除く。元のノードが無くなっていたら何もせずfalse。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static bool RestoreMaterialGraph(UMaterial* Material, const FString& Snapshot);
	/**
	 * Materialのシェーダーのコンパイルを待ち、エラーを返す。bCheckedがfalseのときは、描画できない実行方法
	 * （-NullRHIなど）のためシェーダーを確かめていない（グラフの変換エラーだけを返す）。
	 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static TArray<FString> GetMaterialCompileErrors(UMaterial* Material, bool& bChecked);
	/** 指定したWorldでのMPCのスカラーの今の値（MPCまたはパラメータが無ければNaN）。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification", meta=(WorldContext="WorldContext"))
	static float GetCollectionScalar(UObject* WorldContext, class UMaterialParameterCollection* Collection, FName Name);
	/** 実行中のHostに、URetroRenderComponentをもう1つ登録する（Worldの担当の検証用）。後でRemoveTestComponentに渡す。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification")
	static class URetroRenderComponent* AddTestRetroComponent(AActor* Host);
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification")
	static void RemoveTestComponent(UActorComponent* Component);
	/** パネルの「Scan / Patch Level Materials」ボタンと同じ処理（PatchRetroMaterials.py -RetroLevelScan を実行する）。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static FString RunLevelMaterialScan(bool bDryRun = true);
	/** Mapを開いたときの通知と同じ判定。EditorのLevelで、処理を組み込んでいないプロジェクトのMaterial・FBXのInstanceを返す。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Materials")
	static TArray<FString> FindUnpatchedLevelMaterials();
	/** 残っているシェーダーのコンパイル数（0なら、画面上の全てのMaterialが既定の代用ではなく本来のシェーダーで描かれている）。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification")
	static int32 GetRemainingShaderJobs();
	/** 待っているシェーダーのコンパイルが全て終わるまで待つ。 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification")
	static void FinishShaderCompilation();
	/**
	 * Retro Renderパネルを画面外で組み立て、描いたタブをPNGに保存する（検証専用）。
	 * 必要ならプリセットを選び（ボタンと同じく、実行中のComponentも動かす）、Textureのプレビューも埋める。
	 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Verification")
	static bool RenderRetroPanelToPng(const FString& Path, int32 Tab, int32 SelectPreset, const TArray<UTexture2D*>& PreviewTextures, int32 Width = 900, int32 Height = 1100);
	/**
	 * Meshのポリゴンを減らしたコピーをベイクする。TargetTrianglesが0より大きいと、割合ではなく三角形の数で指定する。
	 * ベイクしたMeshを返す（Meshesと同じ順。失敗したものはnull）。
	 */
	UFUNCTION(BlueprintCallable, Category="Retro Render|Meshes")
	static TArray<UStaticMesh*> BakeRetroMeshes(const TArray<UStaticMesh*>& Meshes, FString& Report, float PercentTriangles = 0.15f,
		int32 TargetTriangles = 0, int32 MinimumTriangles = 64, float HardAngleThreshold = 30.f, bool bRecalculateNormals = true,
		const FString& OutputFolder = TEXT(""), bool bOverwriteExisting = false);
};
