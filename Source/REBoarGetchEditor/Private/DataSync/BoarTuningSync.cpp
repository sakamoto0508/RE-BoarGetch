#include "DataSync/BoarTuningSync.h"

#include "Boar/BoarDataAsset.h"
#include "DataSync/BoarTuningAsset.h"
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarTuningMerge.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	bool HasFile(const FString& Path)
	{
		return IFileManager::Get().FileExists(*Path);
	}

	FString DescribeCell(const TOptional<FBoarTuningValue>& Cell)
	{
		return Cell.IsSet() ? BoarTuningCsv::FormatValue(Cell.GetValue()) : TEXT("（読めません）");
	}

	FString DescribeThreeWay(const TOptional<FBoarTuningValue>& Base, const TOptional<FBoarTuningValue>& Asset, const TOptional<FBoarTuningValue>& Csv)
	{
		return FString::Printf(TEXT("Base=%s、DataAsset=%s、CSV=%s"), *DescribeCell(Base), *DescribeCell(Asset), *DescribeCell(Csv));
	}

	void CheckRange(const FBoarTuningSchema& Schema, const FBoarTuningTable& Table, const FString& SourceLabel, EBoarTuningSeverity Severity, FBoarTuningReport& Report)
	{
		for (int32 CellIndex = 0; CellIndex < Table.Cells.Num(); ++CellIndex)
		{
			const FBoarTuningItem& Item = Schema.Items[CellIndex / Schema.Archetypes.Num()];
			const TOptional<FBoarTuningValue>& Cell = Table.Cells[CellIndex];

			if (!Cell.IsSet() || Cell->Type != EBoarTuningType::Number)
				continue;

			if (Item.Min.IsSet() && Cell->Number < Item.Min.GetValue())
				Report.Messages.Add({Severity, FString::Printf(TEXT("%s：%s の値「%s」が下限 %s を下回っています。"), *SourceLabel, *Schema.GetCellName(CellIndex),
					*DescribeCell(Cell), *BoarTuningCsv::FormatValue(FBoarTuningValue::MakeNumber(Item.Min.GetValue())))});

			if (Item.Max.IsSet() && Cell->Number > Item.Max.GetValue())
				Report.Messages.Add({Severity, FString::Printf(TEXT("%s：%s の値「%s」が上限 %s を上回っています。"), *SourceLabel, *Schema.GetCellName(CellIndex),
					*DescribeCell(Cell), *BoarTuningCsv::FormatValue(FBoarTuningValue::MakeNumber(Item.Max.GetValue())))});
		}
	}

	/** Export系の共通準備の結果。 */
	struct FExportSource
	{
		/** 項目と種別の並び。 */
		FBoarTuningSchema Schema;

		/** DataAssetの現在値。 */
		FBoarTuningTable Asset;
	};

	// 失敗の有無はReportで判断する。
	FExportSource PrepareExport(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report)
	{
		FExportSource Source;
		BoarTuningSync::CheckAssetIsSaved(*Context.Asset, Report);
		Source.Schema = BoarTuningAsset::BuildSchema(BoarTuningAsset::GetSyncedKeys(), Report);

		if (Report.HasErrors())
			return Source;

		Source.Asset = BoarTuningAsset::Read(*Context.Asset, Source.Schema, Report);
		CheckRange(Source.Schema, Source.Asset, Context.Asset->GetName(), EBoarTuningSeverity::Warning, Report);

		for (const FString& Path : {Context.CsvPath, Context.BasePath})
			if (HasFile(Path))
				BoarTuningSync::CheckWritable(Path, Report);

		return Source;
	}
}

