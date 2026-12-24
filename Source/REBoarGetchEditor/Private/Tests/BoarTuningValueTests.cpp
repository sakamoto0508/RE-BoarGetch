#if WITH_DEV_AUTOMATION_TESTS
#include "Boar/BoarDataAsset.h"
#include "DataSync/BoarTuningAsset.h"
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarTuningMerge.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"

// ファイルもEditorの状態も使わない、値・CSV・比較の単位のテスト。

namespace BoarTuningValueTests
{
	FBoarTuningValue Number(float Value)
	{
		return FBoarTuningValue::MakeNumber(Value);
	}

	TOptional<FBoarTuningValue> Parse(EBoarTuningType Type, const TCHAR* Text)
	{
		FString Unused;
		return BoarTuningCsv::ParseValue(Type, Text, Unused);
	}

	/** 説明に特殊文字を含む、1項目×2種別の定義を作る。 */
	FBoarTuningSchema MakeSchema(const FString& Description)
	{
		FBoarTuningSchema Schema;
		FBoarTuningItem& Item = Schema.Items.AddDefaulted_GetRef();
		Item.Key = TEXT("Speed");
		Item.Description = Description;
		Item.Min = 0.0f;
		Schema.Archetypes = {TEXT("A"), TEXT("B")};
		return Schema;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningMergeTest, "REBoarGetch.DataSync.Merge.AllPatterns",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningMergeTest::RunTest(const FString& Parameters)
{
	using namespace BoarTuningValueTests;
	using BoarTuningMerge::Compare;

	// 引数の順はBase, DataAsset, CSV。
	TestTrue(TEXT("変更なし"), Compare(Number(1), Number(1), Number(1)) == EBoarTuningMerge::Unchanged);
	TestTrue(TEXT("CSVだけ変更"), Compare(Number(1), Number(1), Number(2)) == EBoarTuningMerge::TakeCsv);
	TestTrue(TEXT("DAだけ変更"), Compare(Number(1), Number(2), Number(1)) == EBoarTuningMerge::KeepAsset);
	TestTrue(TEXT("両方が同じ値"), Compare(Number(1), Number(2), Number(2)) == EBoarTuningMerge::SameChange);
	TestTrue(TEXT("両方が別の値"), Compare(Number(1), Number(2), Number(3)) == EBoarTuningMerge::Conflict);

	const FBoarTuningValue True = FBoarTuningValue::MakeFlag(true);
	const FBoarTuningValue False = FBoarTuningValue::MakeFlag(false);
	TestTrue(TEXT("真偽値：変更なし"), Compare(True, True, True) == EBoarTuningMerge::Unchanged);
	TestTrue(TEXT("真偽値：CSVだけ変更"), Compare(False, False, True) == EBoarTuningMerge::TakeCsv);
	TestTrue(TEXT("真偽値：DAだけ変更"), Compare(False, True, False) == EBoarTuningMerge::KeepAsset);
	TestTrue(TEXT("真偽値：両方が同じ値"), Compare(False, True, True) == EBoarTuningMerge::SameChange);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningValueRoundTripTest, "REBoarGetch.DataSync.Value.RoundTrip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningValueRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace BoarTuningValueTests;

	for (const float Value : {0.0f, 0.1f, 0.3f, 1.0f / 3.0f, 0.35f, 1200.0f, 16777216.0f, -2.5f, FLT_MIN, FLT_MAX, FLT_EPSILON})
	{
		const FString Text = BoarTuningCsv::FormatValue(Number(Value));
		const TOptional<FBoarTuningValue> Parsed = Parse(EBoarTuningType::Number, *Text);
		TestTrue(*FString::Printf(TEXT("%s は読み戻すと同じ値"), *Text), Parsed.IsSet() && Parsed->Number == Value);
	}

	TestEqual(TEXT("余計な桁を出さない"), BoarTuningCsv::FormatValue(Number(0.3f)), FString(TEXT("0.3")));
	TestEqual(TEXT("整数は小数点なし"), BoarTuningCsv::FormatValue(Number(1200.0f)), FString(TEXT("1200")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningValueParseTest, "REBoarGetch.DataSync.Value.Parse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningValueParseTest::RunTest(const FString& Parameters)
{
	using namespace BoarTuningValueTests;

	TestTrue(TEXT("0.30と0.3は同じ"), Parse(EBoarTuningType::Number, TEXT("0.30")) == Parse(EBoarTuningType::Number, TEXT("0.3")));
	TestTrue(TEXT("指数表記も読める"), Parse(EBoarTuningType::Number, TEXT("1.2E+03")) == TOptional<FBoarTuningValue>(Number(1200.0f)));
	TestTrue(TEXT("TRUEとtrueは同じ"), Parse(EBoarTuningType::Flag, TEXT("TRUE")) == Parse(EBoarTuningType::Flag, TEXT("true")));
	TestTrue(TEXT("FALSEを読める"), Parse(EBoarTuningType::Flag, TEXT("FALSE")) == TOptional<FBoarTuningValue>(FBoarTuningValue::MakeFlag(false)));

	for (const TCHAR* Text : {TEXT(""), TEXT("  "), TEXT("abc"), TEXT("12abc"), TEXT("12 "), TEXT("1,200"), TEXT("0x10"), TEXT("1.2.3"),
		TEXT("nan"), TEXT("NaN"), TEXT("inf"), TEXT("-Infinity"), TEXT("1e99"), TEXT("１２")})
		TestFalse(*FString::Printf(TEXT("数値として「%s」を拒否"), Text), Parse(EBoarTuningType::Number, Text).IsSet());

	for (const TCHAR* Text : {TEXT(""), TEXT("1"), TEXT("yes"), TEXT("TRUEx")})
		TestFalse(*FString::Printf(TEXT("真偽値として「%s」を拒否"), Text), Parse(EBoarTuningType::Flag, Text).IsSet());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningCsvDescriptionTest, "REBoarGetch.DataSync.Csv.Description",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningCsvDescriptionTest::RunTest(const FString& Parameters)
{
	using namespace BoarTuningValueTests;

	const FBoarTuningSchema Schema = MakeSchema(TEXT("日本語、カンマ, 引用符\"強調\"と\n改行"));
	FBoarTuningTable Table;
	Table.Cells = {Number(1.5f), Number(2.0f)};
	TArray<uint8> Bytes = BoarTuningCsv::Write(Schema, Table);
	TestTrue(TEXT("BOM付きで書く"), Bytes.Num() > 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF);

	for (const bool bWithBom : {true, false})
	{
		if (!bWithBom)
			Bytes.RemoveAt(0, 3);

		FString Text;
		FBoarTuningReport Report;
		TestTrue(TEXT("UTF-8として読める"), BoarTuningCsv::DecodeUtf8(Bytes, Text));
		TestFalse(TEXT("LFだけの改行を含まない"), Text.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));
		const FBoarTuningTable Read = BoarTuningCsv::Read(Schema, Text, TEXT("test.csv"), Report);
		TestFalse(TEXT("エラーなし"), Report.HasErrors());
		TestTrue(TEXT("値が同じ"), Read.Cells == Table.Cells);
		TestEqual(TEXT("説明が同じ"), Read.References[0].Description.Replace(TEXT("\r\n"), TEXT("\n")), Schema.Items[0].Description);

		BoarTuningCsv::WarnEditedReferences(Schema, Read, Read, Report);
		TestEqual(TEXT("書き換えていなければ警告しない"), Report.Messages.Num(), 0);

		FBoarTuningTable Edited = Read;
		Edited.References[0].Description = TEXT("書き換え");
		BoarTuningCsv::WarnEditedReferences(Schema, Edited, Read, Report);
		TestEqual(TEXT("書き換えたら警告する"), Report.Count(EBoarTuningSeverity::Warning), 1);
	}

	FString Unused;
	TestFalse(TEXT("Shift-JISを拒否"), BoarTuningCsv::DecodeUtf8({0x4B, 0x65, 0x79, 0x93, 0xFA, 0x96, 0x7B}, Unused));
	TestFalse(TEXT("途中で切れたUTF-8を拒否"), BoarTuningCsv::DecodeUtf8({0xE6, 0x97}, Unused));
	TestFalse(TEXT("NUL文字を拒否"), BoarTuningCsv::DecodeUtf8({'K', 0, 'e'}, Unused));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningAssetSchemaTest, "REBoarGetch.DataSync.Asset.Schema",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningAssetSchemaTest::RunTest(const FString& Parameters)
{
	FBoarTuningReport Report;
	const FBoarTuningSchema Schema = BoarTuningAsset::BuildSchema(BoarTuningAsset::GetSyncedKeys(), Report);
	TestFalse(TEXT("許可リストをすべて解決できる"), Report.HasErrors());
	TestEqual(TEXT("15項目"), Schema.Items.Num(), 15);
	TestTrue(TEXT("種別の列順"), Schema.Archetypes == TArray<FString>({TEXT("Normal"), TEXT("PlayerAttacker"), TEXT("EscapeSpecialist"), TEXT("CageBreaker")}));

	for (const FBoarTuningItem& Item : Schema.Items)
		TestFalse(*FString::Printf(TEXT("%s に説明がある"), *Item.Key), Item.Description.IsEmpty());

	const FBoarTuningItem* Angle = Schema.Items.FindByPredicate([](const FBoarTuningItem& Item) { return Item.Key == TEXT("SightAngleDegrees"); });
	TestTrue(TEXT("範囲をメタデータから読む"), Angle && Angle->Min == TOptional<float>(0.0f) && Angle->Max == TOptional<float>(360.0f));

	// 名前を解決できない項目と、未対応の型（Object参照と構造体）。
	for (const TCHAR* Key : {TEXT("NoSuchProperty"), TEXT("AttackTelegraphAnimation"), TEXT("EscapeTurn")})
	{
		FBoarTuningReport Invalid;
		BoarTuningAsset::BuildSchema(MakeArrayView(&Key, 1), Invalid);
		TestTrue(*FString::Printf(TEXT("%s はエラー"), Key), Invalid.HasErrors() && Invalid.Messages[0].Text.Contains(Key));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTuningAssetValidationTest, "REBoarGetch.DataSync.Asset.DataValidation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTuningAssetValidationTest::RunTest(const FString& Parameters)
{
	UBoarDataAsset* Asset = NewObject<UBoarDataAsset>();
	FDataValidationContext Complete;
	TestTrue(TEXT("4種がそろっていれば有効"), Asset->IsDataValid(Complete) != EDataValidationResult::Invalid);
	TestEqual(TEXT("エラーなし"), Complete.GetNumErrors(), 0u);

	const FMapProperty* Map = FindFProperty<FMapProperty>(UBoarDataAsset::StaticClass(), TEXT("ArchetypeSettings"));
	FScriptMapHelper_InContainer(Map, Asset).EmptyValues();
	FDataValidationContext Missing;
	TestTrue(TEXT("登録漏れは無効"), Asset->IsDataValid(Missing) == EDataValidationResult::Invalid);
	TestEqual(TEXT("漏れた種別ごとにエラー"), Missing.GetNumErrors(), 4u);
	return true;
}
#endif
