#include "DataSync/BoarTuningCsv.h"

#include <charconv>

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	// 列の並びはKey、参考列、種別列の順。参考列の添字はReadで使う。
	enum EFixedColumn : int32
	{
		KeyColumn,
		DescriptionColumn,
		MinColumn,
		MaxColumn,
		NumFixedColumns,
	};

	TArray<FString> MakeHeader(const FBoarTuningSchema& Schema)
	{
		TArray<FString> Header = {TEXT("Key"), TEXT("Description"), TEXT("Min"), TEXT("Max")};
		Header.Append(Schema.Archetypes);
		return Header;
	}

	FString FormatLimit(const TOptional<float>& Limit)
	{
		return Limit.IsSet() ? BoarTuningCsv::FormatValue(FBoarTuningValue::MakeNumber(Limit.GetValue())) : FString();
	}

	// Excelは0.0を0に変えて保存するため、数値として比べる。
	bool IsSameLimit(const FString& A, const FString& B)
	{
		FString Unused;
		const TOptional<FBoarTuningValue> ValueA = BoarTuningCsv::ParseValue(EBoarTuningType::Number, A, Unused);
		const TOptional<FBoarTuningValue> ValueB = BoarTuningCsv::ParseValue(EBoarTuningType::Number, B, Unused);
		return ValueA.IsSet() && ValueB.IsSet() ? ValueA.GetValue() == ValueB.GetValue() : A.Equals(B, ESearchCase::CaseSensitive);
	}

	bool IsSameReference(const FBoarTuningReference& A, const FBoarTuningReference& B)
	{
		return BoarTuningCsv::NormalizeNewLines(A.Description).Equals(BoarTuningCsv::NormalizeNewLines(B.Description), ESearchCase::CaseSensitive)
			&& IsSameLimit(A.Min, B.Min) && IsSameLimit(A.Max, B.Max);
	}
}

FString BoarTuningCsv::NormalizeNewLines(const FString& Text)
{
	return Text.Replace(TEXT("\r\n"), TEXT("\n")).Replace(TEXT("\r"), TEXT("\n"));
}

void BoarTuningCsv::AppendRow(FString& Out, const TArray<FString>& Cells)
{
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		// GitのCRLF固定はセル内の改行にも及ぶため、checkout後と同じCRLFにそろえる。
		FString Cell = NormalizeNewLines(Cells[Index]).Replace(TEXT("\n"), TEXT("\r\n"));
		int32 Unused = 0;

		if (Cell.FindChar(TEXT(','), Unused) || Cell.FindChar(TEXT('"'), Unused) || Cell.FindChar(TEXT('\n'), Unused))
			Cell = TEXT("\"") + Cell.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");

		if (Index > 0)
			Out += TEXT(",");

		Out += Cell;
	}

	Out += TEXT("\r\n");
}

TArray<uint8> BoarTuningCsv::EncodeUtf8(const FString& Text)
{
	// BOMがないと、ExcelがShift-JISとして開き、日本語が文字化けする。
	TArray<uint8> Bytes = {0xEF, 0xBB, 0xBF};
	const FTCHARToUTF8 Utf8(*Text, Text.Len());
	Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	return Bytes;
}

TArray<int32> BoarTuningCsv::FindColumns(const TArray<FString>& Expected, const TArray<const TCHAR*>& Header, const FString& FileLabel, FBoarTuningReport& Report)
{
	TArray<int32> SourceColumns;
	SourceColumns.Init(INDEX_NONE, Expected.Num());

	for (int32 Column = 0; Column < Header.Num(); ++Column)
	{
		const FString Name = Header[Column];
		const int32 Found = Expected.IndexOfByPredicate([&Name](const FString& Candidate) { return Candidate.Equals(Name, ESearchCase::CaseSensitive); });

		if (Found == INDEX_NONE)
			Report.Error(FString::Printf(TEXT("%s：未知の列「%s」（%d列目）があります。"), *FileLabel, *Name, Column + 1));
		else if (SourceColumns[Found] != INDEX_NONE)
			Report.Error(FString::Printf(TEXT("%s：列「%s」が重複しています。"), *FileLabel, *Name));
		else
			SourceColumns[Found] = Column;
	}

	for (int32 Index = 0; Index < Expected.Num(); ++Index)
	{
		if (SourceColumns[Index] == INDEX_NONE)
			Report.Error(FString::Printf(TEXT("%s：列「%s」がありません。"), *FileLabel, *Expected[Index]));
	}

	return SourceColumns;
}