bool BoarTuningSync::Export(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report)
{
	const FExportSource Source = PrepareExport(Context, Report);

	if (Report.HasErrors())
		return false;

	const TArray<uint8> Bytes = BoarTuningCsv::Write(Source.Schema, Source.Asset);

	if (!HasFile(Context.CsvPath))
	{
		// Baseを先に書く。CSVだけが残ると「Baseの欠落」となり、再実行では復旧できない。
		return UpdateFile(Context.BasePath, Bytes, Report) && UpdateFile(Context.CsvPath, Bytes, Report);
	}

	const FBoarTuningTable Csv = BoarTuningCsv::ReadFile(Source.Schema, Context.CsvPath, Report);
	const FBoarTuningTable Base = BoarTuningCsv::ReadFile(Source.Schema, Context.BasePath, Report);

	if (Csv.Cells != Base.Cells && Csv.Cells != Source.Asset.Cells)
	{
		for (int32 CellIndex = 0; CellIndex < Csv.Cells.Num(); ++CellIndex)
		{
			if (Csv.Cells[CellIndex].IsSet() && Base.Cells[CellIndex].IsSet() && Csv.Cells[CellIndex] != Base.Cells[CellIndex])
				Report.Error(FString::Printf(TEXT("CSVに未取り込みの変更があります：%s（%s）。"), *Source.Schema.GetCellName(CellIndex),
					*DescribeThreeWay(Base.Cells[CellIndex], Source.Asset.Cells[CellIndex], Csv.Cells[CellIndex])));
		}
	}

	if (Report.HasErrors())
	{
		Report.Info(TEXT("CSVの変更を使うなら「Import」を、捨ててよいなら「CSVを破棄して再生成」を実行してください。"));
		return false;
	}

	BoarTuningCsv::WarnEditedReferences(Source.Schema, Csv, Base, Report);

	// CSVを先に書く。Baseで失敗してもCSVはDataAssetと一致しているため、再実行で復旧できる。
	return UpdateFile(Context.CsvPath, Bytes, Report) && UpdateFile(Context.BasePath, Bytes, Report);
}

bool BoarTuningSync::Import(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report)
{
	UBoarDataAsset& Asset = *Context.Asset;
	CheckImportPreconditions({&Asset}, Context.CsvPath, Context.BasePath, Report);
	const FBoarTuningSchema Schema = BoarTuningAsset::BuildSchema(BoarTuningAsset::GetSyncedKeys(), Report);

	if (Report.HasErrors())
		return false;

	const FBoarTuningTable Original = BoarTuningAsset::Read(Asset, Schema, Report);
	const FBoarTuningTable Csv = BoarTuningCsv::ReadFile(Schema, Context.CsvPath, Report);
	const FBoarTuningTable Base = BoarTuningCsv::ReadFile(Schema, Context.BasePath, Report);
	CheckRange(Schema, Csv, FPaths::GetCleanFilename(Context.CsvPath), EBoarTuningSeverity::Error, Report);

	FBoarTuningTable Merged = Original;
	TArray<FString> Changes;

	for (int32 CellIndex = 0; CellIndex < Schema.NumCells(); ++CellIndex)
	{
		const TOptional<FBoarTuningValue>& BaseCell = Base.Cells[CellIndex];
		const TOptional<FBoarTuningValue>& AssetCell = Original.Cells[CellIndex];
		const TOptional<FBoarTuningValue>& CsvCell = Csv.Cells[CellIndex];

		// 読めなかったセルは報告済み。残りの衝突も一度に見せるため、比較は続ける。
		if (!BaseCell.IsSet() || !AssetCell.IsSet() || !CsvCell.IsSet())
			continue;

		const FString Name = Schema.GetCellName(CellIndex);

		switch (BoarTuningMerge::Compare(BaseCell.GetValue(), AssetCell.GetValue(), CsvCell.GetValue()))
		{
		case EBoarTuningMerge::TakeCsv:
			Merged.Cells[CellIndex] = CsvCell;
			Changes.Add(FString::Printf(TEXT("DataAssetへ反映：%s　%s → %s"), *Name, *DescribeCell(AssetCell), *DescribeCell(CsvCell)));
			break;
		case EBoarTuningMerge::KeepAsset:
			Changes.Add(FString::Printf(TEXT("DataAssetの値を維持：%s　%s（CSVは %s）"), *Name, *DescribeCell(AssetCell), *DescribeCell(CsvCell)));
			break;
		case EBoarTuningMerge::Conflict:
			Report.Error(FString::Printf(TEXT("衝突：%s（%s）。CSVかDataAssetを、採用する値にそろえてください。"), *Name, *DescribeThreeWay(BaseCell, AssetCell, CsvCell)));
			break;
		case EBoarTuningMerge::SameChange:
		case EBoarTuningMerge::Unchanged:
			break;
		}
	}

	if (Report.HasErrors())
		return false;

	CheckRange(Schema, Original, GetAssetLabel(Asset), EBoarTuningSeverity::Warning, Report);
	BoarTuningCsv::WarnEditedReferences(Schema, Csv, Base, Report);

	if (Merged.Cells != Original.Cells && !ApplyAndSave(Asset, NSLOCTEXT("BoarTuningSync", "ImportTransaction", "ボア調整値をCSVから取り込む"),
		[&]() { BoarTuningAsset::Write(Asset, Schema, Merged); }, [&]() { BoarTuningAsset::Write(Asset, Schema, Original); }, [&]() { return Context.SaveAsset(Asset); }))
	{
		Report.Error(FString::Printf(TEXT("%s を保存できませんでした。値を元に戻しました。CSVとBaseは変更していません。"), *GetAssetLabel(Asset)));
		return false;
	}

	for (FString& Change : Changes)
		Report.Info(MoveTemp(Change));

	if (Merged.Cells == Original.Cells)
		Report.Info(TEXT("DataAssetへ反映する変更はありませんでした。"));

	// Baseは最後に更新する。途中で失敗してもBaseが古いままなら、再実行時に「両方が同じ値に変更」と判定されて復旧できる。
	const TArray<uint8> Bytes = BoarTuningCsv::Write(Schema, Merged);

	if (UpdateFile(Context.CsvPath, Bytes, Report) && UpdateFile(Context.BasePath, Bytes, Report))
		return true;

	Report.Info(TEXT("DataAssetの処理は完了しています。もう一度「Import」を実行すると、残りのファイルだけがそろいます。"));
	return false;
}

