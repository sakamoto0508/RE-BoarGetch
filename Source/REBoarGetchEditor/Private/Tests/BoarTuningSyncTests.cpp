#if WITH_DEV_AUTOMATION_TESTS
#include "Boar/BoarDataAsset.h"
#include "DataSync/BoarTuningAsset.h"
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarTuningSync.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

// 本物のDataAssetとTuningには触れない。/TempはSavedに対応するため、使い捨てのパッケージで実際の保存処理まで確かめられる。

namespace BoarTuningSyncTests
{
	using FRows = TArray<TArray<FString>>;

	/** 中止した操作が何も変えていないことを確かめるための記録。 */
	struct FSnapshot
	{
		/** DataAssetのメモリ上の値。 */
		TArray<TOptional<FBoarTuningValue>> Values;

		/** .uasset、CSV、Baseの内容。存在しなければ空。 */
		TArray<TArray<uint8>> Files;

		bool operator==(const FSnapshot& Other) const { return Values == Other.Values && Files == Other.Files; }
	};

	/** テストごとに独立したDataAssetとフォルダーを用意し、終了時に消す。 */
	class FFixture
	{
	public:
		FFixture()
		{
			const FString Name = TEXT("DataSyncTests/") + FGuid::NewGuid().ToString();
			Directory = FPaths::ProjectSavedDir() / Name;
			UPackage* Package = CreatePackage(*(TEXT("/Temp/") + Name / TEXT("DA_Test")));
			Asset.Reset(NewObject<UBoarDataAsset>(Package, TEXT("DA_Test"), RF_Public | RF_Standalone | RF_Transactional));
			FBoarTuningReport Unused;
			Schema = BoarTuningAsset::BuildSchema(BoarTuningAsset::GetSyncedKeys(), Unused);
			Context.Asset = Asset.Get();
			Context.CsvPath = Directory / TEXT("Test.csv");
			Context.BasePath = Directory / TEXT("Base/Test.base.csv");
			Context.BackupDirectory = Directory / TEXT("Backup");
			Context.SaveAsset = &BoarTuningSync::SaveAssetPackage;
			BoarTuningSync::SaveAssetPackage(*Asset);
		}

		~FFixture()
		{
			ResetLoaders(Asset->GetPackage());
			Asset->GetPackage()->SetDirtyFlag(false);
			Asset->ClearFlags(RF_Public | RF_Standalone);
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		}

		bool Export() { Report = {}; return BoarTuningSync::Export(Context, Report); }
		bool Import() { Report = {}; return BoarTuningSync::Import(Context, Report); }
		bool Regenerate() { Report = {}; return BoarTuningSync::Regenerate(Context, Report); }

		int32 FindCell(const TCHAR* Key, const TCHAR* Archetype) const
		{
			const int32 ItemIndex = Schema.Items.IndexOfByPredicate([Key](const FBoarTuningItem& Item) { return Item.Key == Key; });
			return Schema.GetCellIndex(ItemIndex, Schema.Archetypes.IndexOfByKey(Archetype));
		}

		FBoarTuningTable ReadAsset() const
		{
			FBoarTuningReport Unused;
			return BoarTuningAsset::Read(*Asset, Schema, Unused);
		}

		FString GetAsset(const TCHAR* Key, const TCHAR* Archetype) const
		{
			return BoarTuningCsv::FormatValue(ReadAsset().Cells[FindCell(Key, Archetype)].GetValue());
		}

		void SetAsset(const TCHAR* Key, const TCHAR* Archetype, float Value, bool bSave = true)
		{
			FBoarTuningTable Table = ReadAsset();
			Table.Cells[FindCell(Key, Archetype)] = FBoarTuningValue::MakeNumber(Value);
			BoarTuningAsset::Write(*Asset, Schema, Table);
			Asset->MarkPackageDirty();

			if (bSave)
				BoarTuningSync::SaveAssetPackage(*Asset);
		}

		static FRows ReadRows(const FString& Path)
		{
			TArray<uint8> Bytes;
			FString Text;
			FFileHelper::LoadFileToArray(Bytes, *Path);
			BoarTuningCsv::DecodeUtf8(Bytes, Text);
			const FCsvParser Parser(Text);
			FRows Rows;

			for (const TArray<const TCHAR*>& Source : Parser.GetRows())
			{
				TArray<FString>& Row = Rows.AddDefaulted_GetRef();

				for (const TCHAR* Cell : Source)
					Row.Add(Cell);
			}

			return Rows;
		}

