#if WITH_DEV_AUTOMATION_TESTS
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarTuningSync.h"
#include "DataSync/BoarUITextAsset.h"
#include "DataSync/BoarUITextCsv.h"
#include "DataSync/BoarUITextSync.h"
#include "DataSync/BoarUITextValidation.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/StringTableRegistry.h"
#include "Internationalization/TextPackageNamespaceUtil.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Stage/StageConfig.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

// 本物のDataAssetとTuningには触れない。/TempはSavedに対応するため、使い捨てのパッケージで実際の保存処理まで確かめられる。

namespace BoarUITextSyncTests
{
	using FRows = TArray<TArray<FString>>;

	const TCHAR* const UseMessage = TEXT("Tutorial/Test.Use/Message");
	const TCHAR* const UseHeader = TEXT("Tutorial/Test.Use/Header");
	const TCHAR* const HelloMessage = TEXT("Tutorial/Test.Hello/Message");
	const TCHAR* const FirstTitle = TEXT("Objective/GoToFirstStage/Title");
	const TCHAR* const FirstHint = TEXT("Objective/GoToFirstStage/Hint");
	const TCHAR* const StageName = TEXT("Stage/StageT/DisplayName");
	const TCHAR* const StageDescription = TEXT("Stage/StageT/Description");
	const TCHAR* const BoarName = TEXT("Boar/StageT_Boar_001/EncyclopediaName");
	const TCHAR* const SecondBoarName = TEXT("Boar/StageT_Boar_002/EncyclopediaName");
	const TCHAR* const GadgetName = TEXT("Gadget/GadgetT/DisplayName");

	/** 中止した操作が何も変えていないことを確かめるための記録。 */
	struct FSnapshot
	{
		/** 全FTextの文章・Namespace・Key・ローカライズ設定。 */
		TArray<FString> Texts;

		/** 全.uasset、CSV、Baseの内容。存在しなければ空。 */
		TArray<TArray<uint8>> Files;

		bool operator==(const FSnapshot& Other) const
		{
			if (Texts.Num() != Other.Texts.Num() || Files != Other.Files)
				return false;

			for (int32 Index = 0; Index < Texts.Num(); ++Index)
			{
				if (!Texts[Index].Equals(Other.Texts[Index], ESearchCase::CaseSensitive))
					return false;
			}

			return true;
		}
	};

	FString DescribeText(const FText& Text)
	{
		const FTextId Id = FTextInspector::GetTextId(Text);
		const FString* Source = FTextInspector::GetSourceString(Text);
		return FString::Printf(TEXT("%s|%s|%d|%s"), *Id.GetNamespace().ToString(), *Id.GetKey().ToString(), Text.IsCultureInvariant() ? 1 : 0, Source ? **Source : TEXT(""));
	}

	/** テストごとに独立したDataAsset 3つとフォルダーを用意し、終了時に消す。 */
	class FFixture
	{
	public:
		FFixture()
		{
			PackageRoot = TEXT("DataSyncTests/") + FGuid::NewGuid().ToString();
			Directory = FPaths::ProjectSavedDir() / PackageRoot;

			Catalog = NewAsset<UBoarTutorialCatalog>(UBoarTutorialCatalog::StaticClass(), TEXT("DA_TestCatalog"));
			AddTutorial(TEXT("Test.Use"), FText::AsCultureInvariant(TEXT("{Input}を押そう")));
			AddTutorial(TEXT("Test.Hello"), FText::AsLocalizable_Advanced(TEXT("TestNamespace"), TEXT("TestHelloKey"), TEXT("こんにちは")));
			FBoarObjectiveGuideText& Guide = Catalog->ObjectiveGuides.AddDefaulted_GetRef();
			Guide.Objective = EBoarObjectiveGuide::GoToFirstStage;
			Guide.Title = FText::AsCultureInvariant(TEXT("最初の目的"));
			Guide.Hint = FText::AsCultureInvariant(TEXT("ギアチップ {Current} / {Required}"));

			Stage = NewAsset<UStageConfig>(UStageConfig::StaticClass(), TEXT("DA_TestStage"));
			Stage->StageId = TEXT("StageT");
			Stage->DisplayName = FText::AsLocalizable_Advanced(TEXT(""), TEXT("TestStageKey"), TEXT("Stage T"));
			Stage->Description = FText::AsCultureInvariant(TEXT("説明"));
			AddBoar(TEXT("StageT_Boar_001"));

			// UGadgetDataAssetは他モジュールへ公開されていないため、Reflectionで作る。
			UClass* GadgetClass = FindObject<UClass>(nullptr, TEXT("/Script/REBoarGetch.GadgetDataAsset"));
			check(GadgetClass);
			Gadget = NewAsset<UObject>(GadgetClass, TEXT("DA_TestGadget"));
			FindFProperty<FNameProperty>(GadgetClass, TEXT("GadgetId"))->SetPropertyValue_InContainer(Gadget, TEXT("GadgetT"));

			Context.CsvPath = Directory / TEXT("Test.csv");
			Context.BasePath = Directory / TEXT("Base/Test.base.csv");
			Context.BackupDirectory = Directory / TEXT("Backup");
			ResetSave();
			SetAsset(GadgetName, FText::AsCultureInvariant(TEXT("テストギア")));
			SaveAll();
		}

		~FFixture()
		{
			for (UObject* Asset : Context.Assets)
			{
				ResetLoaders(Asset->GetPackage());
				Asset->GetPackage()->SetDirtyFlag(false);
				Asset->ClearFlags(RF_Public | RF_Standalone);
			}

			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		}

		template <typename AssetType>
		AssetType* NewAsset(UClass* Class, const TCHAR* Name)
		{
			UPackage* Package = CreatePackage(*(TEXT("/Temp/") + PackageRoot / Name));
			AssetType* Asset = NewObject<AssetType>(Package, Class, Name, RF_Public | RF_Standalone | RF_Transactional);
			KeepAlive.Emplace(Asset);
			Context.Assets.Add(Asset);
			return Asset;
		}

		void AddTutorial(const TCHAR* Id, const FText& Message)
		{
			FBoarTutorialDefinition& Definition = Catalog->Definitions.AddDefaulted_GetRef();
			Definition.TutorialId = Id;
			Definition.Message = Message;
		}

		void AddBoar(const TCHAR* Id)
		{
			Stage->BoarSpawnDefinitions.AddDefaulted_GetRef().BoarUniqueId = Id;
		}

		void ResetSave()
		{
			Context.SaveAsset = [this](UObject& Asset)
			{
				SavedNames.Add(Asset.GetName());
				return BoarTuningSync::SaveAssetPackage(Asset);
			};
		}

