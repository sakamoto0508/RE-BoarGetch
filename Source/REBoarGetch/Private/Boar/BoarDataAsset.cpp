#include "Boar/BoarDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace
{
	FBoarArchetypeSettings MakeSettings(
		float PlayerWeight,
		float CageWeight,
		float EscapeWeight,
		bool bCanAttackCage,
		bool bUseStamina)
	{
		FBoarArchetypeSettings Settings;
		Settings.PlayerPriorityWeight = PlayerWeight;
		Settings.CagePriorityWeight = CageWeight;
		Settings.EscapePriorityWeight = EscapeWeight;
		Settings.bCanAttackCage = bCanAttackCage;
		Settings.bUseStamina = bUseStamina;
		return Settings;
	}

	const TMap<EBoarArchetype, FBoarArchetypeSettings>& GetBuiltInSettings()
	{
		static const TMap<EBoarArchetype, FBoarArchetypeSettings> Settings = []
		{
			TMap<EBoarArchetype, FBoarArchetypeSettings> Result;
			// MakeSettingsの引数: Player優先度, 檻優先度, 逃走優先度, 檻を攻撃できるか, スタミナを使うか
			FBoarArchetypeSettings NormalSettings = MakeSettings(0.8f, 0.9f, 1.4f, true, false);

			// 逃走中の大きな切り返しを捕獲好機にするのはNormalだけ。
			NormalSettings.EscapeTurn.bEnabled = true;
			Result.Add(EBoarArchetype::Normal, NormalSettings);
			Result.Add(EBoarArchetype::PlayerAttacker, MakeSettings(1.8f, 0.8f, 0.4f, true, false));

			FBoarArchetypeSettings EscapeSettings = MakeSettings(0.4f, 0.1f, 2.2f, false, true);
			EscapeSettings.StaminaDrainPerSecond = 30.0f;
			EscapeSettings.StaminaRecoveryPerSecond = 35.0f;

			// 通常速度450に対して逃走時675。DataAsset側で個別に調整する前提の初期値。
			EscapeSettings.EscapeSpeedMultiplier = 1.5f;

			// 背後のプレイヤーも追跡され続ける限り覚えておき、逃げ続けてスタミナ切れになるようにする。
			EscapeSettings.ThreatMemoryRange = 1200.0f;
			Result.Add(EBoarArchetype::EscapeSpecialist, EscapeSettings);

			Result.Add(EBoarArchetype::CageBreaker, MakeSettings(0.7f, 2.2f, 0.5f, true, false));
			return Result;
		}();
		return Settings;
	}
}

UBoarDataAsset::UBoarDataAsset()
	: ArchetypeSettings(GetBuiltInSettings())
{
}

const FBoarArchetypeSettings& UBoarDataAsset::GetSettings(EBoarArchetype Archetype) const
{
	if (const FBoarArchetypeSettings* Settings = ArchetypeSettings.Find(Archetype))
	{
		return *Settings;
	}

	return GetDefaultSettings(Archetype);
}

const FBoarArchetypeSettings& UBoarDataAsset::GetDefaultSettings(EBoarArchetype Archetype)
{
	const TMap<EBoarArchetype, FBoarArchetypeSettings>& Settings = GetBuiltInSettings();

	if (const FBoarArchetypeSettings* FoundSettings = Settings.Find(Archetype))
	{
		return *FoundSettings;
	}

	return Settings.FindChecked(EBoarArchetype::Normal);
}

#if WITH_EDITOR
EDataValidationResult UBoarDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	const UEnum* Enum = StaticEnum<EBoarArchetype>();

	// 未登録でもコード既定値で動いてしまい、ゲーム中には気付けない。末尾の自動生成される_MAXは除く。
	for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
	{
		if (ArchetypeSettings.Contains(static_cast<EBoarArchetype>(Enum->GetValueByIndex(Index))))
			continue;

		Context.AddError(FText::Format(
			NSLOCTEXT("BoarDataAsset", "ArchetypeMissing", "ArchetypeSettingsに種別 {0} が登録されていません。コード上の既定値で動いてしまうため、追加してください。"),
			FText::FromString(Enum->GetNameStringByIndex(Index))));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