bool BoarTuningCsv::ReadTextFile(const FString& Path, FString& OutText, FBoarTuningReport& Report)
{
	const FString FileLabel = FPaths::GetCleanFilename(Path);
	TArray<uint8> Bytes;

	if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		Report.Error(FString::Printf(TEXT("%s：ファイルがないか、読み込めません（%s）。"), *FileLabel, *Path));
		return false;
	}

	if (!DecodeUtf8(Bytes, OutText))
	{
		Report.Error(FString::Printf(TEXT("%s：UTF-8として読めません。Excelでは「CSV UTF-8（コンマ区切り）」で保存してください。"), *FileLabel));
		return false;
	}

	return true;
}

FString BoarTuningCsv::FormatValue(const FBoarTuningValue& Value)
{
	if (Value.Type == EBoarTuningType::Flag)
		return Value.bFlag ? TEXT("TRUE") : TEXT("FALSE");

	// to_charsは読み戻すと同じfloatになる最短の桁数を選ぶ。Excelで読みやすいよう指数表記は使わない。
	ANSICHAR Buffer[256];
	const std::to_chars_result Result = std::to_chars(Buffer, Buffer + UE_ARRAY_COUNT(Buffer) - 1, Value.Number, std::chars_format::fixed);
	check(Result.ec == std::errc());
	*Result.ptr = '\0';
	return FString(ANSI_TO_TCHAR(Buffer));
}

TOptional<FBoarTuningValue> BoarTuningCsv::ParseValue(EBoarTuningType Type, const FString& Text, FString& OutReason)
{
	if (Text.TrimStartAndEnd().IsEmpty())
	{
		OutReason = TEXT("空欄です");
		return {};
	}

	if (Type == EBoarTuningType::Flag)
	{
		if (Text.Equals(TEXT("true"), ESearchCase::IgnoreCase))
			return FBoarTuningValue::MakeFlag(true);

		if (Text.Equals(TEXT("false"), ESearchCase::IgnoreCase))
			return FBoarTuningValue::MakeFlag(false);

		OutReason = TEXT("TRUEかFALSEではありません");
		return {};
	}

	// Atofは末尾の余分な文字を黙って捨てるため使わない。from_charsは読み終えた位置を返す。
	const FTCHARToUTF8 Utf8(*Text);
	const ANSICHAR* Begin = reinterpret_cast<const ANSICHAR*>(Utf8.Get());
	const ANSICHAR* End = Begin + Utf8.Length();
	float Number = 0.0f;
	const std::from_chars_result Result = std::from_chars(Begin, End, Number);

	if (Result.ec == std::errc::invalid_argument)
	{
		OutReason = TEXT("数値ではありません");
		return {};
	}

	if (Result.ptr != End)
	{
		OutReason = TEXT("数値の後ろに余分な文字があります");
		return {};
	}

	if (Result.ec == std::errc::result_out_of_range)
	{
		OutReason = TEXT("floatで表せる範囲を超えています");
		return {};
	}

	if (!FMath::IsFinite(Number))
	{
		OutReason = TEXT("NaNまたはInfinityです");
		return {};
	}

	return FBoarTuningValue::MakeNumber(Number);
}