		static void WriteRows(const FString& Path, const FRows& Rows)
		{
			FString Text;

			for (const TArray<FString>& Row : Rows)
			{
				for (int32 Index = 0; Index < Row.Num(); ++Index)
					Text += (Index > 0 ? TEXT(",\"") : TEXT("\"")) + Row[Index].Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");

				Text += TEXT("\r\n");
			}

			FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8);
		}

		void EditRows(TFunctionRef<void(FRows&)> Edit) const
		{
			FRows Rows = ReadRows(Context.CsvPath);
			Edit(Rows);
			WriteRows(Context.CsvPath, Rows);
		}

		void SetCsv(const TCHAR* Key, const TCHAR* Archetype, const TCHAR* Text) const
		{
			EditRows([&](FRows& Rows)
			{
				const int32 Column = Rows[0].IndexOfByKey(Archetype);

				for (TArray<FString>& Row : Rows)
					if (Row[0] == Key)
						Row[Column] = Text;
			});
		}

		FString GetCsv(const TCHAR* Key, const TCHAR* Archetype, const FString& Path) const
		{
			const FRows Rows = ReadRows(Path);
			const TArray<FString>* Row = Rows.FindByPredicate([Key](const TArray<FString>& Candidate) { return Candidate[0] == Key; });
			return Row ? (*Row)[Rows[0].IndexOfByKey(Archetype)] : FString();
		}

		FSnapshot Capture() const
		{
			FSnapshot Snapshot;
			Snapshot.Values = ReadAsset().Cells;

			for (const FString& Path : {BoarTuningSync::GetAssetFilename(*Asset), Context.CsvPath, Context.BasePath})
			{
				TArray<uint8>& Bytes = Snapshot.Files.AddDefaulted_GetRef();

				if (IFileManager::Get().FileExists(*Path))
					FFileHelper::LoadFileToArray(Bytes, *Path);
			}

			return Snapshot;
		}

		bool HasError(const FString& Text) const
		{
			return Report.Messages.ContainsByPredicate([&Text](const FBoarTuningMessage& Message) { return Message.Severity == EBoarTuningSeverity::Error && Message.Text.Contains(Text); });
		}

		FString JoinMessages() const
		{
			return FString::JoinBy(Report.Messages, TEXT(" | "), [](const FBoarTuningMessage& Message) { return Message.Text; });
		}

		/** このテスト専用のDataAsset。 */
		TStrongObjectPtr<UBoarDataAsset> Asset;

		/** 本物と同じ15項目×4種の定義。 */
		FBoarTuningSchema Schema;

		/** テスト用フォルダーを指す同期の設定。 */
		FBoarTuningSyncContext Context;

		/** 直前の操作の報告。 */
		FBoarTuningReport Report;

		/** Saved配下のテスト専用フォルダー。 */
		FString Directory;
	};
}

