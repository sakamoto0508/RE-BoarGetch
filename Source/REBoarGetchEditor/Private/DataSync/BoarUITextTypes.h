#pragma once

#include "CoreMinimal.h"

/** 1セル分の文章。改行はLFにそろえて持つ。 */
struct FBoarUITextValue
{
	/** Source Stringと同じ文章。 */
	FString Text;

	// FStringの==は大文字小文字を区別しないため、そのままでは英字の修正を見落とす。
	bool operator==(const FBoarUITextValue& Other) const { return Text.Equals(Other.Text, ESearchCase::CaseSensitive); }
};

/** CSVの1行と、DataAssetの1つのFTextに対応する。 */
struct FBoarUITextRow
{
	/** 「種類/ID/項目名」。DataAssetの配列番号には依存しない。 */
	FString Key;

	/** アセット名と項目を示す参考列。 */
	FString Location;

	/** 文章に含まれるプレースホルダーを示す参考列。 */
	FString Placeholders;

	/** 文章。CSVの行はあるが読み取れなかったときだけ未設定。 */
	TOptional<FBoarUITextValue> Value;

	/** FText::Formatの書式として使われる項目か。DataAssetから読んだ行だけが持つ。 */
	bool bIsFormat = false;
};

/** 表示テキストの全行。並びはCSVへ書く順。 */
using FBoarUITextTable = TArray<FBoarUITextRow>;
