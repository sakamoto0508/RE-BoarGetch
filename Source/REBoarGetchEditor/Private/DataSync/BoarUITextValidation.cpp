#include "DataSync/BoarUITextValidation.h"

#include "Internationalization/Regex.h"
#include "Internationalization/Text.h"

namespace
{
	bool Matches(const TCHAR* Pattern, const FString& Text)
	{
		FRegexMatcher Matcher(FRegexPattern(Pattern, ERegexPatternFlags::CaseInsensitive), Text);
		return Matcher.FindNext();
	}

	FString GetLeadingSpace(const FString& Text)
	{
		return Text.Left(Text.Len() - Text.TrimStart().Len());
	}

	FString GetTrailingSpace(const FString& Text)
	{
		return Text.Right(Text.Len() - Text.TrimEnd().Len());
	}
}

FString BoarUITextValidation::DescribePlaceholders(const FString& Text, bool bIsFormat)
{
	TArray<FString> Names;

	if (bIsFormat)
	{
		FTextFormat::FromString(Text).GetFormatArgumentNames(Names);
	}
	else
	{
		// 書式として使わない項目では置き換わらないが、誤って書き足した場合に気付けるよう拾う。
		FRegexMatcher Matcher(FRegexPattern(TEXT("\\{([A-Za-z0-9_]+)\\}")), Text);

		while (Matcher.FindNext())
			Names.Add(Matcher.GetCaptureGroup(1));
	}

	Names.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
	FString Result;

	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (Index > 0 && Names[Index].Equals(Names[Index - 1], ESearchCase::CaseSensitive))
			continue;

		Result += (Result.IsEmpty() ? TEXT("{") : TEXT(" {")) + Names[Index] + TEXT("}");
	}

	return Result;
}

bool BoarUITextValidation::IsValidFormat(const FString& Text, FString& OutReason)
{
	// FTextFormatは対応の取れない波括弧をただの文字として受け入れるため、対応はここで調べる。
	int32 Open = INDEX_NONE;

	for (int32 Index = 0; Index < Text.Len(); ++Index)
	{
		const TCHAR Char = Text[Index];

		if (Open == INDEX_NONE && Char == TEXT('`') && Index + 1 < Text.Len() && FString(TEXT("`{}|")).Contains(FString::Chr(Text[Index + 1])))
		{
			++Index;
		}
		else if (Char == TEXT('{'))
		{
			if (Open != INDEX_NONE)
			{
				OutReason = TEXT("「{」が閉じられていません");
				return false;
			}

			Open = Index;
		}
		else if (Char == TEXT('}'))
		{
			if (Open == INDEX_NONE)
			{
				OutReason = TEXT("「}」に対応する「{」がありません");
				return false;
			}

			if (Text.Mid(Open + 1, Index - Open - 1).TrimStartAndEnd().IsEmpty())
			{
				OutReason = TEXT("「{}」の中に名前がありません");
				return false;
			}

			Open = INDEX_NONE;
		}
	}

	if (Open != INDEX_NONE)
	{
		OutReason = TEXT("「{」が閉じられていません");
		return false;
	}

	if (!FTextFormat::FromString(Text).IsValid())
	{
		OutReason = TEXT("書式の指定（|plural など）が正しくありません");
		return false;
	}

	return true;
}

bool BoarUITextValidation::IsExcelError(const FString& Text)
{
	return Matches(TEXT("^\\s*(#(NAME\\?|REF!|VALUE!|DIV/0!|N/A|NULL!|NUM!|SPILL!|CALC!|FIELD!|BLOCKED!|CONNECT!|BUSY!|UNKNOWN!|GETTING_DATA)|#{2,})\\s*$"), Text);
}

