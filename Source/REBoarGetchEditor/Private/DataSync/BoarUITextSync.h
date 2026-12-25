#pragma once

#include "DataSync/BoarTuningTypes.h"

/** 1回のExport / Importで使うDataAssetとファイルの場所をまとめる。Assetsの寿命は呼び出し側が保証する。 */
struct FBoarUITextSyncContext
{
	/** 文章の正本となるDataAsset。CSVの行もこの順に並ぶ。 */
	TArray<UObject*> Assets;

	/** 一括編集用CSVのパス。 */
	FString CsvPath;

	/** 最後に同期した文章を保存するBaseのパス。 */
	FString BasePath;

	/** 再生成の前に旧ファイルを退避するフォルダー。 */
	FString BackupDirectory;

	/** DataAssetを保存し、成否を返す処理。テストで保存の失敗を再現するために差し替えられる。 */
	TFunction<bool(UObject&)> SaveAsset;

	/** 反映する変更の一覧を示し、続けてよければtrueを返す処理。未設定なら確認せずに進む。 */
	TFunction<bool(const TArray<FString>&)> ConfirmChanges;
};

/**
 * 表示テキストのExport / Importの手順を制御する。
 * どの関数も成功時だけtrueを返し、経過と失敗の理由をReportへ追加する。
 */
namespace BoarUITextSync
{
	/** DataAssetの文章をCSVとBaseへ書き出す。未取り込みの変更がCSVにあれば何も変えずに中止する。行の増減はDataAssetに合わせる。 */
	bool Export(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report);

	/** CSVの変更をDataAssetへ統合して保存し、CSVとBaseをそろえる。エラーが1件でもあれば何も変えずに中止する。 */
	bool Import(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report);

	/** CSVの内容を捨ててDataAssetから作り直す。旧CSVとBaseは先にBackupDirectoryへ退避する。確認は呼び出し側で行う。 */
	bool Regenerate(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report);
}
