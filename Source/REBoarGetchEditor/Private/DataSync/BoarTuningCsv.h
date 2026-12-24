#pragma once

#include "DataSync/BoarTuningTypes.h"

/** 調整値CSVの文字列・ファイルとFBoarTuningTableを相互に変換する。DataAssetには触れない。 */
namespace BoarTuningCsv
{
	/** 読み戻すと同じ値になる表記を返す。真偽値はExcelの保存形式に合わせてTRUE / FALSEとする。 */
	FString FormatValue(const FBoarTuningValue& Value);

	/** 文字列全体が指定型の値として読めたときだけ値を返す。失敗時はOutReasonへ日本語の理由を入れる。 */
	TOptional<FBoarTuningValue> ParseValue(EBoarTuningType Type, const FString& Text, FString& OutReason);

	/** BOMの有無を問わずUTF-8を文字列へ変換する。不正なUTF-8ならfalseを返す。 */
	bool DecodeUtf8(const TArray<uint8>& Bytes, FString& OutText);

	/** 表をCSV（BOM付きUTF-8、改行CRLF）へ変換する。全セルが設定済みであること。 */
	TArray<uint8> Write(const FBoarTuningSchema& Schema, const FBoarTuningTable& Table);

	/** CSVの構造と型を調べて表へ変換する。問題はすべてReportへ追加し、読めなかったセルは未設定で残す。FileLabelは文面に使うファイル名。 */
	FBoarTuningTable Read(const FBoarTuningSchema& Schema, const FString& Text, const FString& FileLabel, FBoarTuningReport& Report);

	/** ファイルを読んでReadへ渡す。ファイルがない、または不正なUTF-8ならエラーを追加する。 */
	FBoarTuningTable ReadFile(const FBoarTuningSchema& Schema, const FString& Path, FBoarTuningReport& Report);

	/** 参考列が手で書き換えられていれば警告する。ソース側の説明が変わっただけの場合（Baseと同じ）は警告しない。 */
	void WarnEditedReferences(const FBoarTuningSchema& Schema, const FBoarTuningTable& Csv, const FBoarTuningTable& Base, FBoarTuningReport& Report);

	/** 一時ファイルへ書いてから置き換える。失敗した場合、元のファイルは変わらない。 */
	bool WriteFileAtomically(const FString& Path, const TArray<uint8>& Bytes);

	/** 既存ファイルを書き込み用に開けるかを調べる。内容と更新日時は変えない。 */
	bool CanWriteFile(const FString& Path);
}