using BoarTuningSyncTests::FFixture;
using BoarTuningSyncTests::FSnapshot;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningNoChangeTest, "REBoarGetch.DataSync.Sync.NoChange",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningNoChangeTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	int32 NumSaves = 0;
	Fixture.Context.SaveAsset = [&NumSaves](UBoarDataAsset&) { ++NumSaves; return true; };
	TestTrue(TEXT("初回Export"), Fixture.Export());
	const FSnapshot Exported = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseは同じ内容"), Exported.Files[1].Num() > 0 && Exported.Files[1] == Exported.Files[2]);

	TestTrue(TEXT("無変更Import"), Fixture.Import());
	TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Exported);
	TestTrue(TEXT("無変更Export"), Fixture.Export());
	TestTrue(TEXT("Exportを繰り返しても同じ"), Fixture.Capture() == Exported);

	// Excelなどで表記だけが変わった場合。
	Fixture.SetCsv(TEXT("StaminaRecoverExitRatio"), TEXT("Normal"), TEXT("0.40"));
	Fixture.SetCsv(TEXT("bUseStamina"), TEXT("EscapeSpecialist"), TEXT("true"));
	TestTrue(TEXT("表記だけの違いはExportを止めない"), Fixture.Export());
	Fixture.SetCsv(TEXT("StaminaRecoverExitRatio"), TEXT("Normal"), TEXT("0.40"));
	TestTrue(TEXT("表記だけの違いのImport"), Fixture.Import());
	TestTrue(TEXT("値もファイルも元どおり"), Fixture.Capture() == Exported);
	TestEqual(TEXT("DataAssetを一度も保存しない"), NumSaves, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningIntegrateTest, "REBoarGetch.DataSync.Sync.Integrate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningIntegrateTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();

	// CSVだけの変更。
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1300.5"));
	Fixture.SetCsv(TEXT("bUseStamina"), TEXT("Normal"), TEXT("TRUE"));
	const FSnapshot BeforeImport = Fixture.Capture();
	TestTrue(TEXT("CSVだけの変更をImport"), Fixture.Import());
	TestEqual(TEXT("floatを反映"), Fixture.GetAsset(TEXT("SightRange"), TEXT("Normal")), FString(TEXT("1300.5")));
	TestEqual(TEXT("boolを反映"), Fixture.GetAsset(TEXT("bUseStamina"), TEXT("Normal")), FString(TEXT("TRUE")));
	TestEqual(TEXT("他の種別は変わらない"), Fixture.GetAsset(TEXT("SightRange"), TEXT("CageBreaker")), FString(TEXT("1200")));
	const FSnapshot AfterImport = Fixture.Capture();
	TestFalse(TEXT(".uassetが更新される"), AfterImport.Files[0] == BeforeImport.Files[0]);
	TestTrue(TEXT("CSVとBaseがそろう"), AfterImport.Files[1] == AfterImport.Files[2]);
	TestFalse(TEXT("未保存の変更が残らない"), Fixture.Asset->GetPackage()->IsDirty());

	// DataAssetだけの変更。
	Fixture.SetAsset(TEXT("EscapeRange"), TEXT("PlayerAttacker"), 650.0f);
	TestTrue(TEXT("DAだけの変更をImport"), Fixture.Import());
	TestEqual(TEXT("DAの値を維持"), Fixture.GetAsset(TEXT("EscapeRange"), TEXT("PlayerAttacker")), FString(TEXT("650")));
	TestEqual(TEXT("CSVへ反映"), Fixture.GetCsv(TEXT("EscapeRange"), TEXT("PlayerAttacker"), Fixture.Context.CsvPath), FString(TEXT("650")));
	Fixture.SetAsset(TEXT("EscapeRange"), TEXT("PlayerAttacker"), 660.0f);
	TestTrue(TEXT("DAだけの変更をExport"), Fixture.Export());
	TestEqual(TEXT("ExportでもCSVへ反映"), Fixture.GetCsv(TEXT("EscapeRange"), TEXT("PlayerAttacker"), Fixture.Context.CsvPath), FString(TEXT("660")));

	// 別々のセルを両側で変更し、1セルは両側で同じ値にする。
	Fixture.SetAsset(TEXT("MaxStamina"), TEXT("CageBreaker"), 150.0f);
	Fixture.SetAsset(TEXT("ChaseRange"), TEXT("Normal"), 777.0f);
	Fixture.SetCsv(TEXT("BaseWalkSpeed"), TEXT("EscapeSpecialist"), TEXT("500"));
	Fixture.SetCsv(TEXT("ChaseRange"), TEXT("Normal"), TEXT("777"));
	TestTrue(TEXT("両側の変更を統合"), Fixture.Import());

	for (const FString& Path : {Fixture.Context.CsvPath, Fixture.Context.BasePath})
	{
		TestEqual(TEXT("DA側の変更"), Fixture.GetCsv(TEXT("MaxStamina"), TEXT("CageBreaker"), Path), FString(TEXT("150")));
		TestEqual(TEXT("CSV側の変更"), Fixture.GetCsv(TEXT("BaseWalkSpeed"), TEXT("EscapeSpecialist"), Path), FString(TEXT("500")));
		TestEqual(TEXT("同じ変更"), Fixture.GetCsv(TEXT("ChaseRange"), TEXT("Normal"), Path), FString(TEXT("777")));
	}

	TestEqual(TEXT("DAにDA側の変更"), Fixture.GetAsset(TEXT("MaxStamina"), TEXT("CageBreaker")), FString(TEXT("150")));
	TestEqual(TEXT("DAにCSV側の変更"), Fixture.GetAsset(TEXT("BaseWalkSpeed"), TEXT("EscapeSpecialist")), FString(TEXT("500")));

	// 保存したファイルを別の名前で読み直し、メモリ上だけの変更でないことを確かめる。
	const FString Copy = Fixture.Directory / TEXT("DA_Copy.uasset");
	IFileManager::Get().Copy(*Copy, *BoarTuningSync::GetAssetFilename(*Fixture.Asset));
	UPackage* CopyPackage = LoadPackage(nullptr, *Copy, LOAD_None);
	const UBoarDataAsset* Loaded = CopyPackage ? FindObject<UBoarDataAsset>(CopyPackage, TEXT("DA_Test")) : nullptr;
	FBoarTuningReport Unused;
	TestTrue(TEXT("ディスク上の値も同じ"), Loaded && BoarTuningAsset::Read(*Loaded, Fixture.Schema, Unused).Cells == Fixture.ReadAsset().Cells);

	if (CopyPackage)
		ResetLoaders(CopyPackage);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningConflictTest, "REBoarGetch.DataSync.Sync.Conflict",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningConflictTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetAsset(TEXT("SightRange"), TEXT("Normal"), 1300.0f);
	Fixture.SetAsset(TEXT("EscapeRange"), TEXT("Normal"), 510.0f);
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1400"));
	Fixture.SetCsv(TEXT("EscapeRange"), TEXT("Normal"), TEXT("520"));
	// 衝突していない変更も、他に衝突があれば取り込まない。
	Fixture.SetCsv(TEXT("MaxStamina"), TEXT("Normal"), TEXT("200"));

	const FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("衝突で中止"), Fixture.Import());
	TestTrue(TEXT("DA / CSV / Baseが変わらない"), Fixture.Capture() == Before);
	TestEqual(TEXT("衝突をまとめて報告"), Fixture.Report.Count(EBoarTuningSeverity::Error), 2);
	TestTrue(*FString::Printf(TEXT("3値を示す：%s"), *Fixture.JoinMessages()), Fixture.HasError(TEXT("SightRange / Normal（Base=1200、DataAsset=1300、CSV=1400）")));

	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1300"));
	Fixture.SetCsv(TEXT("EscapeRange"), TEXT("Normal"), TEXT("510"));
	TestTrue(TEXT("値をそろえれば取り込める"), Fixture.Import());
	TestEqual(TEXT("残りの変更も反映"), Fixture.GetAsset(TEXT("MaxStamina"), TEXT("Normal")), FString(TEXT("200")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningInvalidInputTest, "REBoarGetch.DataSync.Sync.InvalidInput",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningInvalidInputTest::RunTest(const FString& Parameters)
{
	using BoarTuningSyncTests::FRows;

	FFixture Fixture;
	Fixture.Export();
	const FRows Original = FFixture::ReadRows(Fixture.Context.CsvPath);

	auto CheckRejected = [&](const TCHAR* Case, const TCHAR* ExpectedText)
	{
		const FSnapshot Before = Fixture.Capture();
		TestFalse(*FString::Printf(TEXT("%s で中止"), Case), Fixture.Import());
		TestTrue(*FString::Printf(TEXT("%s を説明する：%s"), Case, *Fixture.JoinMessages()), Fixture.HasError(ExpectedText));
		TestTrue(*FString::Printf(TEXT("%s で何も変わらない"), Case), Fixture.Capture() == Before);
		TestFalse(*FString::Printf(TEXT("%s ではExportも中止"), Case), Fixture.Export());
		TestTrue(*FString::Printf(TEXT("%s のCSVをExportで上書きしない"), Case), Fixture.Capture() == Before);
		FFixture::WriteRows(Fixture.Context.CsvPath, Original);
	};

	// 正しい変更を1件混ぜ、エラーがあれば一部だけ反映されることもないと確かめる。
	auto CheckRows = [&](const TCHAR* Case, const TCHAR* ExpectedText, TFunctionRef<void(FRows&)> Edit)
	{
		Fixture.SetCsv(TEXT("MaxStamina"), TEXT("Normal"), TEXT("200"));
		Fixture.EditRows(Edit);
		CheckRejected(Case, ExpectedText);
	};

	CheckRows(TEXT("未知のキー"), TEXT("未知のキー「Unknown」"), [](FRows& Rows) { Rows.Add(FRows::ElementType(Rows[1])); Rows.Last()[0] = TEXT("Unknown"); });
	CheckRows(TEXT("大文字小文字が違うキー"), TEXT("未知のキー「sightrange」"), [](FRows& Rows) { Rows[1][0] = TEXT("sightrange"); });
	CheckRows(TEXT("キーの欠落"), TEXT("キー「SightRange」がありません"), [](FRows& Rows) { Rows.RemoveAt(1); });
	CheckRows(TEXT("キーの重複"), TEXT("キー「SightRange」が重複"), [](FRows& Rows) { Rows.Add(FRows::ElementType(Rows[1])); });
	CheckRows(TEXT("未知の列"), TEXT("未知の列「Extra」"), [](FRows& Rows) { for (TArray<FString>& Row : Rows) Row.Add(TEXT("Extra")); });
	CheckRows(TEXT("列の欠落"), TEXT("列「CageBreaker」がありません"), [](FRows& Rows) { for (TArray<FString>& Row : Rows) Row.Pop(); });
	CheckRows(TEXT("列の重複"), TEXT("列「Normal」が重複"), [](FRows& Rows) { for (TArray<FString>& Row : Rows) Row.Add(FString(Row[4])); });
	CheckRows(TEXT("セルの不足"), TEXT("セル数"), [](FRows& Rows) { Rows[1].Pop(); });

	/** セルの値のエラー1件分。 */
	struct FCellCase
	{
		/** 項目名。 */
		const TCHAR* Key;

		/** CSVへ書く値。 */
		const TCHAR* Text;

		/** 報告に含まれるべき理由。 */
		const TCHAR* Reason;
	};

	const FCellCase Cases[] = {
		{TEXT("SightRange"), TEXT(""), TEXT("空欄")},
		{TEXT("SightRange"), TEXT("abc"), TEXT("数値ではありません")},
		{TEXT("SightRange"), TEXT("12abc"), TEXT("余分な文字")},
		{TEXT("SightRange"), TEXT("nan"), TEXT("NaN")},
		{TEXT("SightRange"), TEXT("Infinity"), TEXT("Infinity")},
		{TEXT("bUseStamina"), TEXT("yes"), TEXT("TRUEかFALSE")},
		{TEXT("SightRange"), TEXT("-1"), TEXT("下限 0")},
		{TEXT("EscapeSpeedMultiplier"), TEXT("0.05"), TEXT("下限 0.1")},
		{TEXT("SightAngleDegrees"), TEXT("360.5"), TEXT("上限 360")},
	};

	for (const FCellCase& Case : Cases)
	{
		const FString Label = FString::Printf(TEXT("%s=「%s」"), Case.Key, Case.Text);
		Fixture.SetCsv(TEXT("MaxStamina"), TEXT("Normal"), TEXT("200"));
		Fixture.SetCsv(Case.Key, TEXT("CageBreaker"), Case.Text);
		TestFalse(TEXT("取り込まない"), Fixture.Import());
		TestTrue(TEXT("キーと種別を示す"), Fixture.HasError(FString(Case.Key) + TEXT(" / CageBreaker")));
		TestTrue(TEXT("問題の値を示す"), Fixture.HasError(FString::Printf(TEXT("「%s」"), Case.Text)));
		CheckRejected(*Label, Case.Reason);
	}

	// 複数のエラーは1回で報告する。
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("abc"));
	Fixture.SetCsv(TEXT("ChaseRange"), TEXT("CageBreaker"), TEXT("-5"));
	Fixture.SetCsv(TEXT("EscapeRange"), TEXT("CageBreaker"), TEXT(""));
	Fixture.Import();
	TestEqual(TEXT("3件をまとめて報告"), Fixture.Report.Count(EBoarTuningSeverity::Error), 3);

	FFileHelper::SaveArrayToFile(TArray<uint8>({0x4B, 0x65, 0x79, 0x93, 0xFA}), *Fixture.Context.CsvPath);
	CheckRejected(TEXT("不正なUTF-8"), TEXT("UTF-8として読めません"));

	// 種別がDataAssetに未登録の場合。コード既定値で補わない。
	const FMapProperty* Map = FindFProperty<FMapProperty>(UBoarDataAsset::StaticClass(), TEXT("ArchetypeSettings"));
	FScriptMapHelper_InContainer Helper(Map, Fixture.Asset.Get());
	const EBoarArchetype Removed = EBoarArchetype::CageBreaker;
	Helper.RemovePair(&Removed);
	BoarTuningSync::SaveAssetPackage(*Fixture.Asset);
	const FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("種別が未登録ならImportを中止"), Fixture.Import());
	TestTrue(TEXT("未登録の種別を示す"), Fixture.HasError(TEXT("種別「CageBreaker」")));
	TestFalse(TEXT("種別が未登録ならExportを中止"), Fixture.Export());
	TestFalse(TEXT("種別が未登録なら再生成を中止"), Fixture.Regenerate());
	TestTrue(TEXT("未登録で何も変わらない"), Fixture.Capture() == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningExportGuardTest, "REBoarGetch.DataSync.Sync.ExportGuard",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningExportGuardTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1400"));
	FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("未取り込みの変更があれば中止"), Fixture.Export());
	TestTrue(TEXT("差分を示す"), Fixture.HasError(TEXT("SightRange / Normal（Base=1200、DataAsset=1200、CSV=1400）")));
	TestTrue(TEXT("CSVを上書きしない"), Fixture.Capture() == Before);

	// 全値がDataAssetと一致すれば、Baseと違っていても更新できる。
	Fixture.SetAsset(TEXT("SightRange"), TEXT("Normal"), 1400.0f);
	TestTrue(TEXT("DAと一致していれば更新"), Fixture.Export());
	TestEqual(TEXT("Baseも更新"), Fixture.GetCsv(TEXT("SightRange"), TEXT("Normal"), Fixture.Context.BasePath), FString(TEXT("1400")));

	Fixture.EditRows([](BoarTuningSyncTests::FRows& Rows) { Rows.RemoveAt(1); });
	Before = Fixture.Capture();
	TestFalse(TEXT("キーの不一致で中止"), Fixture.Export());
	TestTrue(TEXT("キーの不一致で上書きしない"), Fixture.Capture() == Before);

	// 旧CSVを退避してから作り直す。
	TArray<uint8> OldCsv = Before.Files[1];
	TestTrue(TEXT("破棄して再生成"), Fixture.Regenerate());
	const FSnapshot Regenerated = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseがそろう"), Regenerated.Files[1].Num() > 0 && Regenerated.Files[1] == Regenerated.Files[2]);
	TestTrue(TEXT("DAは変えない"), Regenerated.Files[0] == Before.Files[0] && Regenerated.Values == Before.Values);
	TArray<FString> Backups;
	IFileManager::Get().FindFilesRecursive(Backups, *Fixture.Context.BackupDirectory, TEXT("*.csv"), true, false);
	TestEqual(TEXT("CSVとBaseを退避"), Backups.Num(), 2);
	const FString* BackupCsv = Backups.FindByPredicate([](const FString& Path) { return Path.EndsWith(TEXT("/Test.csv")); });
	TArray<uint8> BackupBytes;
	TestTrue(TEXT("退避した内容が旧CSVと同じ"), BackupCsv && FFileHelper::LoadFileToArray(BackupBytes, **BackupCsv) && BackupBytes == OldCsv);

	IFileManager::Get().Delete(*Fixture.Context.BasePath);
	Before = Fixture.Capture();
	TestFalse(TEXT("Baseがなければ Exportを中止"), Fixture.Export());
	TestFalse(TEXT("Baseがなければ Importを中止"), Fixture.Import());
	TestTrue(TEXT("Baseなしで何も変わらない"), Fixture.Capture() == Before);
	TestTrue(TEXT("再生成で復旧"), Fixture.Regenerate() && Fixture.Import());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningPreconditionTest, "REBoarGetch.DataSync.Sync.Precondition",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningPreconditionTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1400"));
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	// 開いているハンドルや読み取り専用属性で、書き込めない状態を作る。
	for (const FString& Path : {BoarTuningSync::GetAssetFilename(*Fixture.Asset), Fixture.Context.CsvPath, Fixture.Context.BasePath})
	{
		const FSnapshot Before = Fixture.Capture();
		const FString Name = FPaths::GetCleanFilename(Path);
		{
			const TUniquePtr<IFileHandle> Lock(PlatformFile.OpenWrite(*Path, true, true));
			TestTrue(TEXT("ファイルを開いた"), Lock.IsValid());
			TestFalse(*FString::Printf(TEXT("%s が開かれていれば中止"), *Name), Fixture.Import());
			TestTrue(TEXT("ファイル名を示す"), Fixture.HasError(Name + TEXT(" に書き込めません")));
		}

		PlatformFile.SetReadOnly(*Path, true);
		TestFalse(*FString::Printf(TEXT("%s が読み取り専用なら中止"), *Name), Fixture.Import());
		PlatformFile.SetReadOnly(*Path, false);
		TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);
	}

	Fixture.SetAsset(TEXT("ChaseRange"), TEXT("Normal"), 800.0f, false);
	const FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("未保存の変更があればImportを中止"), Fixture.Import());
	TestTrue(TEXT("未保存を説明する"), Fixture.HasError(TEXT("未保存の変更")));
	TestFalse(TEXT("未保存の変更があればExportを中止"), Fixture.Export());
	TestTrue(TEXT("未保存の値もそのまま"), Fixture.Capture() == Before && Fixture.Asset->GetPackage()->IsDirty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningRecoveryTest, "REBoarGetch.DataSync.Sync.Recovery",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningRecoveryTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();

	// DataAssetの保存に失敗した場合。
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1400"));
	const FSnapshot Before = Fixture.Capture();
	Fixture.Context.SaveAsset = [](UBoarDataAsset&) { return false; };
	TestFalse(TEXT("保存の失敗で中止"), Fixture.Import());
	TestTrue(TEXT("値を戻し、CSVとBaseも変えない"), Fixture.Capture() == Before);
	TestFalse(TEXT("変更なしの状態に戻す"), Fixture.Asset->GetPackage()->IsDirty());

	// 保存の直後にCSVまたはBaseだけがロックされた場合。
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	int32 NextValue = 1500;

	for (const FString& Path : {Fixture.Context.CsvPath, Fixture.Context.BasePath})
	{
		const FString Expected = FString::FromInt(NextValue++);
		Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), *Expected);
		Fixture.SetAsset(TEXT("ChaseRange"), TEXT("Normal"), static_cast<float>(NextValue));
		TUniquePtr<IFileHandle> Lock;
		Fixture.Context.SaveAsset = [&](UBoarDataAsset& Asset)
		{
			Lock.Reset(PlatformFile.OpenWrite(*Path, true, true));
			return BoarTuningSync::SaveAssetPackage(Asset);
		};
		TestFalse(TEXT("更新できなければ失敗を返す"), Fixture.Import());
		TestEqual(TEXT("DataAssetは保存済み"), Fixture.GetAsset(TEXT("SightRange"), TEXT("Normal")), Expected);
		Lock.Reset();
		Fixture.Context.SaveAsset = &BoarTuningSync::SaveAssetPackage;
		TestTrue(TEXT("再実行で復旧"), Fixture.Import());
		const FSnapshot After = Fixture.Capture();
		TestTrue(TEXT("CSVとBaseがそろう"), After.Files[1] == After.Files[2]);
		TestEqual(TEXT("値は維持"), Fixture.GetCsv(TEXT("SightRange"), TEXT("Normal"), Fixture.Context.BasePath), Expected);
	}

	TArray<FString> Leftovers;
	IFileManager::Get().FindFilesRecursive(Leftovers, *Fixture.Directory, TEXT("*.tmp"), true, false);
	TestEqual(TEXT("一時ファイルを残さない"), Leftovers.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningUndoTest, "REBoarGetch.DataSync.Sync.Undo",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningUndoTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetCsv(TEXT("SightRange"), TEXT("Normal"), TEXT("1400"));
	TestTrue(TEXT("Import"), Fixture.Import());
	TestTrue(TEXT("Undoできる"), GEditor && GEditor->UndoTransaction());
	TestEqual(TEXT("元の値に戻る"), Fixture.GetAsset(TEXT("SightRange"), TEXT("Normal")), FString(TEXT("1200")));
	TestTrue(TEXT("未保存の変更として扱う"), Fixture.Asset->GetPackage()->IsDirty());
	return true;
}
#endif
