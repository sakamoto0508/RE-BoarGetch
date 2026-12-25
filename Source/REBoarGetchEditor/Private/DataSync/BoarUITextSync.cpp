#include "DataSync/BoarUITextSync.h"

#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarTuningMerge.h"
#include "DataSync/BoarTuningSync.h"
#include "DataSync/BoarUITextAsset.h"
#include "DataSync/BoarUITextCsv.h"
#include "DataSync/BoarUITextValidation.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UObject/Object.h"

namespace
{
	/** 1つのKeyについての、Base・DataAsset・CSVの行と比較結果。行がなければnullptr。 */
	struct FRowComparison
	{
		/** 比較したKey。 */
		FString Key;

		/** 最後に同期した行。 */
		const FBoarUITextRow* Base = nullptr;

		/** DataAssetの現在の行。 */
		const FBoarUITextRow* Asset = nullptr;

		/** CSVの行。 */
		const FBoarUITextRow* Csv = nullptr;

		/** 行の有無も含めた比較結果。 */
		EBoarTuningMerge Result = EBoarTuningMerge::Unchanged;
	};

	// ログとダイアログの1行に収まるよう、改行を記号で示す。
	FString Quote(const FString& Text)
	{
		return Text.IsEmpty() ? FString(TEXT("（空）")) : TEXT("「") + Text.Replace(TEXT("\n"), TEXT("⏎")) + TEXT("」");
	}

	FString DescribeRow(const FBoarUITextRow* Row)
	{
		if (!Row)
			return TEXT("（行なし）");

		return Row->Value.IsSet() ? Quote(Row->Value->Text) : TEXT("（読めません）");
	}

	FString DescribeThreeWay(const FRowComparison& Row)
	{
		return FString::Printf(TEXT("Base=%s、DataAsset=%s、CSV=%s"), *DescribeRow(Row.Base), *DescribeRow(Row.Asset), *DescribeRow(Row.Csv));
	}

	const FBoarUITextRow* FindRow(const FBoarUITextTable& Table, const FString& Key)
	{
		return Table.FindByPredicate([&Key](const FBoarUITextRow& Row) { return Row.Key.Equals(Key, ESearchCase::CaseSensitive); });
	}

	// CSVの行の過不足はここでエラーにする。読めなかった行は報告済みなので、結果に含めない。
	TArray<FRowComparison> CompareRows(const FBoarUITextTable& Base, const FBoarUITextTable& Asset, const FBoarUITextTable& Csv, const FString& CsvLabel, FBoarTuningReport& Report)
	{
		TArray<FRowComparison> Rows;

		for (const FBoarUITextTable* Table : {&Asset, &Base, &Csv})
		{
			for (const FBoarUITextRow& Source : *Table)
			{
				if (Rows.ContainsByPredicate([&Source](const FRowComparison& Row) { return Row.Key.Equals(Source.Key, ESearchCase::CaseSensitive); }))
					continue;

				Rows.Add({Source.Key, FindRow(Base, Source.Key), FindRow(Asset, Source.Key), FindRow(Csv, Source.Key)});
			}
		}

		Rows.RemoveAll([&CsvLabel, &Report](FRowComparison& Row)
		{
			for (const FBoarUITextRow* Source : {Row.Base, Row.Asset, Row.Csv})
			{
				if (Source && !Source->Value.IsSet())
					return true;
			}

			if (Row.Csv && !Row.Base && !Row.Asset)
			{
				Report.Error(FString::Printf(TEXT("%s：未知のキー「%s」があります。行の追加はDataAsset側で行ってください。"), *CsvLabel, *Row.Key));
				return true;
			}

			if (!Row.Csv && Row.Base && Row.Asset)
			{
				Report.Error(FString::Printf(TEXT("%s：キー「%s」がありません。CSVからDataAssetの行は削除できません。元の行を戻してください（Base=%s）。"), *CsvLabel, *Row.Key, *DescribeRow(Row.Base)));
				return true;
			}

			// 行がない状態も1つの値として比べると、行の追加と削除も値の変更と同じ規則で判定できる。
			auto GetValue = [](const FBoarUITextRow* Source) { return Source ? Source->Value : TOptional<FBoarUITextValue>(); };
			Row.Result = BoarTuningMerge::Compare(GetValue(Row.Base), GetValue(Row.Asset), GetValue(Row.Csv));
			return false;
		});
		return Rows;
	}

