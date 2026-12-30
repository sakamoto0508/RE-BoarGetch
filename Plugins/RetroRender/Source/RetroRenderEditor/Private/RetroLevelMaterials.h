#pragma once
#include "CoreMinimal.h"

class UWorld;

namespace RetroLevelMaterials
{
	/**
	 * Worldで使われているプロジェクト（/Game）の表面Materialと、FBXから作られたInstanceのうち、
	 * RetroRenderのジオメトリ処理をまだ組み込んでいないもの。空とMaterial Attributesのグラフは数えない（組み込み対象外のため）。
	 */
	TArray<FString> FindUnpatched(UWorld* World);
	/** このEditorで Scripts/PatchRetroMaterials.py -RetroLevelScan を実行し、読みやすい結果の要約を返す。Python Editor Script Pluginが必要。 */
	FString RunLevelScan(bool bDryRun);
	/** 組み込みを全て外す（PatchRetroMaterials.py -RetroUnpatch）。bPreviewなら予定だけを返す。 */
	FString RunUnpatch(bool bPreview);
}
