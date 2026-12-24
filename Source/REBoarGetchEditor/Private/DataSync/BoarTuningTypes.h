#pragma once

#include "CoreMinimal.h"

/** 同期できる値の型です。 */
enum class EBoarTuningType : uint8
{
	Number,
	Flag,
};

/** 1セル分の値を、CSVの表記に依存しない型変換後の形で保持する。 */
struct FBoarTuningValue
{
	/** NumberとFlagのどちらを使うかを示す型。 */
	EBoarTuningType Type = EBoarTuningType::Number;

	/** TypeがNumberのときの値。 */
	float Number = 0.0f;

	/** TypeがFlagのときの値。 */
	bool bFlag = false;

	static FBoarTuningValue MakeNumber(float InNumber)
	{
		FBoarTuningValue Value;
		Value.Number = InNumber;
		return Value;
	}

	static FBoarTuningValue MakeFlag(bool bInFlag)
	{
		FBoarTuningValue Value;
		Value.Type = EBoarTuningType::Flag;
		Value.bFlag = bInFlag;
		return Value;
	}

	bool operator==(const FBoarTuningValue& Other) const
	{
		if (Type != Other.Type)
			return false;

		return Type == EBoarTuningType::Number ? Number == Other.Number : bFlag == Other.bFlag;
	}
};

/** 1項目（CSVの1行）の型と参考情報を保持する。 */
struct FBoarTuningItem
{
	/** プロパティ名と同じ、CSVのKey列の文字列。 */
	FString Key;

	/** プロパティの型から決まる値の型。 */
	EBoarTuningType Type = EBoarTuningType::Number;

	/** プロパティのToolTipから得た説明。 */
	FString Description;

	/** ClampMinの値。指定がない項目では未設定。 */
	TOptional<float> Min;

	/** ClampMaxの値。指定がない項目では未設定。 */
	TOptional<float> Max;
};

/** CSVの行（項目）と種別列の並びを定義する。 */
struct FBoarTuningSchema
{
	/** CSVの行の順に並べた項目。 */
	TArray<FBoarTuningItem> Items;

	/** CSVの列の順に並べた種別名。 */
	TArray<FString> Archetypes;

	int32 NumCells() const { return Items.Num() * Archetypes.Num(); }
	int32 GetCellIndex(int32 ItemIndex, int32 ArchetypeIndex) const { return ItemIndex * Archetypes.Num() + ArchetypeIndex; }

	/** 報告用の「項目 / 種別」表記を返す。 */
	FString GetCellName(int32 CellIndex) const
	{
		return FString::Printf(TEXT("%s / %s"), *Items[CellIndex / Archetypes.Num()].Key, *Archetypes[CellIndex % Archetypes.Num()]);
	}
};

/** CSVの参考列（Description / Min / Max）の文字列を保持する。値の同期には使わない。 */
struct FBoarTuningReference
{
	/** Description列の文字列。 */
	FString Description;

	/** Min列の文字列。 */
	FString Min;

	/** Max列の文字列。 */
	FString Max;
};

/** 全項目×全種別の値を保持する。並びはFBoarTuningSchema::GetCellIndexに従う。 */
struct FBoarTuningTable
{
	/** 読み取れなかったセルは未設定。エラーをまとめて報告するため、途中で止めずに残す。 */
	TArray<TOptional<FBoarTuningValue>> Cells;

	/** 項目ごとの参考列。CSVから読んだ表だけが持つ。 */
	TArray<FBoarTuningReference> References;
};

/** 報告1件の重要度です。 */
enum class EBoarTuningSeverity : uint8
{
	Info,
	Warning,
	Error,
};

/** 報告1件の重要度と文面を保持する。 */
struct FBoarTuningMessage
{
	/** 重要度。 */
	EBoarTuningSeverity Severity = EBoarTuningSeverity::Info;

	/** ユーザーへ表示する日本語の文面。 */
	FString Text;
};

/** 処理中の報告を集める。表示先（Message Log等）は呼び出し側が決める。 */
struct FBoarTuningReport
{
	/** 発生順の報告。 */
	TArray<FBoarTuningMessage> Messages;

	void Info(FString Text) { Messages.Add({EBoarTuningSeverity::Info, MoveTemp(Text)}); }
	void Warning(FString Text) { Messages.Add({EBoarTuningSeverity::Warning, MoveTemp(Text)}); }
	void Error(FString Text) { Messages.Add({EBoarTuningSeverity::Error, MoveTemp(Text)}); }

	int32 Count(EBoarTuningSeverity Severity) const
	{
		int32 Total = 0;

		for (const FBoarTuningMessage& Message : Messages)
			Total += Message.Severity == Severity ? 1 : 0;

		return Total;
	}

	bool HasErrors() const { return Count(EBoarTuningSeverity::Error) > 0; }
};