	void WarnEditedReferences(const TArray<FRowComparison>& Rows, FBoarTuningReport& Report)
	{
		for (const FRowComparison& Row : Rows)
		{
			if (!Row.Csv)
				continue;

			// DataAsset側の変更で参考列が古くなっただけなら、Baseとは一致する。
			auto IsSame = [&Row](const FBoarUITextRow* Other)
			{
				return Other && Row.Csv->Location.Equals(Other->Location, ESearchCase::CaseSensitive) && Row.Csv->Placeholders.Equals(Other->Placeholders, ESearchCase::CaseSensitive);
			};

			if (!IsSame(Row.Asset) && !IsSame(Row.Base))
				Report.Warning(FString::Printf(TEXT("%s：Location / Placeholdersは参考列のため、書き換えても取り込みません。次の書き出しで元に戻ります。"), *Row.Key));
		}
	}

	void WarnExcelConversion(const FBoarUITextTable& Table, FBoarTuningReport& Report)
	{
		for (const FBoarUITextRow& Row : Table)
		{
			if (BoarUITextValidation::MayBeConvertedByExcel(Row.Value->Text))
				Report.Warning(FString::Printf(TEXT("%s：%s は、Excelで開くと数式、数値、日付などに変わるおそれがあります。Excelで保存した後は、この行を確認してください。"), *Row.Key, *Quote(Row.Value->Text)));
		}
	}

	// 失敗の有無はReportで判断する。
	FBoarUITextTable PrepareExport(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report)
	{
		for (const UObject* Asset : Context.Assets)
			BoarTuningSync::CheckAssetIsSaved(*Asset, Report);

		for (const FString& Path : {Context.CsvPath, Context.BasePath})
		{
			if (IFileManager::Get().FileExists(*Path))
				BoarTuningSync::CheckWritable(Path, Report);
		}

		FBoarUITextTable Table = BoarUITextAsset::Read(Context.Assets, Report);

		if (!Report.HasErrors())
			WarnExcelConversion(Table, Report);

		return Table;
	}

	void DescribeRowChanges(const TArray<FRowComparison>& Rows, FBoarTuningReport& Report)
	{
		for (const FRowComparison& Row : Rows)
		{
			if (Row.Asset && !Row.Csv)
				Report.Info(FString::Printf(TEXT("CSVに行を追加：%s　%s"), *Row.Key, *DescribeRow(Row.Asset)));
			else if (!Row.Asset && Row.Csv)
				Report.Info(FString::Printf(TEXT("CSVから行を削除：%s　%s"), *Row.Key, *DescribeRow(Row.Csv)));
			else if (Row.Result == EBoarTuningMerge::KeepAsset)
				Report.Info(FString::Printf(TEXT("DataAssetの文章を維持：%s　%s（CSVは %s）"), *Row.Key, *DescribeRow(Row.Asset), *DescribeRow(Row.Csv)));
		}
	}

