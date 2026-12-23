#include "Tutorial/BoarTutorialCatalog.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool FBoarTutorialDefinition::IsUsable() const
{
	// 文言の無い説明は表示する意味がない（時間経過型の時間0は、表示側が本文の長さから決める）。
	// Menu強調は対象が無いと指す先が無く、確認入力はMenuの決定に譲るため確認型では閉じる手段が無い。
	const bool bMenuFocusUsable = Presentation != EBoarTutorialPresentation::MenuFocus
		|| (!FocusTargetId.IsNone() && Completion != EBoarTutorialCompletion::Confirm);
	return !TutorialId.IsNone() && !Message.IsEmptyOrWhitespace()
		&& bMenuFocusUsable;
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

EBoarObjectiveGuide BoarObjectiveGuide::Evaluate(const FBoarObjectiveGuideState& State)
{
	// 済んだ段階を順に飛ばし、残っている最初の一歩を示す。どの段階も行き先を制限しない（Stage 2へは先に進める）。
	if (!State.bFirstStageCleared)
		return EBoarObjectiveGuide::GoToFirstStage;

	// 案内するガジェットが構成に無ければ、レーダーの段階を飛ばして次のStageだけを示す。
	if (State.bRadarAvailable)
	{
		if (!State.bRadarUnlocked)
		{
			// 足りないときに解放を求めない。次のStageへ挑んだ後も、解放の目的は残す（集めた結果で解放できるようになる）。
			if (!State.bRadarUnlockable)
				return EBoarObjectiveGuide::CollectGearChips;
			return State.bInGadgetLab ? EBoarObjectiveGuide::UnlockRadar : EBoarObjectiveGuide::GoToGadgetLab;
		}

		// 試用まで済んでいれば、装備していなくても戻らない（旧Saveの進み方・後から外した場合）。
		if (!State.bRadarTrialCompleted)
		{
			if (!State.bRadarEquipDone)
				return EBoarObjectiveGuide::EquipRadar;
			return State.bRadarTestSelected ? EBoarObjectiveGuide::StartRadarTrial : EBoarObjectiveGuide::SelectRadarTrial;
		}
	}

	return State.bNextStageReached ? EBoarObjectiveGuide::None : EBoarObjectiveGuide::GoToNextStage;
}

const FBoarObjectiveGuideText* UBoarTutorialCatalog::FindObjectiveGuide(EBoarObjectiveGuide Objective) const
{
	if (Objective == EBoarObjectiveGuide::None)
		return nullptr;

	// 定義と同じく、同じ段階が2行あればどちらの文言か決められないので出さない（Data Validationで報告）。
	const FBoarObjectiveGuideText* Found = nullptr;
	for (const FBoarObjectiveGuideText& Entry : ObjectiveGuides)
	{
		if (Entry.Objective != Objective)
			continue;
		if (Found)
			return nullptr;
		Found = &Entry;
	}

	return Found && !Found->Title.IsEmptyOrWhitespace() ? Found : nullptr;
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

		if (Definition.Presentation == EBoarTutorialPresentation::MenuFocus)
		{
			if (Definition.FocusTargetId.IsNone())
				OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "NoFocusTarget", "{0}: Menu強調（MenuFocus）なのに FocusTargetId が空です。"), Id));
			if (Definition.Completion == EBoarTutorialCompletion::Confirm)
				OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "FocusConfirm", "{0}: Menu強調は確認入力をMenuの決定に譲るため、Practice（操作成功で完了）かTimedにしてください。"), Id));
		}

		// 閉じた後の画面への引継ぎは、確認入力で閉じる停止型だけが持てる（他の方式には閉じる入力が無い）。
		// 例外は「実際のPause入力でPause Menuを開く」停止型の実践：Pause入力そのものが閉じる操作になる。
		const bool bPausePractice = Definition.AfterConfirm == EBoarTutorialConfirmAction::OpenPauseMenu
			&& Definition.Completion == EBoarTutorialCompletion::Practice;
		if (Definition.AfterConfirm != EBoarTutorialConfirmAction::None
			&& (Definition.Presentation == EBoarTutorialPresentation::MenuFocus || !Definition.bPausesGameplay
				|| (Definition.Completion != EBoarTutorialCompletion::Confirm && !bPausePractice)))
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "AfterConfirm", "{0}: AfterConfirm は停止型（bPausesGameplay）の確認型（Confirm）か、Pause Menuを開く停止型の実践（Practice・OpenPauseMenu）だけに設定できます。"), Id));

		// Pause入力で終わる実践は、押す入力を表示できないと閉じる手段が分からない。
		if (bPausePractice && Definition.bPausesGameplay && !Definition.InputAction)
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "PausePracticeInput", "{0}: Pause Menuを開く実践には、Pauseの入力Action（InputAction）を設定してください。"), Id));
	}
}

void UBoarTutorialCatalog::CollectObjectiveGuideErrors(const TArray<FBoarObjectiveGuideText>& InGuides, TArray<FText>& OutErrors)
{
	const UEnum* Enum = StaticEnum<EBoarObjectiveGuide>();
	TSet<EBoarObjectiveGuide> Seen;
	for (const FBoarObjectiveGuideText& Entry : InGuides)
	{
		const FText Name = Enum ? Enum->GetDisplayNameTextByValue(static_cast<int64>(Entry.Objective)) : FText::AsNumber(static_cast<int32>(Entry.Objective));
		if (Entry.Objective == EBoarObjectiveGuide::None)
		{
			OutErrors.Add(NSLOCTEXT("BoarTutorial", "ObjectiveNone", "目的の文言に、段階が None の行があります（None は元の表示に戻す段階で、文言を持ちません）。"));
			continue;
		}

		bool bAlreadySeen = false;
		Seen.Add(Entry.Objective, &bAlreadySeen);
		if (bAlreadySeen)
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "ObjectiveDuplicate", "目的の文言 {0} が重複しています。1行にしてください。"), Name));
		if (Entry.Title.IsEmptyOrWhitespace())
			OutErrors.Add(FText::Format(NSLOCTEXT("BoarTutorial", "ObjectiveNoTitle", "目的の文言 {0} の Title が空です。"), Name));
	}
}

#if WITH_EDITOR
EDataValidationResult UBoarTutorialCatalog::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	TArray<FText> Errors;
	CollectDefinitionErrors(Definitions, Errors);
	CollectObjectiveGuideErrors(ObjectiveGuides, Errors);
	for (const FText& Error : Errors)
		Context.AddError(Error);

	// 非停止型には閉じる入力が無い（Gameplayの入力を奪わない）。確認型のままだと表示時間で閉じるので、意図を明示してもらう。
	for (const FBoarTutorialDefinition& Definition : Definitions)
		if (Definition.Presentation != EBoarTutorialPresentation::MenuFocus && !Definition.bPausesGameplay
			&& Definition.Completion == EBoarTutorialCompletion::Confirm && !Definition.TutorialId.IsNone())
			Context.AddWarning(FText::Format(NSLOCTEXT("BoarTutorial", "ContinueConfirm",
				"{0}: 非停止型には閉じる入力が無いため、本文の長さから決めた時間で閉じます。Timed（時間で閉じる）かPractice（実践成功で閉じる）を指定してください。"),
				FText::FromName(Definition.TutorialId)));

	return Errors.IsEmpty() ? Result : EDataValidationResult::Invalid;
}
#endif