bool BoarTuningCsv::DecodeUtf8(const TArray<uint8>& Bytes, FString& OutText)
{
	OutText.Reset();

	// パーサーはNUL文字を終端とみなし、以降の行を黙って捨ててしまう。
	if (Bytes.Contains(0))
		return false;

	const bool bHasBom = Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF;
	const int32 Offset = bHasBom ? 3 : 0;
	const int32 Length = Bytes.Num() - Offset;

	if (Length == 0)
		return true;

	const uint8* Source = Bytes.GetData() + Offset;
	const FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Source), Length);
	OutText = FString::ConstructFromPtrSize(Decoded.Get(), Decoded.Length());

	// エンジンの変換は不正なバイトを代替文字に置き換える。元のバイト列へ戻らなければ不正と判断できる。
	const FTCHARToUTF8 Encoded(*OutText, OutText.Len());
	return Encoded.Length() == Length && FMemory::Memcmp(Encoded.Get(), Source, Length) == 0;
}

TArray<uint8> BoarTuningCsv::Write(const FBoarTuningSchema& Schema, const FBoarTuningTable& Table)
{
	check(Table.Cells.Num() == Schema.NumCells());
	FString Text;
	AppendRow(Text, MakeHeader(Schema));

	for (int32 ItemIndex = 0; ItemIndex < Schema.Items.Num(); ++ItemIndex)
	{
		const FBoarTuningItem& Item = Schema.Items[ItemIndex];
		TArray<FString> Row = {Item.Key, Item.Description, FormatLimit(Item.Min), FormatLimit(Item.Max)};

		for (int32 ArchetypeIndex = 0; ArchetypeIndex < Schema.Archetypes.Num(); ++ArchetypeIndex)
			Row.Add(FormatValue(Table.Cells[Schema.GetCellIndex(ItemIndex, ArchetypeIndex)].GetValue()));

		AppendRow(Text, Row);
	}

	return EncodeUtf8(Text);
}

FBoarTuningTable BoarTuningCsv::Read(const FBoarTuningSchema& Schema, const FString& Text, const FString& FileLabel, FBoarTuningReport& Report)
{
	FBoarTuningTable Table;
	Table.Cells.SetNum(Schema.NumCells());
	Table.References.SetNum(Schema.Items.Num());

	const FCsvParser Parser(Text);
	const FCsvParser::FRows& Rows = Parser.GetRows();

	if (Rows.IsEmpty())
	{
		Report.Error(FString::Printf(TEXT("%s：内容が空です。"), *FileLabel));
		return Table;
	}

	const TArray<int32> SourceColumns = FindColumns(MakeHeader(Schema), Rows[0], FileLabel, Report);

	if (SourceColumns[KeyColumn] == INDEX_NONE)
		return Table;

	TArray<bool> SeenItems;
	SeenItems.Init(false, Schema.Items.Num());

	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<const TCHAR*>& Row = Rows[RowIndex];

		// Excelは内容を消した行を「,,,」として残すことがある。情報がない行なので読み飛ばす。
		if (!Row.ContainsByPredicate([](const TCHAR* Cell) { return *Cell != TEXT('\0'); }))
			continue;

		auto GetCell = [&Row, &SourceColumns](int32 ExpectedColumn)
		{
			const int32 Column = SourceColumns[ExpectedColumn];
			return FString(Row.IsValidIndex(Column) ? Row[Column] : TEXT(""));
		};

		const FString Key = GetCell(KeyColumn);
		const int32 ItemIndex = Schema.Items.IndexOfByPredicate([&Key](const FBoarTuningItem& Item) { return Item.Key.Equals(Key, ESearchCase::CaseSensitive); });

		if (ItemIndex == INDEX_NONE)
		{
			Report.Error(FString::Printf(TEXT("%s：未知のキー「%s」（%d件目の行）があります。"), *FileLabel, *Key, RowIndex));
			continue;
		}

		if (SeenItems[ItemIndex])
		{
			Report.Error(FString::Printf(TEXT("%s：キー「%s」が重複しています。"), *FileLabel, *Key));
			continue;
		}

		SeenItems[ItemIndex] = true;

		if (Row.Num() != Rows[0].Num())
		{
			Report.Error(FString::Printf(TEXT("%s：キー「%s」の行のセル数が%d個です。見出しと同じ%d個にしてください。"), *FileLabel, *Key, Row.Num(), Rows[0].Num()));
			continue;
		}

		Table.References[ItemIndex] = {GetCell(DescriptionColumn), GetCell(MinColumn), GetCell(MaxColumn)};

		for (int32 ArchetypeIndex = 0; ArchetypeIndex < Schema.Archetypes.Num(); ++ArchetypeIndex)
		{
			if (SourceColumns[NumFixedColumns + ArchetypeIndex] == INDEX_NONE)
				continue;

			const FString Cell = GetCell(NumFixedColumns + ArchetypeIndex);
			const int32 CellIndex = Schema.GetCellIndex(ItemIndex, ArchetypeIndex);
			FString Reason;
			Table.Cells[CellIndex] = ParseValue(Schema.Items[ItemIndex].Type, Cell, Reason);

			if (!Table.Cells[CellIndex].IsSet())
				Report.Error(FString::Printf(TEXT("%s：%s の値「%s」は%s。"), *FileLabel, *Schema.GetCellName(CellIndex), *Cell, *Reason));
		}
	}

	for (int32 ItemIndex = 0; ItemIndex < Schema.Items.Num(); ++ItemIndex)
	{
		if (!SeenItems[ItemIndex])
			Report.Error(FString::Printf(TEXT("%s：キー「%s」がありません。"), *FileLabel, *Schema.Items[ItemIndex].Key));
	}

	return Table;
}