	bool ApplyChanges(const FBoarUITextSyncContext& Context, const TArray<FRowComparison>& Changes, FBoarTuningReport& Report)
	{
		TArray<FString> SavedNames;

		for (UObject* Asset : Context.Assets)
		{
			const TMap<FString, FText> Original = BoarUITextAsset::ReadTexts(*Asset);
			TMap<FString, FText> Edited;

			for (const FRowComparison& Change : Changes)
			{
				if (const FText* Current = Original.Find(Change.Key))
					Edited.Add(Change.Key, BoarUITextAsset::MakeEditedText(*Asset, *Current, Change.Csv->Value->Text));
			}

			// 変更のないDataAssetは保存しない。
			if (Edited.IsEmpty())
				continue;

			const bool bSaved = BoarTuningSync::ApplyAndSave(*Asset, NSLOCTEXT("BoarUITextSync", "ImportTransaction", "表示テキストをCSVから取り込む"),
				[&]() { BoarUITextAsset::WriteTexts(*Asset, Edited); }, [&]() { BoarUITextAsset::WriteTexts(*Asset, Original); }, [&]() { return Context.SaveAsset(*Asset); });

			if (!bSaved)
			{
				Report.Error(FString::Printf(TEXT("%s を保存できませんでした。このDataAssetの文章は元に戻しました。CSVとBaseは変更していません。"), *Asset->GetName()));
				Report.Info(FString::Printf(TEXT("保存済みのDataAsset：%s。原因を取り除いてもう一度「Import」を実行すると、残りから再開します。"), SavedNames.IsEmpty() ? TEXT("なし") : *FString::Join(SavedNames, TEXT("、"))));
				return false;
			}

			SavedNames.Add(Asset->GetName());
			Report.Info(FString::Printf(TEXT("%s を保存しました（%d件）。"), *Asset->GetName(), Edited.Num()));
		}

		return true;
	}
}

bool BoarUITextSync::Export(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report)
{
	const FBoarUITextTable Asset = PrepareExport(Context, Report);

	if (Report.HasErrors())
		return false;

	const TArray<uint8> Bytes = BoarUITextCsv::Write(Asset);

	if (!IFileManager::Get().FileExists(*Context.CsvPath))
	{
		// Baseを先に書く。CSVだけが残ると「Baseの欠落」となり、再実行では復旧できない。
		return BoarTuningSync::UpdateFile(Context.BasePath, Bytes, Report) && BoarTuningSync::UpdateFile(Context.CsvPath, Bytes, Report);
	}

	FBoarUITextTable Csv;
	FBoarUITextTable Base;
	const bool bCsvRead = BoarUITextCsv::ReadFile(Context.CsvPath, Csv, Report);
	const bool bBaseRead = BoarUITextCsv::ReadFile(Context.BasePath, Base, Report);
	TArray<FRowComparison> Rows;

	if (bCsvRead && bBaseRead)
		Rows = CompareRows(Base, Asset, Csv, FPaths::GetCleanFilename(Context.CsvPath), Report);

	for (const FRowComparison& Row : Rows)
	{
		if (Row.Result == EBoarTuningMerge::TakeCsv || Row.Result == EBoarTuningMerge::Conflict)
			Report.Error(FString::Printf(TEXT("CSVに未取り込みの変更があります：%s（%s）。"), *Row.Key, *DescribeThreeWay(Row)));
	}

	if (Report.HasErrors())
	{
		Report.Info(TEXT("CSVの変更を使うなら「Import」を、捨ててよいなら「CSVを破棄して再生成」を実行してください。"));
		return false;
	}

	WarnEditedReferences(Rows, Report);
	DescribeRowChanges(Rows, Report);

	// CSVを先に書く。Baseで失敗してもCSVはDataAssetと一致しているため、再実行で復旧できる。
	return BoarTuningSync::UpdateFile(Context.CsvPath, Bytes, Report) && BoarTuningSync::UpdateFile(Context.BasePath, Bytes, Report);
}

