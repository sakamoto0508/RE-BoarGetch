#include "DataSync/BoarUITextCsv.h"

#include "DataSync/BoarTuningCsv.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

namespace
{
	enum ETextColumn : int32
	{
		KeyColumn,
		LocationColumn,
		PlaceholdersColumn,
		TextColumn,
	};

	const TArray<FString>& GetHeader()
	{
		static const TArray<FString> Header = {TEXT("Key"), TEXT("Location"), TEXT("Placeholders"), TEXT("Text")};
		return Header;
	}
}

TArray<uint8> BoarUITextCsv::Write(const FBoarUITextTable& Table)
{
	FString Text;
	BoarTuningCsv::AppendRow(Text, GetHeader());

	for (const FBoarUITextRow& Row : Table)
		BoarTuningCsv::AppendRow(Text, {Row.Key, Row.Location, Row.Placeholders, Row.Value.GetValue().Text});

	return BoarTuningCsv::EncodeUtf8(Text);
}

bool BoarUITextCsv::Read(const FString& Text, const FString& FileLabel, FBoarUITextTable& OutTable, FBoarTuningReport& Report)
{
	OutTable.Reset();
	const FCsvParser Parser(Text);
	const FCsvParser::FRows& Rows = Parser.GetRows();

	if (Rows.IsEmpty())
	{
		Report.Error(FString::Printf(TEXT("%s：内容が空です。"), *FileLabel));
		return false;
	}

	const int32 NumErrors = Report.Count(EBoarTuningSeverity::Error);
	const TArray<int32> Columns = BoarTuningCsv::FindColumns(GetHeader(), Rows[0], FileLabel, Report);

	if (Report.Count(EBoarTuningSeverity::Error) > NumErrors)
		return false;

	TSet<FString> SeenKeys;

	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<const TCHAR*>& Cells = Rows[RowIndex];

		// Excelは内容を消した行を「,,,」として残すことがある。情報がない行なので読み飛ばす。
		if (!Cells.ContainsByPredicate([](const TCHAR* Cell) { return *Cell != TEXT('\0'); }))
			continue;

		auto GetCell = [&Cells, &Columns](ETextColumn Column) { return FString(Cells.IsValidIndex(Columns[Column]) ? Cells[Columns[Column]] : TEXT("")); };
		const FString Key = GetCell(KeyColumn);

		if (Key.IsEmpty())
		{
			Report.Error(FString::Printf(TEXT("%s：%d件目の行のKeyが空です。"), *FileLabel, RowIndex));
			continue;
		}

		bool bDuplicated = false;
		SeenKeys.Add(Key, &bDuplicated);

		if (bDuplicated)
		{
			Report.Error(FString::Printf(TEXT("%s：キー「%s」が重複しています。"), *FileLabel, *Key));
			continue;
		}

		FBoarUITextRow& Row = OutTable.AddDefaulted_GetRef();
		Row.Key = Key;

		if (Cells.Num() != Rows[0].Num())
		{
			Report.Error(FString::Printf(TEXT("%s：キー「%s」の行のセル数が%d個です。見出しと同じ%d個にしてください。"), *FileLabel, *Key, Cells.Num(), Rows[0].Num()));
			continue;
		}

		Row.Location = GetCell(LocationColumn);
		Row.Placeholders = GetCell(PlaceholdersColumn);
		Row.Value = FBoarUITextValue{BoarTuningCsv::NormalizeNewLines(GetCell(TextColumn))};
	}

	return true;
}

bool BoarUITextCsv::ReadFile(const FString& Path, FBoarUITextTable& OutTable, FBoarTuningReport& Report)
{
	FString Text;
	return BoarTuningCsv::ReadTextFile(Path, Text, Report) && Read(Text, FPaths::GetCleanFilename(Path), OutTable, Report);
}