bool BoarUITextValidation::MayBeConvertedByExcel(const FString& Text)
{
	// 日本語版Excelは全角の数字と記号も数値や日付として読むため、半角にそろえて調べる。
	FString Normalized = Text.TrimStartAndEnd();

	for (TCHAR& Char : Normalized)
	{
		if (Char >= 0xFF01 && Char <= 0xFF5E)
			Char -= 0xFEE0;
	}

	// 「+」や「---」のような記号だけの文章は、数式にならない。
	return Matches(TEXT("^[=+\\-@]+[^=+\\-@]"), Normalized)
		|| Matches(TEXT("^(true|false)$"), Normalized)
		|| Matches(TEXT("^\\(?[\\\\¥$]?\\s*(\\d[\\d,]*\\.?\\d*|\\.\\d+)(e[+\\-]?\\d+)?\\s*[%円]?\\)?$"), Normalized)
		|| Matches(TEXT("^\\d+ \\d+/\\d+$"), Normalized)
		|| Matches(TEXT("^\\d{1,4}[/\\-]\\d{1,2}([/\\-]\\d{1,4})?(\\s+\\d{1,2}:\\d{2}.*)?$"), Normalized)
		|| Matches(TEXT("^\\d{1,4}:\\d{1,2}(:\\d{1,2})?(\\s*[ap]m?)?$"), Normalized)
		|| Matches(TEXT("^(\\d{1,4}年)?\\d{1,2}月(\\d{1,2}日)?$"), Normalized)
		|| Matches(TEXT("^\\d{1,2}時(\\d{1,2}分(\\d{1,2}秒)?)?$"), Normalized)
		|| Matches(TEXT("^(\\d{1,2}[ \\-/])?(jan|feb|mar|apr|may|jun|jul|aug|sep|oct|nov|dec)[a-z]*[ \\-/]\\d{1,4}$"), Normalized)
		|| Matches(TEXT("^\\d{1,2}[ \\-/]?(jan|feb|mar|apr|may|jun|jul|aug|sep|oct|nov|dec)[a-z]*$"), Normalized);
}

void BoarUITextValidation::CheckEditedText(const FBoarUITextRow& AssetRow, const FString& NewText, FBoarTuningReport& Report)
{
	const FString& Key = AssetRow.Key;

	if (NewText.IsEmpty())
	{
		Report.Warning(FString::Printf(TEXT("%s：文章を空にします。画面には何も表示されなくなります。"), *Key));
		return;
	}

	if (NewText.TrimStartAndEnd().IsEmpty())
	{
		Report.Error(FString::Printf(TEXT("%s：文章が空白だけです。空にする場合は、セルの空白や改行も消してください。"), *Key));
		return;
	}

	if (IsExcelError(NewText))
	{
		Report.Error(FString::Printf(TEXT("%s：Excelのエラー値「%s」になっています。元の文章に戻してください。"), *Key, *NewText));
		return;
	}

	FString Reason;

	if (AssetRow.bIsFormat && !IsValidFormat(NewText, Reason))
		Report.Error(FString::Printf(TEXT("%s：%s。"), *Key, *Reason));

	const FString Placeholders = DescribePlaceholders(NewText, AssetRow.bIsFormat);

	if (AssetRow.bIsFormat && AssetRow.Value->Text.IsEmpty() && AssetRow.Placeholders.IsEmpty())
	{
		// 空の文章からは使える目印が分からない。エラーにすると、一度空にした文章を元に戻せなくなる。
		if (!Placeholders.IsEmpty())
			Report.Warning(FString::Printf(TEXT("%s：元の文章が空のため、プレースホルダー %s が使えるか確認できません。画面で確かめてください。"), *Key, *Placeholders));
	}
	else if (!Placeholders.Equals(AssetRow.Placeholders, ESearchCase::CaseSensitive))
	{
		Report.Error(FString::Printf(TEXT("%s：プレースホルダーがDataAssetと違います（DataAsset=%s、CSV=%s）。増減や改名はDataAsset側で行ってください。"), *Key,
			AssetRow.Placeholders.IsEmpty() ? TEXT("なし") : *AssetRow.Placeholders, Placeholders.IsEmpty() ? TEXT("なし") : *Placeholders));
	}

	const FString& OldText = AssetRow.Value->Text;

	if (!OldText.IsEmpty() && (!GetLeadingSpace(OldText).Equals(GetLeadingSpace(NewText), ESearchCase::CaseSensitive) || !GetTrailingSpace(OldText).Equals(GetTrailingSpace(NewText), ESearchCase::CaseSensitive)))
		Report.Warning(FString::Printf(TEXT("%s：文章の前後の空白か改行が変わっています。"), *Key));
	else if (OldText.IsEmpty() && NewText.TrimStartAndEnd().Len() != NewText.Len())
		Report.Warning(FString::Printf(TEXT("%s：文章の前後に空白か改行があります。"), *Key));
}