bool BoarUITextSync::Import(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report)
{
	BoarTuningSync::CheckImportPreconditions(Context.Assets, Context.CsvPath, Context.BasePath, Report);

	if (Report.HasErrors())
		return false;

	const FBoarUITextTable Asset = BoarUITextAsset::Read(Context.Assets, Report);
	const FString CsvLabel = FPaths::GetCleanFilename(Context.CsvPath);
	FString CsvText;
	FBoarUITextTable Csv;
	FBoarUITextTable Base;
	const bool bCsvRead = BoarTuningCsv::ReadTextFile(Context.CsvPath, CsvText, Report) && BoarUITextCsv::Read(CsvText, CsvLabel, Csv, Report);
	const bool bBaseRead = BoarUITextCsv::ReadFile(Context.BasePath, Base, Report);

	// 表として読めなければ、比べても全行が「行なし」になるだけで役に立たない。
	if (!bCsvRead || !bBaseRead)
		return false;

	const TArray<FRowComparison> Rows = CompareRows(Base, Asset, Csv, CsvLabel, Report);
	TArray<FRowComparison> Changes;
	TArray<FString> Descriptions;

	for (const FRowComparison& Row : Rows)
	{
		if (Row.Result == EBoarTuningMerge::Conflict)
		{
			Report.Error(FString::Printf(TEXT("衝突：%s（%s）。%s"), *Row.Key, *DescribeThreeWay(Row), Row.Asset
				? TEXT("CSVかDataAssetを、採用する文章にそろえてください。") : TEXT("DataAssetから消えた行です。CSVの行を削除するか、文章をBaseと同じに戻してください。")));
		}

		if (Row.Result == EBoarTuningMerge::TakeCsv)
		{
			Changes.Add(Row);
			Descriptions.Add(FString::Printf(TEXT("%s　%s → %s"), *Row.Key, *DescribeRow(Row.Asset), *DescribeRow(Row.Csv)));
		}

		// 衝突した行も調べ、直すべき点を一度に示す。
		if (Row.Asset && Row.Csv && (Row.Result == EBoarTuningMerge::Conflict || Row.Result == EBoarTuningMerge::TakeCsv))
			BoarUITextValidation::CheckEditedText(*Row.Asset, Row.Csv->Value->Text, Report);
	}

	if (Report.HasErrors())
		return false;

	WarnEditedReferences(Rows, Report);
	DescribeRowChanges(Rows, Report);

	for (const FString& Description : Descriptions)
		Report.Info(TEXT("DataAssetへ反映：") + Description);

	Report.Info(FString::Printf(TEXT("DataAssetへ反映する変更は%d件です。"), Changes.Num()));

	if (!Changes.IsEmpty())
	{
		if (Context.ConfirmChanges)
		{
			if (!Context.ConfirmChanges(Descriptions))
			{
				Report.Info(TEXT("取り消しました。DataAsset、CSV、Baseは変更していません。"));
				return false;
			}

			// 確認を待つ間にCSVが編集されると、その変更をあとの書き出しで消してしまう。
			BoarTuningSync::CheckImportPreconditions(Context.Assets, Context.CsvPath, Context.BasePath, Report);
			FString CurrentText;

			if (!Report.HasErrors() && BoarTuningCsv::ReadTextFile(Context.CsvPath, CurrentText, Report) && !CurrentText.Equals(CsvText, ESearchCase::CaseSensitive))
				Report.Error(FString::Printf(TEXT("%s が確認中に変更されました。もう一度「Import」を実行してください。"), *CsvLabel));

			if (Report.HasErrors())
				return false;
		}

		if (!ApplyChanges(Context, Changes, Report))
			return false;
	}

	// 反映後のDataAssetから作るため、CSVとBaseは必ず正本と一致する。
	const TArray<uint8> Bytes = BoarUITextCsv::Write(BoarUITextAsset::Read(Context.Assets, Report));

	// Baseは最後に更新する。途中で失敗してもBaseが古いままなら、再実行時に「両方が同じ文章に変更」と判定されて復旧できる。
	if (BoarTuningSync::UpdateFile(Context.CsvPath, Bytes, Report) && BoarTuningSync::UpdateFile(Context.BasePath, Bytes, Report))
		return true;

	Report.Info(TEXT("DataAssetの処理は完了しています。もう一度「Import」を実行すると、残りのファイルだけがそろいます。"));
	return false;
}

bool BoarUITextSync::Regenerate(const FBoarUITextSyncContext& Context, FBoarTuningReport& Report)
{
	const FBoarUITextTable Asset = PrepareExport(Context, Report);

	if (Report.HasErrors() || !BoarTuningSync::BackupFiles(Context.CsvPath, Context.BasePath, Context.BackupDirectory, Report))
		return false;

	// CSVを先に書く。Baseだけが新しくなると、捨てるはずの古いCSVの文章がImportで「CSVだけ変更」と扱われてしまう。
	const TArray<uint8> Bytes = BoarUITextCsv::Write(Asset);
	return BoarTuningSync::UpdateFile(Context.CsvPath, Bytes, Report) && BoarTuningSync::UpdateFile(Context.BasePath, Bytes, Report);
}