bool BoarTuningSync::Regenerate(const FBoarTuningSyncContext& Context, FBoarTuningReport& Report)
{
	const FExportSource Source = PrepareExport(Context, Report);

	if (Report.HasErrors())
		return false;

	if (!BackupFiles(Context.CsvPath, Context.BasePath, Context.BackupDirectory, Report))
		return false;

	// CSVを先に書く。Baseだけが新しくなると、捨てるはずの古いCSVの値がImportで「CSVだけ変更」と扱われてしまう。
	const TArray<uint8> Bytes = BoarTuningCsv::Write(Source.Schema, Source.Asset);
	return UpdateFile(Context.CsvPath, Bytes, Report) && UpdateFile(Context.BasePath, Bytes, Report);
}

bool BoarTuningSync::SaveAssetPackage(UObject& Asset)
{
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;

	// 既定のGErrorでは保存の失敗でEditorが落ちるため、警告に留めて戻り値で判断する。
	Args.Error = GWarn;
	Args.SaveFlags = SAVE_NoError;

	// Class Default Objectはパッケージの主なアセットではないため、元のBlueprintを指定する。
	UObject* Blueprint = Asset.HasAnyFlags(RF_ClassDefaultObject) ? UBlueprint::GetBlueprintFromClass(Asset.GetClass()) : nullptr;
	return UPackage::SavePackage(Asset.GetPackage(), Blueprint ? Blueprint : &Asset, *GetAssetFilename(Asset), Args);
}

FString BoarTuningSync::GetAssetLabel(const UObject& Asset)
{
	return FPackageName::GetShortName(Asset.GetPackage());
}

