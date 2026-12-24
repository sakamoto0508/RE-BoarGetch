#include "DataSync/BoarTuningAsset.h"

#include "Boar/BoarDataAsset.h"
#include "DataSync/BoarTuningCsv.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* const SyncedKeys[] = {
		// 索敵
		TEXT("SightRange"),
		TEXT("SightAngleDegrees"),
		TEXT("AbsoluteDetectionRange"),
		TEXT("ChaseRange"),
		TEXT("EscapeRange"),
		TEXT("ThreatMemoryRange"),
		// スタミナ
		TEXT("bUseStamina"),
		TEXT("MaxStamina"),
		TEXT("StaminaDrainPerSecond"),
		TEXT("StaminaRecoveryPerSecond"),
		TEXT("StaminaRecoverExitRatio"),
		// 移動
		TEXT("BaseWalkSpeed"),
		TEXT("EscapeSpeedMultiplier"),
		TEXT("TurnRateDegreesPerSecond"),
		TEXT("StaminaRecoverySpeedMultiplier"),
	};

	const FProperty* FindSettingsProperty(const FString& Key)
	{
		return FindFProperty<FProperty>(FBoarArchetypeSettings::StaticStruct(), *Key);
	}

	// ArchetypeSettingsはprivateのまま扱うため、名前と型をここで確認する。
	const FMapProperty* FindSettingsMap()
	{
		const FMapProperty* Map = FindFProperty<FMapProperty>(UBoarDataAsset::StaticClass(), TEXT("ArchetypeSettings"));
		const FEnumProperty* Key = Map ? CastField<FEnumProperty>(Map->KeyProp) : nullptr;
		const FStructProperty* Value = Map ? CastField<FStructProperty>(Map->ValueProp) : nullptr;
		const bool bExpectedType = Key && Key->GetEnum() == StaticEnum<EBoarArchetype>() && Value && Value->Struct == FBoarArchetypeSettings::StaticStruct();
		return bExpectedType ? Map : nullptr;
	}

	// 種別が未登録ならnullptrを返す。GetSettingsはコード既定値で補うため、登録漏れの検出には使えない。
	uint8* FindSettings(const UBoarDataAsset& Asset, const FString& ArchetypeName)
	{
		const FMapProperty* Map = FindSettingsMap();

		if (!Map)
			return nullptr;

		const EBoarArchetype Archetype = static_cast<EBoarArchetype>(StaticEnum<EBoarArchetype>()->GetValueByNameString(ArchetypeName));
		FScriptMapHelper_InContainer Helper(Map, &Asset);
		return Helper.FindValueFromHash(&Archetype);
	}

	TOptional<float> ReadLimit(const FProperty& Property, const TCHAR* MetaName, FBoarTuningReport& Report)
	{
		if (!Property.HasMetaData(MetaName))
			return {};

		FString Reason;
		const FString& Text = Property.GetMetaData(MetaName);
		const TOptional<FBoarTuningValue> Value = BoarTuningCsv::ParseValue(EBoarTuningType::Number, Text, Reason);

		if (!Value.IsSet())
		{
			Report.Error(FString::Printf(TEXT("%s の%s「%s」は%s。"), *Property.GetName(), MetaName, *Text, *Reason));
			return {};
		}

		return Value->Number;
	}
}

TConstArrayView<const TCHAR*> BoarTuningAsset::GetSyncedKeys()
{
	return SyncedKeys;
}