		void SaveAll() const
		{
			for (UObject* Asset : Context.Assets)
				BoarTuningSync::SaveAssetPackage(*Asset);
		}

		bool Export() { Report = {}; return BoarUITextSync::Export(Context, Report); }
		bool Import() { Report = {}; SavedNames.Reset(); return BoarUITextSync::Import(Context, Report); }
		bool Regenerate() { Report = {}; return BoarUITextSync::Regenerate(Context, Report); }

		FText GetAssetText(const TCHAR* Key) const
		{
			for (UObject* Asset : Context.Assets)
			{
				if (const FText* Text = BoarUITextAsset::ReadTexts(*Asset).Find(Key))
					return *Text;
			}

			return FText();
		}

		FString GetAsset(const TCHAR* Key) const { return GetAssetText(Key).ToString(); }

		void SetAsset(const TCHAR* Key, const FText& Text) const
		{
			for (UObject* Asset : Context.Assets)
				BoarUITextAsset::WriteTexts(*Asset, {{Key, Text}});
		}

		void EditAsset(const TCHAR* Key, const TCHAR* Text) const
		{
			SetAsset(Key, FText::AsCultureInvariant(Text));
			SaveAll();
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

		// 製品コードの書き出しを使わず、全セルを引用符で囲む別の表記で書く。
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

		static int32 FindRow(const FRows& Rows, const TCHAR* Key)
		{
			return Rows.IndexOfByPredicate([Key](const TArray<FString>& Row) { return Row[0] == Key; });
		}

		void SetCsv(const TCHAR* Key, const TCHAR* Text) const
		{
			EditRows([&](FRows& Rows) { Rows[FindRow(Rows, Key)][3] = Text; });
		}

		void RemoveCsvRow(const TCHAR* Key) const
		{
			EditRows([&](FRows& Rows) { Rows.RemoveAt(FindRow(Rows, Key)); });
		}

		static bool HasRow(const TCHAR* Key, const FString& Path) { return FindRow(ReadRows(Path), Key) != INDEX_NONE; }

		FString GetCsv(const TCHAR* Key, const FString& Path) const
		{
			const FRows Rows = ReadRows(Path);
			const int32 Index = FindRow(Rows, Key);
			return Index == INDEX_NONE ? TEXT("（行なし）") : BoarTuningCsv::NormalizeNewLines(Rows[Index][3]);
		}

		FSnapshot Capture() const
		{
			FSnapshot Snapshot;
			TArray<FString> Paths = {Context.CsvPath, Context.BasePath};

			for (UObject* Asset : Context.Assets)
			{
				Paths.Add(BoarTuningSync::GetAssetFilename(*Asset));

				for (const TPair<FString, FText>& Text : BoarUITextAsset::ReadTexts(*Asset))
					Snapshot.Texts.Add(Text.Key + TEXT("=") + DescribeText(Text.Value));
			}

			for (const FString& Path : Paths)
			{
				TArray<uint8>& Bytes = Snapshot.Files.AddDefaulted_GetRef();

				if (IFileManager::Get().FileExists(*Path))
					FFileHelper::LoadFileToArray(Bytes, *Path);
			}

			return Snapshot;
		}

		bool HasMessage(EBoarTuningSeverity Severity, const FString& Text) const
		{
			return Report.Messages.ContainsByPredicate([&](const FBoarTuningMessage& Message) { return Message.Severity == Severity && Message.Text.Contains(Text, ESearchCase::CaseSensitive); });
		}

		bool HasError(const FString& Text) const { return HasMessage(EBoarTuningSeverity::Error, Text); }

		FString JoinMessages() const
		{
			return FString::JoinBy(Report.Messages, TEXT(" | "), [](const FBoarTuningMessage& Message) { return Message.Text; });
		}

		/** テスト用フォルダーを指す同期の設定。Assetsはカタログ、ステージ、ガジェットの順。 */
		FBoarUITextSyncContext Context;

		/** チュートリアルと目的表示を持つDataAsset。 */
		UBoarTutorialCatalog* Catalog = nullptr;

		/** ステージ名と図鑑を持つDataAsset。 */
		UStageConfig* Stage = nullptr;

		/** ガジェットの説明を持つDataAsset。 */
		UObject* Gadget = nullptr;

		/** 直前の操作の報告。 */
		FBoarTuningReport Report;

		/** 直前のImportで保存したDataAssetの名前。 */
		TArray<FString> SavedNames;

		/** Saved配下のテスト専用フォルダー。 */
		FString Directory;

	private:
		/** テスト中のGCで消えないようにするための参照。 */
		TArray<TStrongObjectPtr<UObject>> KeepAlive;

		/** /TempとSavedに共通する、テスト専用フォルダーの相対パス。 */
		FString PackageRoot;
	};
}

using namespace BoarUITextSyncTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextNoChangeTest, "REBoarGetch.DataSync.Text.NoChange",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextNoChangeTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.EditAsset(StageDescription, TEXT("1行目\n2行目\n\n4行目"));
	TestTrue(TEXT("初回Export"), Fixture.Export());
	const FSnapshot Exported = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseは同じ内容"), Exported.Files[0].Num() > 3 && Exported.Files[0] == Exported.Files[1]);
	TestTrue(TEXT("BOM付き"), Exported.Files[0][0] == 0xEF && Exported.Files[0][1] == 0xBB && Exported.Files[0][2] == 0xBF);
	TestTrue(TEXT("無変更Import"), Fixture.Import());
	TestTrue(TEXT("変更は0件"), Fixture.HasMessage(EBoarTuningSeverity::Info, TEXT("反映する変更は0件")));
	TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Exported);
	TestTrue(TEXT("無変更Export"), Fixture.Export());
	TestTrue(TEXT("Exportを繰り返しても同じ"), Fixture.Capture() == Exported);

	// Excelの保存とGitの改行変換で、改行だけが変わった組み合わせ。
	FString Crlf;
	BoarTuningCsv::DecodeUtf8(Exported.Files[0], Crlf);
	const FString Lf = Crlf.Replace(TEXT("\r\n"), TEXT("\n"));
	// セル内だけLF、行末はCRLF（Excelの保存形式）。
	FString Mixed;
	bool bQuoted = false;

	for (const TCHAR Char : Lf)
	{
		bQuoted = Char == TEXT('"') ? !bQuoted : bQuoted;
		Mixed += Char == TEXT('\n') && !bQuoted ? TEXT("\r\n") : FString::Chr(Char);
	}

	TestFalse(TEXT("3つの表記は互いに違う"), Mixed.Equals(Crlf) || Mixed.Equals(Lf));

	for (const FString& CsvText : {Crlf, Lf, Mixed})
	{
		for (const FString& BaseText : {Crlf, Lf, Mixed})
		{
			for (const bool bImport : {true, false})
			{
				FFileHelper::SaveArrayToFile(BoarTuningCsv::EncodeUtf8(CsvText), *Fixture.Context.CsvPath);
				FFileHelper::SaveArrayToFile(BoarTuningCsv::EncodeUtf8(BaseText), *Fixture.Context.BasePath);
				TestTrue(TEXT("改行だけの違いで中止しない"), bImport ? Fixture.Import() : Fixture.Export());
				TestTrue(TEXT("文章もファイルも元どおり"), Fixture.Capture() == Exported);
				TestEqual(TEXT("DataAssetを保存しない"), Fixture.SavedNames.Num(), 0);
				TestEqual(TEXT("警告も出さない"), Fixture.Report.Count(EBoarTuningSeverity::Warning), 0);
			}
		}
	}

	// DataAsset側がCRLFで持っていても、変更とみなさない。
	Fixture.EditAsset(StageDescription, TEXT("1行目\r\n2行目\r\n\r\n4行目"));
	const FSnapshot AssetCrlf = Fixture.Capture();
	TestTrue(TEXT("DataAssetがCRLFでも変更0件"), Fixture.Import() && Fixture.Capture() == AssetCrlf);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextRowsTest, "REBoarGetch.DataSync.Text.AddedAndRemovedRows",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextRowsTest::RunTest(const FString& Parameters)
{
	// ImportとExportのどちらでも、DataAsset側の増減だけならCSVへ反映できる。
	for (const bool bImport : {true, false})
	{
		FFixture Fixture;
		auto Sync = [&Fixture, bImport]() { return bImport ? Fixture.Import() : Fixture.Export(); };
		Fixture.Export();

		Fixture.AddBoar(TEXT("StageT_Boar_002"));
		Fixture.EditAsset(SecondBoarName, TEXT("新しいイノシシ"));
		TestTrue(TEXT("DataAssetだけにある行"), Sync());
		TestEqual(TEXT("DataAssetの文章を維持"), Fixture.GetAsset(SecondBoarName), FString(TEXT("新しいイノシシ")));
		TestEqual(TEXT("CSVに追加"), Fixture.GetCsv(SecondBoarName, Fixture.Context.CsvPath), FString(TEXT("新しいイノシシ")));
		TestEqual(TEXT("Baseに追加"), Fixture.GetCsv(SecondBoarName, Fixture.Context.BasePath), FString(TEXT("新しいイノシシ")));

		Fixture.Stage->BoarSpawnDefinitions.RemoveAt(1);
		Fixture.SaveAll();
		TestTrue(TEXT("DataAssetから消えた行"), Sync());
		TestFalse(TEXT("CSVから削除"), Fixture.HasRow(SecondBoarName, Fixture.Context.CsvPath));
		TestFalse(TEXT("Baseから削除"), Fixture.HasRow(SecondBoarName, Fixture.Context.BasePath));
		TestTrue(TEXT("残りの行は維持"), Fixture.HasRow(BoarName, Fixture.Context.CsvPath));

		// DataAssetから消え、CSVは変更済み。
		Fixture.AddBoar(TEXT("StageT_Boar_002"));
		Fixture.EditAsset(SecondBoarName, TEXT("消える文章"));
		TestTrue(TEXT("準備"), Sync());
		Fixture.SetCsv(SecondBoarName, TEXT("CSVで直した文章"));
		Fixture.Stage->BoarSpawnDefinitions.RemoveAt(1);
		Fixture.SaveAll();
		FSnapshot Before = Fixture.Capture();
		TestFalse(TEXT("消えた行の変更で中止"), Sync());
		TestTrue(TEXT("Keyと文章を示す"), Fixture.HasError(SecondBoarName) && Fixture.HasError(TEXT("CSVで直した文章")));
		TestTrue(TEXT("Importでは衝突"), !bImport || Fixture.HasError(TEXT("衝突：")));
		TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);
		Fixture.RemoveCsvRow(SecondBoarName);
		TestTrue(TEXT("CSVの行を消せば解消"), Sync());

		// DataAssetとBaseにあり、CSVにない。
		Fixture.RemoveCsvRow(BoarName);
		Before = Fixture.Capture();
		TestFalse(TEXT("CSVの行の削除で中止"), Sync());
		TestTrue(TEXT("欠けたKeyを示す"), Fixture.HasError(FString::Printf(TEXT("キー「%s」がありません"), BoarName)));
		TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);
		TestTrue(TEXT("再生成で復旧"), Fixture.Regenerate());

		// CSVだけにある未知のKey。大文字小文字だけの違いも未知とする。
		for (const TCHAR* Unknown : {TEXT("Boar/Unknown/EncyclopediaName"), TEXT("stage/staget/displayname")})
		{
			Fixture.EditRows([Unknown](FRows& Rows) { Rows.Add({Unknown, TEXT(""), TEXT(""), TEXT("文章")}); });
			Before = Fixture.Capture();
			TestFalse(TEXT("未知のKeyで中止"), Sync());
			TestTrue(TEXT("未知のKeyを示す"), Fixture.HasError(Unknown));
			TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);
			TestTrue(TEXT("再生成で復旧"), Fixture.Regenerate());
		}

		// Baseになく、DataAssetとCSVにある（前回Baseだけ更新できなかった場合など）。
		Fixture.AddBoar(TEXT("StageT_Boar_002"));
		Fixture.EditAsset(SecondBoarName, TEXT("追加"));
		Fixture.EditRows([](FRows& Rows)
		{
			for (const TCHAR* Field : {TEXT("EncyclopediaName"), TEXT("EncyclopediaDescription"), TEXT("EncyclopediaTraits")})
				Rows.Add({FString(TEXT("Boar/StageT_Boar_002/")) + Field, TEXT(""), TEXT(""), FString(Field) == TEXT("EncyclopediaName") ? TEXT("追加") : TEXT("")});
		});
		TestTrue(TEXT("同じ文章なら続けられる"), Sync());
		TestTrue(TEXT("Baseにもそろう"), Fixture.HasRow(SecondBoarName, Fixture.Context.BasePath));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextRoundTripTest, "REBoarGetch.DataSync.Text.RoundTrip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextRoundTripTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;

	for (const TCHAR* Text : {TEXT("日本語、ＡＢＣ　全角空白"), TEXT("カンマ,と,カンマ"), TEXT("\"引用符\"と\"\"連続\"\""), TEXT("1行目\n2行目\n\n4行目"),
		TEXT("全部：\"a\",\n\"b\"\n終わり"), TEXT("⏎🐗絵文字"), TEXT("\"")})
	{
		Fixture.EditAsset(StageDescription, Text);
		TestTrue(TEXT("Export"), Fixture.Regenerate());
		TestEqual(TEXT("CSVの文章"), Fixture.GetCsv(StageDescription, Fixture.Context.CsvPath), FString(Text));
		const FSnapshot Before = Fixture.Capture();
		TestTrue(TEXT("変更なしで戻る"), Fixture.Import() && Fixture.Capture() == Before);

		// 逆向き：CSVで入力してDataAssetへ取り込む。
		Fixture.SetCsv(GadgetName, Text);
		TestTrue(TEXT("CSVから取り込む"), Fixture.Import());
		TestTrue(TEXT("DataAssetの文章が同じ"), Fixture.GetAsset(GadgetName).Equals(Text, ESearchCase::CaseSensitive));
		TestTrue(TEXT("変更のあるDataAssetだけ保存"), Fixture.SavedNames == TArray<FString>({TEXT("DA_TestGadget")}));
	}

	// 大文字小文字だけの変更も見落とさない。
	Fixture.SetCsv(StageName, TEXT("STAGE T"));
	TestTrue(TEXT("英字の大小だけの変更"), Fixture.Import());
	TestTrue(TEXT("反映される"), Fixture.GetAsset(StageName).Equals(TEXT("STAGE T"), ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextConflictTest, "REBoarGetch.DataSync.Text.Conflict",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextConflictTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.EditAsset(FirstTitle, TEXT("DAの文章"));
	Fixture.EditAsset(StageDescription, TEXT("DAの説明"));
	Fixture.SetCsv(FirstTitle, TEXT("CSVの文章"));
	Fixture.SetCsv(StageDescription, TEXT("CSVの説明"));
	// 衝突していない変更も、他に衝突があれば取り込まない。
	Fixture.SetCsv(GadgetName, TEXT("衝突していない変更"));

	const FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("衝突で中止"), Fixture.Import());
	TestTrue(TEXT("全DA / CSV / Baseが変わらない"), Fixture.Capture() == Before);
	TestEqual(TEXT("1件も保存しない"), Fixture.SavedNames.Num(), 0);
	TestEqual(TEXT("衝突をまとめて報告"), Fixture.Report.Count(EBoarTuningSeverity::Error), 2);
	TestTrue(*FString::Printf(TEXT("3つの文章を示す：%s"), *Fixture.JoinMessages()), Fixture.HasError(TEXT("Objective/GoToFirstStage/Title（Base=「最初の目的」、DataAsset=「DAの文章」、CSV=「CSVの文章」）")));
	TestFalse(TEXT("Exportも中止"), Fixture.Export());
	TestTrue(TEXT("Exportでも変わらない"), Fixture.Capture() == Before);

	Fixture.SetCsv(FirstTitle, TEXT("DAの文章"));
	Fixture.EditAsset(StageDescription, TEXT("CSVの説明"));
	TestTrue(TEXT("どちらかにそろえれば取り込める"), Fixture.Import());
	TestEqual(TEXT("残りの変更も反映"), Fixture.GetAsset(GadgetName), FString(TEXT("衝突していない変更")));
	const FSnapshot After = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseがそろう"), After.Files[0] == After.Files[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextInvalidInputTest, "REBoarGetch.DataSync.Text.InvalidInput",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextInvalidInputTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	const FRows Original = FFixture::ReadRows(Fixture.Context.CsvPath);

	auto CheckRejected = [&](const FString& Case, const FString& ExpectedText)
	{
		const FSnapshot Before = Fixture.Capture();
		TestFalse(*(Case + TEXT(" で中止")), Fixture.Import());
		TestTrue(*FString::Printf(TEXT("%s を説明する：%s"), *Case, *Fixture.JoinMessages()), Fixture.HasError(ExpectedText));
		TestEqual(*(Case + TEXT(" で1件も保存しない")), Fixture.SavedNames.Num(), 0);
		TestFalse(*(Case + TEXT(" ではExportも中止")), Fixture.Export());
		TestTrue(*(Case + TEXT(" で全DA / CSV / Baseが変わらない")), Fixture.Capture() == Before);
		FFixture::WriteRows(Fixture.Context.CsvPath, Original);
	};

	// 正しい変更を1件混ぜ、エラーがあれば一部だけ反映されることもないと確かめる。
	auto CheckRows = [&](const TCHAR* Case, const TCHAR* ExpectedText, TFunctionRef<void(FRows&)> Edit)
	{
		Fixture.SetCsv(GadgetName, TEXT("正しい変更"));
		Fixture.EditRows(Edit);
		CheckRejected(Case, ExpectedText);
	};

	CheckRows(TEXT("Keyの重複"), TEXT("が重複しています"), [](FRows& Rows) { Rows.Add(FRows::ElementType(Rows[1])); });
	CheckRows(TEXT("空のKey"), TEXT("Keyが空です"), [](FRows& Rows) { Rows.Add({TEXT(""), TEXT(""), TEXT(""), TEXT("文章")}); });
	CheckRows(TEXT("未知の列"), TEXT("未知の列「Extra」"), [](FRows& Rows) { for (TArray<FString>& Row : Rows) Row.Add(TEXT("Extra")); });
	CheckRows(TEXT("列の欠落"), TEXT("列「Placeholders」がありません"), [](FRows& Rows) { for (TArray<FString>& Row : Rows) Row.RemoveAt(2); });
	CheckRows(TEXT("セルの不足"), TEXT("セル数"), [](FRows& Rows) { Rows[1].Pop(); });

	/** 文章のエラー1件分。 */
	struct FTextCase
	{
		/** 対象のKey。 */
		const TCHAR* Key;

		/** CSVへ書く文章。 */
		const TCHAR* Text;

		/** 報告に含まれるべき理由。 */
		const TCHAR* Reason;
	};

	const FTextCase Cases[] = {
		{FirstTitle, TEXT(""), TEXT("文章が空")},
		{FirstTitle, TEXT(" 　\n"), TEXT("文章が空")},
		{UseMessage, TEXT("ボタンを押そう"), TEXT("DataAsset={Input}、CSV=なし")},
		{UseMessage, TEXT("{input}を押そう"), TEXT("CSV={input}")},
		{UseMessage, TEXT("{Input}と{Other}"), TEXT("CSV={Input} {Other}")},
		{FirstHint, TEXT("{Current}だけ"), TEXT("DataAsset={Current} {Required}、CSV={Current}")},
		{FirstTitle, TEXT("{Input}を足す"), TEXT("DataAsset=なし、CSV={Input}")},
		{UseMessage, TEXT("{Input}を{押そう"), TEXT("「{」が閉じられていません")},
		{UseMessage, TEXT("{Input}を}押そう"), TEXT("「}」に対応する")},
		{UseMessage, TEXT("{Input}を{}押そう"), TEXT("名前がありません")},
		{UseMessage, TEXT("{{Input}を押そう"), TEXT("「{」が閉じられていません")},
		{FirstTitle, TEXT("#NAME?"), TEXT("Excelのエラー値「#NAME?」")},
		{FirstTitle, TEXT("#REF!"), TEXT("Excelのエラー値")},
		{FirstTitle, TEXT("#VALUE!"), TEXT("Excelのエラー値")},
		{FirstTitle, TEXT("#DIV/0!"), TEXT("Excelのエラー値")},
		{FirstTitle, TEXT("#N/A"), TEXT("Excelのエラー値")},
		{FirstTitle, TEXT("########"), TEXT("Excelのエラー値")},
	};

	for (const FTextCase& Case : Cases)
	{
		Fixture.SetCsv(GadgetName, TEXT("正しい変更"));
		Fixture.SetCsv(Case.Key, Case.Text);
		TestFalse(TEXT("取り込まない"), Fixture.Import());
		TestTrue(TEXT("Keyを示す"), Fixture.HasError(Case.Key));
		CheckRejected(FString::Printf(TEXT("%s=「%s」"), Case.Key, Case.Text), Case.Reason);
	}

	// 複数のエラーは1回で報告する。
	Fixture.SetCsv(FirstTitle, TEXT("#NAME?"));
	Fixture.SetCsv(UseMessage, TEXT("ボタンを押そう"));
	Fixture.SetCsv(StageDescription, TEXT(""));
	Fixture.RemoveCsvRow(BoarName);
	Fixture.Import();
	TestEqual(*FString::Printf(TEXT("4件をまとめて報告：%s"), *Fixture.JoinMessages()), Fixture.Report.Count(EBoarTuningSeverity::Error), 4);

	FFileHelper::SaveArrayToFile(TArray<uint8>({0x4B, 0x65, 0x79, 0x93, 0xFA}), *Fixture.Context.CsvPath);
	CheckRejected(TEXT("不正なUTF-8"), TEXT("UTF-8として読めません"));

	// 書式として使わない項目では、波括弧の対応を問わない。
	Fixture.SetCsv(FirstTitle, TEXT("顔文字 :{"));
	TestTrue(TEXT("書式でない項目の波括弧"), Fixture.Import());

	// 空だった文章は、空のままでも入力してもよい。
	Fixture.SetCsv(UseHeader, TEXT("見出し"));
	TestTrue(TEXT("空だった項目への入力"), Fixture.Import());
	TestEqual(TEXT("反映される"), Fixture.GetAsset(UseHeader), FString(TEXT("見出し")));

	// DataAsset側の問題。CSVには触れない。
	auto CheckAssetRejected = [&](const TCHAR* Case, const TCHAR* ExpectedText)
	{
		Fixture.SaveAll();
		const FSnapshot Before = Fixture.Capture();
		TestFalse(*FString::Printf(TEXT("%s でImportを中止"), Case), Fixture.Import());
		TestTrue(*FString::Printf(TEXT("%s を説明する：%s"), Case, *Fixture.JoinMessages()), Fixture.HasError(ExpectedText));
		TestFalse(*FString::Printf(TEXT("%s でExportを中止"), Case), Fixture.Export());
		TestFalse(*FString::Printf(TEXT("%s で再生成を中止"), Case), Fixture.Regenerate());
		TestTrue(*FString::Printf(TEXT("%s で何も変わらない"), Case), Fixture.Capture() == Before);
	};

	Fixture.Catalog->Definitions[1].TutorialId = TEXT("Test.Use");
	CheckAssetRejected(TEXT("重複したID"), TEXT("IDが重複しています"));
	Fixture.Catalog->Definitions[1].TutorialId = NAME_None;
	CheckAssetRejected(TEXT("空のID"), TEXT("「TutorialId」が空です"));
	Fixture.Catalog->Definitions[1].TutorialId = TEXT("Test.Hello");
	Fixture.Catalog->ObjectiveGuides[0].Objective = EBoarObjectiveGuide::None;
	CheckAssetRejected(TEXT("段階がNone"), TEXT("「Objective」が空です"));
	Fixture.Catalog->ObjectiveGuides[0].Objective = EBoarObjectiveGuide::GoToFirstStage;

	const FName TableId(TEXT("BoarUITextSyncTestTable"));
	FStringTableRegistry::Get().Internal_NewLocTable(TableId, TEXT("BoarUITextSyncTest"));
	FStringTableRegistry::Get().Internal_SetLocTableEntry(TableId, TEXT("Entry"), TEXT("表の文章"));
	Fixture.Catalog->Definitions[1].Message = FText::FromStringTable(TableId, TEXT("Entry"));
	CheckAssetRejected(TEXT("String Table参照"), TEXT("String Tableを参照している"));
	TestTrue(TEXT("参照を維持"), Fixture.Catalog->Definitions[1].Message.IsFromStringTable());
	Fixture.Catalog->Definitions[1].Message = FText::GetEmpty();
	FStringTableRegistry::Get().UnregisterStringTable(TableId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextRecoveryTest, "REBoarGetch.DataSync.Text.Recovery",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextRecoveryTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();

	// 3つのDataAssetをすべて変え、2つ目の保存だけを失敗させる。
	Fixture.SetCsv(HelloMessage, TEXT("変更1"));
	Fixture.SetCsv(StageName, TEXT("変更2"));
	Fixture.SetCsv(BoarName, TEXT("変更2の空欄"));
	Fixture.SetCsv(GadgetName, TEXT("変更3"));
	const FSnapshot Before = Fixture.Capture();
	const FString StageBefore = DescribeText(Fixture.GetAssetText(StageName));
	Fixture.Context.SaveAsset = [&Fixture](UObject& Asset) { return &Asset != Fixture.Stage && BoarTuningSync::SaveAssetPackage(Asset); };
	TestFalse(TEXT("2つ目の保存の失敗で中止"), Fixture.Import());
	const FSnapshot Failed = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseは変わらない"), Failed.Files[0] == Before.Files[0] && Failed.Files[1] == Before.Files[1]);
	TestFalse(TEXT("1つ目は保存済み"), Failed.Files[2] == Before.Files[2]);
	TestTrue(TEXT("2つ目と3つ目のファイルは変わらない"), Failed.Files[3] == Before.Files[3] && Failed.Files[4] == Before.Files[4]);
	TestEqual(TEXT("1つ目の文章"), Fixture.GetAsset(HelloMessage), FString(TEXT("変更1")));
	TestEqual(TEXT("2つ目はメモリ上も元どおり"), DescribeText(Fixture.GetAssetText(StageName)), StageBefore);
	TestTrue(TEXT("空だった文章は空へ戻る"), Fixture.GetAssetText(BoarName).IsEmpty());
	TestEqual(TEXT("3つ目には触れない"), Fixture.GetAsset(GadgetName), FString(TEXT("テストギア")));

	for (const UObject* Asset : Fixture.Context.Assets)
		TestFalse(TEXT("未保存の変更が残らない"), Asset->GetPackage()->IsDirty());

	TestTrue(TEXT("失敗したDataAssetを示す"), Fixture.HasError(TEXT("DA_TestStage を保存できません")));
	TestTrue(TEXT("保存済みのDataAssetを示す"), Fixture.HasMessage(EBoarTuningSeverity::Info, TEXT("保存済みのDataAsset：DA_TestCatalog。")));

	Fixture.ResetSave();
	TestTrue(TEXT("再実行で復旧"), Fixture.Import());
	TestTrue(TEXT("残りの2つだけを保存"), Fixture.SavedNames == TArray<FString>({TEXT("DA_TestStage"), TEXT("DA_TestGadget")}));
	TestEqual(TEXT("2つ目に反映"), Fixture.GetAsset(StageName), FString(TEXT("変更2")));
	TestEqual(TEXT("3つ目に反映"), Fixture.GetAsset(GadgetName), FString(TEXT("変更3")));
	const FSnapshot Recovered = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseがそろう"), Recovered.Files[0] == Recovered.Files[1]);

	// 全DataAssetの保存後に、CSVまたはBaseだけがロックされた場合。
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	int32 Next = 0;

	for (const FString& Path : {Fixture.Context.CsvPath, Fixture.Context.BasePath})
	{
		const FString Expected = FString::Printf(TEXT("ロック中の変更%d"), ++Next);
		Fixture.SetCsv(GadgetName, *Expected);
		TUniquePtr<IFileHandle> Lock;
		Fixture.Context.SaveAsset = [&](UObject& Asset)
		{
			Lock.Reset(PlatformFile.OpenWrite(*Path, true, true));
			return BoarTuningSync::SaveAssetPackage(Asset);
		};
		TestFalse(TEXT("更新できなければ失敗を返す"), Fixture.Import());
		TestEqual(TEXT("DataAssetは保存済み"), Fixture.GetAsset(GadgetName), Expected);
		Lock.Reset();
		Fixture.ResetSave();
		TestTrue(TEXT("再実行で復旧"), Fixture.Import());
		TestEqual(TEXT("DataAssetを保存し直さない"), Fixture.SavedNames.Num(), 0);
		TestEqual(TEXT("Baseにそろう"), Fixture.GetCsv(GadgetName, Fixture.Context.BasePath), Expected);
		TestEqual(TEXT("CSVにそろう"), Fixture.GetCsv(GadgetName, Fixture.Context.CsvPath), Expected);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextIdentityTest, "REBoarGetch.DataSync.Text.LocalizationIdentity",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextIdentityTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	// Editorで入力した文章が持つ、パッケージのNamespace付きの形。
	const FString PackageNamespace = TextNamespaceUtil::BuildFullNamespace(TEXT(""), TextNamespaceUtil::EnsurePackageNamespace(Fixture.Stage), true);
	Fixture.SetAsset(StageDescription, FText::AsLocalizable_Advanced(PackageNamespace, TEXT("TestDescriptionKey"), TEXT("説明"), TEXT("翻訳者へのメモ")));
	Fixture.SaveAll();
	Fixture.Export();

	const TCHAR* const NewText = TEXT("新しい文章\n2行目");
	const TCHAR* const Keys[] = {HelloMessage, StageName, StageDescription, UseHeader, FirstTitle};
	TMap<FString, FText> Before;

	for (const TCHAR* Key : Keys)
	{
		Before.Add(Key, Fixture.GetAssetText(Key));
		Fixture.SetCsv(Key, NewText);
	}

	TestTrue(TEXT("Import"), Fixture.Import());

	// 保存したファイルを別の名前で読み直し、メモリ上だけの結果でないことを確かめる。
	TMap<FString, FText> Reloaded;

	for (UObject* Asset : {static_cast<UObject*>(Fixture.Catalog), static_cast<UObject*>(Fixture.Stage)})
	{
		const FString Copy = Fixture.Directory / Asset->GetName() + TEXT("_Copy.uasset");
		IFileManager::Get().Copy(*Copy, *BoarTuningSync::GetAssetFilename(*Asset));
		UPackage* Package = LoadPackage(nullptr, *Copy, LOAD_None);
		UObject* Loaded = Package ? FindObject<UObject>(Package, *Asset->GetName()) : nullptr;

		if (TestNotNull(TEXT("読み直せる"), Loaded))
			Reloaded.Append(BoarUITextAsset::ReadTexts(*Loaded));

		if (Package)
			ResetLoaders(Package);
	}

	for (const TCHAR* Key : Keys)
	{
		const FText Memory = Fixture.GetAssetText(Key);
		const FText Disk = Reloaded.FindRef(Key);
		const FString* Source = FTextInspector::GetSourceString(Disk);
		TestTrue(*FString::Printf(TEXT("%s：再読み込み後の文章"), Key), Source && Source->Equals(NewText, ESearchCase::CaseSensitive));
		TestEqual(*FString::Printf(TEXT("%s：保存の前後で同じ"), Key), DescribeText(Disk), DescribeText(Memory));
	}

	for (const TCHAR* Key : {HelloMessage, StageName, StageDescription})
	{
		const FTextId Old = FTextInspector::GetTextId(Before[Key]);
		const FTextId New = FTextInspector::GetTextId(Reloaded.FindRef(Key));
		TestEqual(*FString::Printf(TEXT("%s：Namespace"), Key), New.GetNamespace().ToString(), Old.GetNamespace().ToString());
		TestEqual(*FString::Printf(TEXT("%s：Key"), Key), New.GetKey().ToString(), Old.GetKey().ToString());
		TestTrue(*FString::Printf(TEXT("%s：ローカライズ可能"), Key), Reloaded.FindRef(Key).ShouldGatherForLocalization());
	}

	TestEqual(TEXT("翻訳者へのメモを維持"), Reloaded.FindRef(StageDescription).GetDevNotes(), FString(TEXT("翻訳者へのメモ")));

	const FText Created = Reloaded.FindRef(UseHeader);
	TestTrue(TEXT("空だった文章はローカライズ可能になる"), Created.ShouldGatherForLocalization() && !Created.IsCultureInvariant());
	TestFalse(TEXT("空だった文章にKeyが付く"), FTextInspector::GetTextId(Created).GetKey().IsEmpty());
	TestEqual(TEXT("Editorでの入力と同じパッケージのNamespace"), TextNamespaceUtil::ExtractPackageNamespace(FTextInspector::GetTextId(Created).GetNamespace().ToString()),
		TextNamespaceUtil::GetPackageNamespace(Fixture.Catalog));
	TestTrue(TEXT("ローカライズしない設定を維持"), Reloaded.FindRef(FirstTitle).IsCultureInvariant());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextReorderTest, "REBoarGetch.DataSync.Text.Reorder",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextReorderTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.AddBoar(TEXT("StageT_Boar_002"));
	Fixture.SetAsset(BoarName, FText::AsCultureInvariant(TEXT("1体目")));
	Fixture.SetAsset(SecondBoarName, FText::AsCultureInvariant(TEXT("2体目")));
	Fixture.SaveAll();
	Fixture.Export();
	const FSnapshot Exported = Fixture.Capture();

	Fixture.Catalog->Definitions.Swap(0, 1);
	Fixture.Stage->BoarSpawnDefinitions.Swap(0, 1);
	Fixture.SaveAll();
	TestTrue(TEXT("並べ替えだけのExport"), Fixture.Export());
	const FSnapshot Reordered = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseに差分が出ない"), Reordered.Files[0] == Exported.Files[0] && Reordered.Files[1] == Exported.Files[1]);

	// CSVの行も逆順にして、並びに頼っていないことを確かめる。
	Fixture.SetCsv(HelloMessage, TEXT("こんばんは"));
	Fixture.SetCsv(SecondBoarName, TEXT("2体目を変更"));
	Fixture.EditRows([](FRows& Rows)
	{
		for (int32 Low = 1, High = Rows.Num() - 1; Low < High; ++Low, --High)
			Rows.Swap(Low, High);
	});
	TestTrue(TEXT("Import"), Fixture.Import());
	const FBoarTutorialDefinition* Hello = Fixture.Catalog->FindDefinition(TEXT("Test.Hello"));
	const FBoarTutorialDefinition* Use = Fixture.Catalog->FindDefinition(TEXT("Test.Use"));
	TestTrue(TEXT("変更した行のIDに入る"), Hello && Hello->Message.ToString() == TEXT("こんばんは"));
	TestTrue(TEXT("他のIDは変わらない"), Use && Use->Message.ToString() == TEXT("{Input}を押そう"));

	for (const FBoarSpawnDefinition& Boar : Fixture.Stage->BoarSpawnDefinitions)
		TestEqual(*Boar.BoarUniqueId.ToString(), Boar.EncyclopediaName.ToString(), FString(Boar.BoarUniqueId == TEXT("StageT_Boar_002") ? TEXT("2体目を変更") : TEXT("1体目")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextPreconditionTest, "REBoarGetch.DataSync.Text.Precondition",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextPreconditionTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetCsv(HelloMessage, TEXT("変更"));
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	TArray<FString> Paths = {Fixture.Context.CsvPath, Fixture.Context.BasePath};

	// 変更のないDataAssetも含め、1つでも書き込めなければ始めない。
	for (const UObject* Asset : Fixture.Context.Assets)
		Paths.Add(BoarTuningSync::GetAssetFilename(*Asset));

	for (const FString& Path : Paths)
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

	// 変更の一覧を示し、断られたら何もしない。
	const FSnapshot Before = Fixture.Capture();
	TArray<FString> Shown;
	Fixture.Context.ConfirmChanges = [&Shown](const TArray<FString>& Changes) { Shown = Changes; return false; };
	TestFalse(TEXT("確認で断れば中止"), Fixture.Import());
	TestTrue(TEXT("変更前後の文章を示す"), Shown.Num() == 1 && Shown[0].Contains(HelloMessage) && Shown[0].Contains(TEXT("「こんにちは」 → 「変更」")));
	TestTrue(TEXT("ログにも一覧を残す"), Fixture.HasMessage(EBoarTuningSeverity::Info, TEXT("「こんにちは」 → 「変更」")));
	TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);

	// 確認中にCSVが変わったら、その変更を消さないよう中止する。
	Fixture.Context.ConfirmChanges = [&Fixture](const TArray<FString>&) { Fixture.SetCsv(GadgetName, TEXT("確認中の変更")); return true; };
	TestFalse(TEXT("確認中の変更で中止"), Fixture.Import());
	TestTrue(TEXT("理由を示す"), Fixture.HasError(TEXT("確認中に変更されました")));
	TestEqual(TEXT("確認中の変更を残す"), Fixture.GetCsv(GadgetName, Fixture.Context.CsvPath), FString(TEXT("確認中の変更")));
	TestEqual(TEXT("保存しない"), Fixture.SavedNames.Num(), 0);
	Fixture.Context.ConfirmChanges = [](const TArray<FString>&) { return true; };
	TestTrue(TEXT("了承すれば反映"), Fixture.Import());
	int32 NumConfirms = 0;
	Fixture.Context.ConfirmChanges = [&NumConfirms](const TArray<FString>&) { ++NumConfirms; return true; };
	TestTrue(TEXT("変更がなければ確認しない"), Fixture.Import() && NumConfirms == 0);

	// 警告だけなら止めない。
	Fixture.SetCsv(HelloMessage, TEXT("変更 "));
	Fixture.EditRows([](FRows& Rows) { Rows[1][1] = TEXT("書き換え"); });
	TestTrue(TEXT("警告だけなら取り込む"), Fixture.Import());
	TestTrue(TEXT("前後の空白を警告"), Fixture.HasMessage(EBoarTuningSeverity::Warning, TEXT("前後の空白")));
	TestTrue(TEXT("参考列の書き換えを警告"), Fixture.HasMessage(EBoarTuningSeverity::Warning, TEXT("Location / Placeholdersは参考列")));
	TestFalse(TEXT("参考列は元に戻る"), FFixture::ReadRows(Fixture.Context.CsvPath)[1][1] == TEXT("書き換え"));

	Fixture.SetAsset(FirstTitle, FText::AsCultureInvariant(TEXT("未保存")));
	Fixture.Catalog->MarkPackageDirty();
	const FSnapshot Dirty = Fixture.Capture();
	TestFalse(TEXT("未保存の変更があればImportを中止"), Fixture.Import());
	TestTrue(TEXT("未保存のDataAssetを示す"), Fixture.HasError(TEXT("DA_TestCatalog に未保存の変更")));
	TestFalse(TEXT("未保存の変更があればExportを中止"), Fixture.Export());
	TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Dirty);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextExcelTest, "REBoarGetch.DataSync.Text.ExcelConversion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextExcelTest::RunTest(const FString& Parameters)
{
	using namespace BoarUITextValidation;

	for (const TCHAR* Text : {TEXT("=A1"), TEXT("+1"), TEXT("-攻撃"), TEXT("@名前"), TEXT("123"), TEXT("1,200"), TEXT("0.5"), TEXT(".5"), TEXT("50%"), TEXT("1e5"), TEXT("１２"),
		TEXT("¥100"), TEXT("1/2"), TEXT("3-4"), TEXT("2026/12/25"), TEXT("12:30"), TEXT("12月25日"), TEXT("Jan 5"), TEXT("5-Jan"), TEXT("TRUE"), TEXT("false"), TEXT(" 12 ")})
		TestTrue(*FString::Printf(TEXT("「%s」は変換のおそれあり"), Text), MayBeConvertedByExcel(Text));

	for (const TCHAR* Text : {TEXT(""), TEXT("Stage 1"), TEXT("3体を捕獲しよう"), TEXT("「解放」タブ"), TEXT("真偽 TRUE"), TEXT("May the net be with you"), TEXT("1匹目")})
		TestFalse(*FString::Printf(TEXT("「%s」は変換されない"), Text), MayBeConvertedByExcel(Text));

	for (const TCHAR* Text : {TEXT("#1 ボア"), TEXT("#NAME? とは"), TEXT("#")})
		TestFalse(*FString::Printf(TEXT("「%s」はエラー値ではない"), Text), IsExcelError(Text));

	FString Reason;
	TestTrue(TEXT("エスケープした波括弧"), IsValidFormat(TEXT("`{文字`} {Input}"), Reason));
	TestTrue(TEXT("複数形の指定"), IsValidFormat(TEXT("{Count}|plural(one=匹,other=匹)"), Reason));
	TestEqual(TEXT("重複を除いて並べる"), DescribePlaceholders(TEXT("{B} {A} {B}"), true), FString(TEXT("{A} {B}")));
	TestEqual(TEXT("書式でない項目"), DescribePlaceholders(TEXT("{B} {A} {日本語}"), false), FString(TEXT("{A} {B}")));

	FFixture Fixture;
	Fixture.EditAsset(FirstTitle, TEXT("1/2"));
	TestTrue(TEXT("警告だけなら書き出す"), Fixture.Export());
	TestTrue(TEXT("Export時に警告"), Fixture.HasMessage(EBoarTuningSeverity::Warning, FirstTitle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextRegenerateTest, "REBoarGetch.DataSync.Text.Regenerate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextRegenerateTest::RunTest(const FString& Parameters)
{
	FFixture Fixture;
	Fixture.Export();
	Fixture.SetCsv(HelloMessage, TEXT("捨てる変更"));
	FSnapshot Before = Fixture.Capture();
	TestFalse(TEXT("未取り込みの変更があればExportを中止"), Fixture.Export());
	TestTrue(TEXT("差分を示す"), Fixture.HasError(TEXT("CSV=「捨てる変更」")));
	TestTrue(TEXT("CSVを上書きしない"), Fixture.Capture() == Before);

	TestTrue(TEXT("破棄して再生成"), Fixture.Regenerate());
	const FSnapshot After = Fixture.Capture();
	TestTrue(TEXT("CSVとBaseがそろう"), After.Files[0] == After.Files[1]);
	TestTrue(TEXT("DataAssetは変えない"), After.Files[2] == Before.Files[2] && After.Files[3] == Before.Files[3] && After.Files[4] == Before.Files[4]);
	TArray<FString> Backups;
	IFileManager::Get().FindFilesRecursive(Backups, *Fixture.Context.BackupDirectory, TEXT("Test.csv"), true, false);
	TArray<uint8> Backup;
	TestTrue(TEXT("旧CSVを退避"), Backups.Num() == 1 && FFileHelper::LoadFileToArray(Backup, *Backups[0]) && Backup == Before.Files[0]);

	IFileManager::Get().Delete(*Fixture.Context.BasePath);
	Before = Fixture.Capture();
	TestFalse(TEXT("BaseがなければExportを中止"), Fixture.Export());
	TestFalse(TEXT("BaseがなければImportを中止"), Fixture.Import());
	TestTrue(TEXT("何も変わらない"), Fixture.Capture() == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarUITextAssetListTest, "REBoarGetch.DataSync.Text.AssetList",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarUITextAssetListTest::RunTest(const FString& Parameters)
{
	// 本物のDataAssetは読むだけで、変更も保存もしない。
	const TArray<FString> Candidates = BoarUITextAsset::FindCandidateAssetPaths();
	FBoarTuningReport Report;
	BoarUITextAsset::WarnUnlistedAssets(Candidates, Report);
	TestEqual(TEXT("登録漏れがない"), Report.Messages.Num(), 0);
	TArray<UObject*> Assets;

	for (const TCHAR* Path : BoarUITextAsset::GetSyncedAssetPaths())
	{
		TestTrue(*FString::Printf(TEXT("%s が見つかる"), Path), Candidates.Contains(Path));

		if (UObject* Asset = LoadObject<UObject>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPaths::GetBaseFilename(Path))))
			Assets.Add(Asset);
	}

	for (const TCHAR* Path : BoarUITextAsset::GetExcludedAssetPaths())
		TestTrue(*FString::Printf(TEXT("対象外の %s が見つかる"), Path), Candidates.Contains(Path));

	const FBoarUITextTable Table = BoarUITextAsset::Read(Assets, Report);
	TestFalse(TEXT("IDと文章に問題がない"), Report.HasErrors());

	for (const TCHAR* Prefix : {TEXT("Tutorial/"), TEXT("Objective/"), TEXT("Stage/"), TEXT("Boar/"), TEXT("Gadget/")})
		TestTrue(*FString::Printf(TEXT("%s の行がある"), Prefix), Table.ContainsByPredicate([Prefix](const FBoarUITextRow& Row) { return Row.Key.StartsWith(Prefix); }));

	BoarUITextAsset::WarnUnlistedAssets({TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_NewStage")}, Report);
	TestTrue(TEXT("一覧にないDataAssetを警告"), Report.Count(EBoarTuningSeverity::Warning) == 1 && Report.Messages.Last().Text.Contains(TEXT("DA_NewStage")));
	return true;
}
#endif