FString BoarTuningSync::GetAssetFilename(const UObject& Asset)
{
	return FPackageName::LongPackageNameToFilename(Asset.GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
}

void BoarTuningSync::CheckAssetIsSaved(const UObject& Asset, FBoarTuningReport& Report)
{
	// 未保存の値を同期すると、あとで変更を破棄したときに「最後に同期した値」がディスク上のどの状態とも一致しなくなる。
	if (Asset.GetPackage()->IsDirty())
		Report.Error(FString::Printf(TEXT("%s に未保存の変更があります。保存するか元に戻してから、もう一度実行してください。"), *GetAssetLabel(Asset)));
}

void BoarTuningSync::CheckWritable(const FString& Path, FBoarTuningReport& Report)
{
	if (!BoarTuningCsv::CanWriteFile(Path))
		Report.Error(FString::Printf(TEXT("%s に書き込めません。Excelなどで開いていれば閉じ、読み取り専用なら解除してください（%s）。"), *FPaths::GetCleanFilename(Path), *Path));
}

void BoarTuningSync::CheckImportPreconditions(TConstArrayView<UObject*> Assets, const FString& CsvPath, const FString& BasePath, FBoarTuningReport& Report)
{
	if (GEditor && GEditor->IsPlaySessionInProgress())
		Report.Error(TEXT("PIEの実行中は取り込めません。PIEを終了してから、もう一度実行してください。"));

	for (UObject* Asset : Assets)
	{
		CheckAssetIsSaved(*Asset, Report);

		// 読み込み時のファイルハンドルが残っていると、書き込みの確認が誤って失敗する。保存処理も同じ理由で最初に解放している。
		ResetLoaders(Asset->GetPackage());
		CheckWritable(GetAssetFilename(*Asset), Report);
	}

	for (const FString& Path : {CsvPath, BasePath})
	{
		if (HasFile(Path))
			CheckWritable(Path, Report);
		else
			Report.Error(FString::Printf(TEXT("%s がありません。CSVがなければ「Export」を、Baseだけがなければ「CSVを破棄して再生成」を実行してください（%s）。"), *FPaths::GetCleanFilename(Path), *Path));
	}
}

bool BoarTuningSync::UpdateFile(const FString& Path, const TArray<uint8>& Bytes, FBoarTuningReport& Report)
{
	// 内容が同じなら書かない。更新日時だけが変わる、意味のない差分を作らないため。
	TArray<uint8> Current;

	if (HasFile(Path) && FFileHelper::LoadFileToArray(Current, *Path) && Current == Bytes)
		return true;

	if (BoarTuningCsv::WriteFileAtomically(Path, Bytes))
	{
		Report.Info(FString::Printf(TEXT("%s を更新しました。"), *FPaths::GetCleanFilename(Path)));
		return true;
	}

	Report.Error(FString::Printf(TEXT("%s を更新できませんでした。ファイルを閉じてから、同じ操作をもう一度実行してください（%s）。"), *FPaths::GetCleanFilename(Path), *Path));
	return false;
}

bool BoarTuningSync::BackupFiles(const FString& CsvPath, const FString& BasePath, const FString& Directory, FBoarTuningReport& Report)
{
	// 連続で実行しても前の退避を上書きしないよう、ミリ秒まで含める。
	const FString Destination = Directory / FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-%s"));

	for (const FString& Path : {CsvPath, BasePath})
	{
		if (!HasFile(Path))
			continue;

		const FString BackupPath = Destination / FPaths::GetCleanFilename(Path);

		if (IFileManager::Get().Copy(*BackupPath, *Path) != COPY_OK)
		{
			Report.Error(FString::Printf(TEXT("%s を退避できないため、再生成を中止しました（%s）。"), *FPaths::GetCleanFilename(Path), *BackupPath));
			return false;
		}

		Report.Info(FString::Printf(TEXT("%s を退避しました：%s"), *FPaths::GetCleanFilename(Path), *FPaths::ConvertRelativePathToFull(BackupPath)));
	}

	return true;
}

bool BoarTuningSync::ApplyAndSave(UObject& Asset, const FText& Description, TFunctionRef<void()> Apply, TFunctionRef<void()> Restore, TFunctionRef<bool()> Save)
{
	FScopedTransaction Transaction(Description);

	// このフラグがないと、Modifyを呼んでもUndoに記録されない。
	Asset.SetFlags(RF_Transactional);
	Asset.Modify();
	Apply();
	Asset.PostEditChange();

	if (Save())
		return true;

	// 開始前に未保存の変更がないことを確認済みなので、値を戻せばディスクの内容と一致し、変更なしの状態に戻せる。
	Restore();
	Asset.PostEditChange();
	Transaction.Cancel();
	Asset.GetPackage()->SetDirtyFlag(false);
	return false;
}
