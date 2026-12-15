#include "Stage/StageConfig.h"

#include "Boar/BoarBase.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

int32 UStageConfig::GetTotalBoarSpawnCount() const
{
	int32 TotalCount = 0;

	// Class・個体ID・地点IDが設定された要素だけ数えます。
	// 実際の生成可否（ID重複・Level内の地点）はGameModeの生成処理で検証します。
	for (const FBoarSpawnDefinition& Entry : BoarSpawnDefinitions)
		if (Entry.BoarClass && !Entry.BoarUniqueId.IsNone() && !Entry.SpawnPointId.IsNone())
			++TotalCount;

	return TotalCount;
}

TArray<FName> UStageConfig::GetAllSpecialCoinIds() const
{
	// 同じIDを二重に数えない。報酬IDはフィールド配置とは別の取得手段だが、取得記録は同じSpecialCoinIdsへ入る。
	TArray<FName> Ids;

	for (const FSpecialCoinDefinition& Entry : SpecialCoinDefinitions)
		if (!Entry.SpecialCoinId.IsNone())
			Ids.AddUnique(Entry.SpecialCoinId);

	if (!FirstClearRewardSpecialCoinId.IsNone())
		Ids.AddUnique(FirstClearRewardSpecialCoinId);

	return Ids;
}

#if WITH_EDITOR
EDataValidationResult UStageConfig::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	// 報酬IDを配置用と共有すると、フィールドで拾った時点で初回Clear報酬も取得済み扱いになる。
	if (!FirstClearRewardSpecialCoinId.IsNone()
		&& SpecialCoinDefinitions.ContainsByPredicate([this](const FSpecialCoinDefinition& Entry)
		{
			return Entry.SpecialCoinId == FirstClearRewardSpecialCoinId;
		}))
	{
		Context.AddError(FText::Format(
			NSLOCTEXT("StageConfig", "RewardIdDuplicated", "FirstClearRewardSpecialCoinId {0} がSpecialCoinDefinitionsと重複しています。別の安定IDにしてください。"),
			FText::FromName(FirstClearRewardSpecialCoinId)));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
