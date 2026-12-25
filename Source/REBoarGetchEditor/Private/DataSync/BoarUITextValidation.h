#pragma once

#include "DataSync/BoarTuningTypes.h"
#include "DataSync/BoarUITextTypes.h"

/** 表示テキストの内容を調べる。UObjectやファイルには依存しない。 */
namespace BoarUITextValidation
{
	/** 文章中のプレースホルダーを、重複を除いて名前順に並べて返す。例：「{Current} {Required}」。 */
	FString DescribePlaceholders(const FString& Text, bool bIsFormat);

	/** FText::Formatの書式として正しければtrueを返す。間違っていればOutReasonへ日本語の理由を入れる。 */
	bool IsValidFormat(const FString& Text, FString& OutReason);

	/** Excelのエラー値（#NAME?など）と、列幅不足で保存された「####」を見分ける。 */
	bool IsExcelError(const FString& Text);

	/** Excelで開くと数式、数値、日付、真偽値に変わるおそれがあればtrueを返す。 */
	bool MayBeConvertedByExcel(const FString& Text);

	/** CSVで変更された文章を、取り込み先の現在の文章と比べて調べる。問題はすべてReportへ追加する。 */
	void CheckEditedText(const FBoarUITextRow& AssetRow, const FString& NewText, FBoarTuningReport& Report);
}
