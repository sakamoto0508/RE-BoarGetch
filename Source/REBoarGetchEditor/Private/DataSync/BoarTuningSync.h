#pragma once

#include "DataSync/BoarTuningTypes.h"

class UBoarDataAsset;

/** 1回のExport / Importで使うDataAssetとファイルの場所をまとめる。Assetの寿命は呼び出し側が保証する。 */
struct FBoarTuningSyncContext
{
	/** 値の正本となるDataAsset。 */
	UBoarDataAsset* Asset = nullptr;

	/** 一括編集用CSVのパス。 */
	FString CsvPath;

	/** 最後に同期した値を保存するBaseのパス。 */
	FString BasePath;

	/** 再生成の前に旧ファイルを退避するフォルダー。 */
	FString BackupDirectory;

	/** DataAssetを保存し、成否を返す処理。テストで保存の失敗を再現するために差し替えられる。 */
	TFunction<bool(UBoarDataAsset&)> SaveAsset;
};

/**
 * Export / Importの手順を制御する。
 * どの関数も成功時だけtrueを返し、経過と失敗の理由をReportへ追加する。ダイアログは出さない。
 */
namespace BoarTuningSync
{
	/** DataAssetの値をCSVとBaseへ書き出す。未取り込みの変更がCSVにあれば何も変えずに中止する。 */
	bool Export(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report);

	/** CSVの変更をDataAssetへ統合して保存し、CSVとBaseをそろえる。エラーが1件でもあれば何も変えずに中止する。 */
	bool Import(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report);

	/** CSVの内容を捨ててDataAssetから作り直す。旧CSVとBaseは先にBackupDirectoryへ退避する。確認は呼び出し側で行う。 */
	bool Regenerate(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report);

	// ここから下はDataAssetの型に依存せず、表示テキストの同期でも使う。

	/** Assetのパッケージを元のファイルへ保存する。SaveAssetの既定の実装。 */
	bool SaveAssetPackage(UObject& Asset);

	/** Assetのパッケージに対応する.uassetのパスを返す。 */
	FString GetAssetFilename(const UObject& Asset);

	/** Assetに未保存の変更があればエラーを追加する。 */
	void CheckAssetIsSaved(const UObject& Asset, FBoarTuningReport& Report);

	/** ファイルに書き込めなければエラーを追加する。 */
	void CheckWritable(const FString& Path, FBoarTuningReport& Report);

	/** 取り込みの前提（PIE中でない、CSVとBaseがある、全ファイルに書き込める、未保存の変更がない）を調べ、満たさなければエラーを追加する。 */
	void CheckImportPreconditions(TConstArrayView<UObject*> Assets, const FString& CsvPath, const FString& BasePath, FBoarTuningReport& Report);

	/** 内容が違うときだけファイルを置き換える。失敗したらエラーを追加してfalseを返す。 */
	bool UpdateFile(const FString& Path, const TArray<uint8>& Bytes, FBoarTuningReport& Report);

	/** CSVとBaseのうち存在するものをDirectoryの下へ複製する。失敗したらエラーを追加してfalseを返す。 */
	bool BackupFiles(const FString& CsvPath, const FString& BasePath, const FString& Directory, FBoarTuningReport& Report);

	/** Undoを記録しながらApplyで値を変えて保存する。保存に失敗したらRestoreで値を戻し、変更なしの状態にしてfalseを返す。 */
	bool ApplyAndSave(UObject& Asset, const FText& Description, TFunctionRef<void()> Apply, TFunctionRef<void()> Restore, TFunctionRef<bool()> Save);
}