FBoarTuningSchema BoarTuningAsset::BuildSchema(TConstArrayView<const TCHAR*> Keys, FBoarTuningReport& Report)
{
	FBoarTuningSchema Schema;

	if (!FindSettingsMap())
		Report.Error(TEXT("UBoarDataAsset::ArchetypeSettingsが見つからないか、型が変わっています。同期コードの修正が必要です。"));

	// 種別を追加したときに列の追加漏れが起きないよう、enumから作る。末尾の自動生成される_MAXは除く。
	const UEnum* Enum = StaticEnum<EBoarArchetype>();

	for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
		Schema.Archetypes.Add(Enum->GetNameStringByIndex(Index));

	for (const TCHAR* Key : Keys)
	{
		const FProperty* Property = FindSettingsProperty(Key);

		if (!Property)
		{
			Report.Error(FString::Printf(TEXT("項目「%s」に対応する変数がFBoarArchetypeSettingsにありません。変数名を変えた場合は許可リストも直してください。"), Key));
			continue;
		}

		FBoarTuningItem Item;
		Item.Key = Key;

		if (Property->IsA<FFloatProperty>())
		{
			Item.Type = EBoarTuningType::Number;
		}
		else if (Property->IsA<FBoolProperty>())
		{
			Item.Type = EBoarTuningType::Flag;
		}
		else
		{
			Report.Error(FString::Printf(TEXT("項目「%s」の型 %s は同期に対応していません（対応する型はfloatとbool）。"), Key, *Property->GetCPPType()));
			continue;
		}

		// GetToolTipTextはEditorの表示言語で変わるため、ソースのコメントから作られた値を直接使う。
		Item.Description = Property->GetMetaData(TEXT("ToolTip"));
		Item.Min = ReadLimit(*Property, TEXT("ClampMin"), Report);
		Item.Max = ReadLimit(*Property, TEXT("ClampMax"), Report);
		Schema.Items.Add(MoveTemp(Item));
	}

	return Schema;
}

FBoarTuningTable BoarTuningAsset::Read(const UBoarDataAsset& Asset, const FBoarTuningSchema& Schema, FBoarTuningReport& Report)
{
	FBoarTuningTable Table;
	Table.Cells.SetNum(Schema.NumCells());

	for (int32 ArchetypeIndex = 0; ArchetypeIndex < Schema.Archetypes.Num(); ++ArchetypeIndex)
	{
		const uint8* Settings = FindSettings(Asset, Schema.Archetypes[ArchetypeIndex]);

		if (!Settings)
		{
			Report.Error(FString::Printf(TEXT("%s：種別「%s」がArchetypeSettingsに登録されていません。DataAssetで追加してください。"), *Asset.GetName(), *Schema.Archetypes[ArchetypeIndex]));
			continue;
		}

		for (int32 ItemIndex = 0; ItemIndex < Schema.Items.Num(); ++ItemIndex)
		{
			const FProperty* Property = FindSettingsProperty(Schema.Items[ItemIndex].Key);
			const int32 CellIndex = Schema.GetCellIndex(ItemIndex, ArchetypeIndex);

			if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
			{
				Table.Cells[CellIndex] = FBoarTuningValue::MakeFlag(Bool->GetPropertyValue_InContainer(Settings));
				continue;
			}

			const float Number = CastFieldChecked<FFloatProperty>(Property)->GetPropertyValue_InContainer(Settings);

			if (FMath::IsFinite(Number))
				Table.Cells[CellIndex] = FBoarTuningValue::MakeNumber(Number);
			else
				Report.Error(FString::Printf(TEXT("%s：%s の値がNaNまたはInfinityです。DataAssetで直してください。"), *Asset.GetName(), *Schema.GetCellName(CellIndex)));
		}
	}

	return Table;
}

void BoarTuningAsset::Write(UBoarDataAsset& Asset, const FBoarTuningSchema& Schema, const FBoarTuningTable& Table)
{
	for (int32 ArchetypeIndex = 0; ArchetypeIndex < Schema.Archetypes.Num(); ++ArchetypeIndex)
	{
		uint8* Settings = FindSettings(Asset, Schema.Archetypes[ArchetypeIndex]);
		check(Settings);

		for (int32 ItemIndex = 0; ItemIndex < Schema.Items.Num(); ++ItemIndex)
		{
			const FProperty* Property = FindSettingsProperty(Schema.Items[ItemIndex].Key);
			const FBoarTuningValue& Value = Table.Cells[Schema.GetCellIndex(ItemIndex, ArchetypeIndex)].GetValue();

			if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
				Bool->SetPropertyValue_InContainer(Settings, Value.bFlag);
			else
				CastFieldChecked<FFloatProperty>(Property)->SetPropertyValue_InContainer(Settings, Value.Number);
		}
	}
}