FBoarTuningTable BoarTuningCsv::ReadFile(const FBoarTuningSchema& Schema, const FString& Path, FBoarTuningReport& Report)
{
	FBoarTuningTable Unreadable;
	Unreadable.Cells.SetNum(Schema.NumCells());
	Unreadable.References.SetNum(Schema.Items.Num());

	FString Text;
	return ReadTextFile(Path, Text, Report) ? Read(Schema, Text, FPaths::GetCleanFilename(Path), Report) : Unreadable;
}

void BoarTuningCsv::WarnEditedReferences(const FBoarTuningSchema& Schema, const FBoarTuningTable& Csv, const FBoarTuningTable& Base, FBoarTuningReport& Report)
{
	for (int32 ItemIndex = 0; ItemIndex < Schema.Items.Num(); ++ItemIndex)
	{
		const FBoarTuningItem& Item = Schema.Items[ItemIndex];
		const FBoarTuningReference Current = {Item.Description, FormatLimit(Item.Min), FormatLimit(Item.Max)};

		if (!IsSameReference(Csv.References[ItemIndex], Current) && !IsSameReference(Csv.References[ItemIndex], Base.References[ItemIndex]))
			Report.Warning(FString::Printf(TEXT("%s：Description / Min / Maxは参考列のため、書き換えても取り込みません。次の書き出しで元に戻ります。"), *Item.Key));
	}
}

bool BoarTuningCsv::WriteFileAtomically(const FString& Path, const TArray<uint8>& Bytes)
{
	const FString FullPath = FPaths::ConvertRelativePathToFull(Path);
	const FString TempPath = FullPath + TEXT(".tmp");
	bool bReplaced = false;

	if (FFileHelper::SaveArrayToFile(Bytes, *TempPath))
	{
		// IFileManager::Moveは置き換え先を先に削除するため、移動に失敗すると元のファイルまで失われる。
#if PLATFORM_WINDOWS
		bReplaced = ::MoveFileExW(*TempPath, *FullPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
		bReplaced = FPlatformFileManager::Get().GetPlatformFile().MoveFile(*FullPath, *TempPath);
#endif
	}

	if (!bReplaced)
		IFileManager::Get().Delete(*TempPath, false, false, true);

	return bReplaced;
}

bool BoarTuningCsv::CanWriteFile(const FString& Path)
{
	// 追記モードで開くだけなら内容は変わらない。Excel等が開いていると、共有違反で開けない。
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	if (!PlatformFile.FileExists(*Path) || PlatformFile.IsReadOnly(*Path))
		return false;

	const TUniquePtr<IFileHandle> Handle(PlatformFile.OpenWrite(*Path, true, true));
	return Handle.IsValid();
}
