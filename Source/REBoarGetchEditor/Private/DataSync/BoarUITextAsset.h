#pragma once

#include "DataSync/BoarTuningTypes.h"
#include "DataSync/BoarUITextTypes.h"

/**
 * 表示テキストを持つDataAssetとWBPを、Reflectionだけを使って読み書きする。
 * WBPでは、Class Defaultsの文章（Keyは「Screen/～」）と、Designerで部品に入力した文章（「Layout/～」）を扱う。
 */
namespace BoarUITextAsset
{
	/** 同期するDataAssetのパス。CSVの行もこの順に並ぶ。対象を増減するときに変更するのは、ここと次の一覧だけ。 */
	TConstArrayView<const TCHAR*> GetSyncedAssetPaths();

	/** 使用中のWBPのパスをすべて返す。UnusedとDevのフォルダーは除く。 */
	TArray<FString> FindWidgetBlueprintPaths();

	/** 同期するDataAssetとBlueprintを、CSVに並べる順で読み込む。読み込めないものはエラーにする。 */
	TArray<UObject*> LoadSyncedAssets(FBoarTuningReport& Report);

	/** 同じ型でも、意図して同期しないDataAssetのパス。 */
	TConstArrayView<const TCHAR*> GetExcludedAssetPaths();

	/** /Game/REBoarGetch/にある、同期の対象になり得る型のDataAssetのパスをすべて返す。 */
	TArray<FString> FindCandidateAssetPaths();

	/** 対象と対象外のどちらの一覧にもないDataAssetを警告する。 */
	void WarnUnlistedAssets(const TArray<FString>& CandidatePaths, FBoarTuningReport& Report);

	/** 全DataAssetの文章を決まった順に読む。空や重複したIDと、書き戻せないFText（String Table参照など）はエラーにする。 */
	FBoarUITextTable Read(TConstArrayView<UObject*> Assets, FBoarTuningReport& Report);

	/** 1つのDataAssetのFTextを、Keyをキーにしてそのまま返す。保存に失敗したときの復元に使う。 */
	TMap<FString, FText> ReadTexts(UObject& Asset);

	/** Keyが一致するFTextを置き換える。Asset自身のUndoの記録と、保存は行わない。 */
	void WriteTexts(UObject& Asset, const TMap<FString, FText>& Texts);

	/** NamespaceとKeyを保って文章だけを変えたFTextを返す。空だった場合と、C++の既定値を初めて変える場合は、Editorで入力したときと同じ新しいKeyを付ける。 */
	FText MakeEditedText(UObject& Asset, const FText& Current, const FString& NewText);
}
