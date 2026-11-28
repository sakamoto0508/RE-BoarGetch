#pragma once
#include "CoreMinimal.h"
#include "Rendering/RetroRenderTypes.h"
#include "RetroRenderEditorTypes.generated.h"

class UTexture2D;
class UStaticMesh;

/** Lookタブに表示する値。実行中の全てのURetroRenderComponent（EditorのビューポートとPIE）へ反映する。 */
UCLASS(Transient)
class URetroLookEditorState : public UObject
{
	GENERATED_BODY()
public:
	/** 選んでいるプリセットの調整値。 */
	UPROPERTY(EditAnywhere, Category="Look", meta=(ShowOnlyInnerProperties)) FRetroRenderParameters Parameters;
};

/** Textureの最大サイズの選択肢（px）。 */
UENUM()
enum class ERetroTextureSize : uint8 { S64 UMETA(DisplayName="64"), S128 UMETA(DisplayName="128"), S256 UMETA(DisplayName="256"), S512 UMETA(DisplayName="512") };

/** Texturesタブで、TextureにPS1風の設定をまとめて適用するときのオプション。 */
UCLASS(Transient)
class URetroTextureOptions : public UObject
{
	GENERATED_BODY()
public:
	/** Textureの最大サイズ。PS1のVRAMでは256pxが実用上の上限だった。 */
	UPROPERTY(EditAnywhere, Category="Texture") ERetroTextureSize MaxTextureSize = ERetroTextureSize::S256;
	/** 最近傍（ポイント）フィルタにするか。 */
	UPROPERTY(EditAnywhere, Category="Texture") bool bPointFiltering = true;
	/** Mipmapを作らないようにするか。 */
	UPROPERTY(EditAnywhere, Category="Texture") bool bDisableMipmaps = true;
	/** Normal Mapを対象から外すか。 */
	UPROPERTY(EditAnywhere, Category="Safety") bool bSkipNormalMaps = true;
	/** UIのTexture Groupを対象から外すか。 */
	UPROPERTY(EditAnywhere, Category="Safety") bool bSkipUITextures = true;
	/** マスク・ラフネス・HDRなど、色ではないデータ（sRGBでないもの）を対象から外すか。 */
	UPROPERTY(EditAnywhere, Category="Safety") bool bSkipNonColorTextures = false;
	/** 適用した後にTextureを保存するか。 */
	UPROPERTY(EditAnywhere, Category="Safety") bool bSaveAfterApply = true;
	int32 GetMaxSize() const { return 64 << int32(MaxTextureSize); }
};

/** ポリゴン削減の量の指定方法（元の三角形数に対する割合か、目標の三角形数か）。 */
UENUM()
enum class ERetroDecimateMode : uint8 { Percent, TargetTriangles };

/** Meshesタブで、ポリゴンを減らしたMeshをベイクするときのオプション。 */
UCLASS(Transient)
class URetroDecimateOptions : public UObject
{
	GENERATED_BODY()
public:
	/** 削減の量の指定方法。 */
	UPROPERTY(EditAnywhere, Category="Reduction") ERetroDecimateMode Mode = ERetroDecimateMode::Percent;
	/** 残す三角形の割合（0.01〜1）。 */
	UPROPERTY(EditAnywhere, Category="Reduction", meta=(ClampMin=0.01, ClampMax=1, EditCondition="Mode==ERetroDecimateMode::Percent")) float PercentTriangles = 0.15f;
	/** 目標の三角形数。 */
	UPROPERTY(EditAnywhere, Category="Reduction", meta=(ClampMin=4, EditCondition="Mode==ERetroDecimateMode::TargetTriangles")) int32 TargetTriangleCount = 800;
	/** これ以下の三角形数のMeshは、削減せずにコピーする（小さな小物が読めなくならないように）。 */
	UPROPERTY(EditAnywhere, Category="Reduction", meta=(ClampMin=0)) int32 MinimumTriangles = 64;
	/** 法線を計算し直すか。 */
	UPROPERTY(EditAnywhere, Category="Normals") bool bRecalculateNormals = true;
	/** 角を硬い辺にする角度（degree）。小さいほど面がはっきり分かれる。PS1風のフラットな陰影は20〜35度ほど。 */
	UPROPERTY(EditAnywhere, Category="Normals", meta=(ClampMin=0, ClampMax=180)) float HardAngleThreshold = 30.f;
	/** 削減しても左右対称を保つか。 */
	UPROPERTY(EditAnywhere, Category="Reduction") bool bKeepSymmetry = false;
	/** ベイクしたMeshのNaniteを切るか。 */
	UPROPERTY(EditAnywhere, Category="Output") bool bDisableNanite = true;
	/** Complex（ポリゴン単位）のCollisionは元のMeshを使い続けるか。Gameplayのトレース結果を変えないため。 */
	UPROPERTY(EditAnywhere, Category="Output") bool bKeepOriginalComplexCollision = true;
	/** 出力先のフォルダ。空なら元のMeshと同じ場所。 */
	UPROPERTY(EditAnywhere, Category="Output", meta=(ContentDir)) FDirectoryPath OutputFolder;
	/** ベイクしたMeshの名前に付ける接尾辞。 */
	UPROPERTY(EditAnywhere, Category="Output") FString Suffix = TEXT("_Retro");
	/**
	 * オフなら、既にベイクしたMeshはそのまま残す（手で直した内容が残る）。オンなら、この設定でベイクし直す。
	 * 出力先に同名のAssetがあっても、このツールが作ったものでなければ上書きしない。
	 */
	UPROPERTY(EditAnywhere, Category="Output") bool bOverwriteExisting = false;
};

namespace RetroTextureUtility
{
	/** 1つのTextureに対する適用予定。 */
	struct FPlanItem
	{
		/** 対象のTexture。寿命は延ばさない。 */
		TWeakObjectPtr<UTexture2D> Texture;
		/** 対象から外すか。 */
		bool bSkip = false;
		/** 予定の内容、または外した理由。 */
		FString Note;
	};
	TArray<FPlanItem> Plan(const TArray<UTexture2D*>& Textures, const URetroTextureOptions& Options, bool bRevert);
	FString Describe(const TArray<FPlanItem>& Items, bool bRevert);
	int32 Apply(const TArray<FPlanItem>& Items, const URetroTextureOptions& Options);
	int32 Revert(const TArray<FPlanItem>& Items, bool bSave);
}

namespace RetroMeshBaker
{
	/** 1つのMeshをベイクした結果。 */
	struct FResult
	{
		/** 元のMesh。 */
		TWeakObjectPtr<UStaticMesh> Source;
		/** ベイクしたMesh（失敗したらnull）。 */
		TWeakObjectPtr<UStaticMesh> Baked;
		/** 元のMeshの三角形数。 */
		int32 SourceTriangles = 0;
		/** ベイクしたMeshの三角形数。 */
		int32 BakedTriangles = 0;
		/** 結果の説明や警告。 */
		FString Note;
	};
	FResult Bake(UStaticMesh* Source, const URetroDecimateOptions& Options);
	FString Describe(const TArray<FResult>& Results);
	/** 選んでいるLevelのActorのMeshを、ベイクしたMeshに差し替える（元のパスはComponentのTagに残す。Undoできる）。 */
	FString ReplaceSelected(const URetroDecimateOptions& Options);
	/** ReplaceSelectedで差し替えたMeshを、Tagに残した元のMeshへ戻す。 */
	FString RestoreSelected();
}
