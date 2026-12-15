#include "Tutorial/BoarTutorialCatalog.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool FBoarTutorialDefinition::IsUsable() const
{
	// 時間経過型は時間が無いと「表示し終えた」を判定できない。文言の無い説明は表示する意味がない。
	return !TutorialId.IsNone() && !Message.IsEmptyOrWhitespace()
		&& (Completion != EBoarTutorialCompletion::Timed || DisplayDuration > 0.f);
}

const FBoarTutorialDefinition* UBoarTutorialCatalog::FindDefinition(FName TutorialId) const
{
	if (TutorialId.IsNone())
		return nullptr;

	const FBoarTutorialDefinition* Found = nullptr;
	for (const FBoarTutorialDefinition& Definition : Definitions)
	{
		if (Definition.TutorialId != TutorialId)
			continue;

		// 同じIDが2行あると、どちらの文言・優先度を使うべきか決められない。
		if (Found)
			return nullptr;

		Found = &Definition;
	}

	return Found;
}

void UBoarTutorialCatalog::CollectDefinitionErrors(const TArray<FBoarTutorialDefinition>& InDefinitions, TArray<FText>& OutErrors)
{
	TSet<FName> Seen;
	TSet<FName> ReportedDuplicates;
	for (int32 Index = 0; Index < InDefinitions.Num(); ++Index)
	{
		const FBoarTutorialDefinition& Definition = InDefinitions[Index];
		if (Definition.TutorialId.IsNone())
		{
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "EmptyId", "{0}行目: TutorialId が空です。"), FText::AsNumber(Index)));
			continue;
		}

		const FText Id = FText::FromName(Definition.TutorialId);
		bool bAlreadySeen = false;
		Seen.Add(Definition.TutorialId, &bAlreadySeen);
		if (bAlreadySeen && !ReportedDuplicates.Contains(Definition.TutorialId))
		{
			ReportedDuplicates.Add(Definition.TutorialId);
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "DuplicateId", "TutorialId {0} が重複しています。保存済みの確認情報と結び付けられないため、1行にしてください。"), Id));
		}

		if (Definition.Message.IsEmptyOrWhitespace())
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "EmptyMessage", "{0}: Message が空です。"), Id));

		if (Definition.Completion == EBoarTutorialCompletion::Timed && Definition.DisplayDuration <= 0.f)
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "NoDuration", "{0}: 時間経過型（Timed）なのに DisplayDuration が0以下です。"), Id));
	}
}

#if WITH_EDITOR
EDataValidationResult UBoarTutorialCatalog::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	TArray<FText> Errors;
	CollectDefinitionErrors(Definitions, Errors);
	for (const FText& Error : Errors)
		Context.AddError(Error);

	return Errors.IsEmpty() ? Result : EDataValidationResult::Invalid;
}
#endif
