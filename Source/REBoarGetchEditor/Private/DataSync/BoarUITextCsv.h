#pragma once

#include "DataSync/BoarTuningTypes.h"
#include "DataSync/BoarUITextTypes.h"

/** 表示テキストのCSVとFBoarUITextTableを相互に変換する。DataAssetには触れない。 */
namespace BoarUITextCsv
{
	/** 表をCSV（BOM付きUTF-8、改行CRLF）へ変換する。全行の文章が設定済みであること。 */
	TArray<uint8> Write(const FBoarUITextTable& Table);

	/** CSVを表へ変換する。列に問題があって行を比べられなければfalseを返す。行ごとの問題はReportへ追加し、続きも読む。 */
	bool Read(const FString& Text, const FString& FileLabel, FBoarUITextTable& OutTable, FBoarTuningReport& Report);

	/** ファイルを読んでReadへ渡す。 */
	bool ReadFile(const FString& Path, FBoarUITextTable& OutTable, FBoarTuningReport& Report);
}
