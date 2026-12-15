#include "Tutorial/BoarTutorialComponent.h"

#include "REBoarGetch.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Stage/StageConfig.h"
#include "Tutorial/BoarTutorialCatalog.h"

UBoarTutorialComponent::UBoarTutorialComponent()
{
	// 条件はGameplayの通知を受けたときと表示の直前にだけ確かめる。毎フレームの総当たりはしない。
	PrimaryComponentTick.bCanEverTick = false;
}

void UBoarTutorialComponent::BeginPlay()
{
	Super::BeginPlay();

	// RetryやLevel遷移で作り直されたときも、確認済みはGameInstanceから毎回読むので状態の引継ぎは不要。
	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		Instance->OnAutoTutorialEnabledChanged.Remove(AutoTutorialChangedHandle);
		AutoTutorialChangedHandle = Instance->OnAutoTutorialEnabledChanged.AddUObject(this, &UBoarTutorialComponent::HandleAutoTutorialChanged);
	}
}

void UBoarTutorialComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// GameInstanceはLevelをまたいで残るため、破棄されるComponentへの通知を残さない。
	if (UBoarGameInstance* Instance = GetBoarGameInstance())
		Instance->OnAutoTutorialEnabledChanged.Remove(AutoTutorialChangedHandle);
	AutoTutorialChangedHandle.Reset();

	// 表示待ち・表示中を次のLevelへ持ち越さない。中断なので確認済みにはしない。
	CancelAll(EBoarTutorialEndReason::LevelEnding);
	Super::EndPlay(EndPlayReason);
}

UBoarGameInstance* UBoarTutorialComponent::GetBoarGameInstance() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameInstance<UBoarGameInstance>() : nullptr;
}

const FBoarTutorialDefinition* UBoarTutorialComponent::FindDefinition(FName TutorialId) const
{
	if (!Catalog)
	{
		if (!bMissingCatalogReported)
		{
			bMissingCatalogReported = true;
			UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] %s: Catalogが未設定のため、チュートリアルの表示要求を受け付けません。"), *GetNameSafe(GetOwner()));
		}
		return nullptr;
	}

	return Catalog->FindDefinition(TutorialId);
}

bool UBoarTutorialComponent::IsScopeValid(const FBoarTutorialDefinition& Definition) const
{
	const UWorld* World = GetWorld();
	if (!World)
		return false;

	const ABoarGameMode* Mode = World->GetAuthGameMode<ABoarGameMode>();
	switch (Definition.Scope)
	{
	case EBoarTutorialScope::Anywhere:
		return true;

	case EBoarTutorialScope::Stage:
	{
		// Clear・GameOverの確定後はStageの説明を新しく出さない（終了演出・Resultを妨げない）。
		if (!Mode || Mode->GetStageState() == EBoarStageState::Cleared || Mode->GetStageState() == EBoarStageState::GameOver)
			return false;

		const UStageConfig* Config = Mode->GetStageConfig();
		return Definition.ScopeId.IsNone() || (Config && Config->StageId == Definition.ScopeId);
	}

	case EBoarTutorialScope::Facility:
	{
		if (Mode)
			return false;

		// PIEではPackage名に接頭辞が付くため、外して短いLevel名で比べる。
		const FString Level = FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
		return Definition.ScopeId.IsNone() || FName(*Level) == Definition.ScopeId;
	}
	}

	return false;
}

bool UBoarTutorialComponent::IsRequestValid(const FQueuedRequest& Request) const
{
	// OFFは表示の抑止だけ。確認済み・完了済みの判定や保存には影響させない。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	if (!Instance || !Instance->IsAutoTutorialEnabled())
		return false;

	const FBoarTutorialDefinition* Definition = FindDefinition(Request.TutorialId);
	if (!Definition || !Definition->IsUsable())
		return false;

	// 確認型は確認済みで、実践型は実践完了で役目を終える（実践型は説明を閉じただけでは終わらない）。
	const bool bDone = Definition->Completion == EBoarTutorialCompletion::Practice
		? Instance->IsTutorialCompleted(Request.TutorialId)
		: Instance->IsTutorialAcknowledged(Request.TutorialId);
	if (bDone || !IsScopeValid(*Definition))
		return false;

	// 条件を結び付けたObjectが破棄されていたら（未Bind）、要求した状況は失われている。
	return !Request.bHasCondition || (Request.Condition.IsBound() && Request.Condition.Execute());
}

bool UBoarTutorialComponent::RequestTutorial(FName TutorialId, FBoarTutorialCondition Condition)
{
	if (TutorialId.IsNone())
		return false;

	// 同じ説明の多重登録を防ぐ。表示中と表示待ちのどちらにあっても新しく受け付けない。
	if (ActiveTutorialId == TutorialId
		|| Queue.ContainsByPredicate([TutorialId](const FQueuedRequest& Queued) { return Queued.TutorialId == TutorialId; }))
		return false;

	FQueuedRequest Request;
	Request.TutorialId = TutorialId;
	Request.bHasCondition = Condition.IsBound();
	Request.Condition = MoveTemp(Condition);
	if (!IsRequestValid(Request))
		return false;

	Request.Priority = FindDefinition(TutorialId)->Priority;
	Request.Sequence = NextSequence++;
	Queue.Add(MoveTemp(Request));
	PresentNext();
	return true;
}

void UBoarTutorialComponent::PresentNext()
{
	// 表示側が同期的に終了を返すと、ここへ再入する。続きは外側のループが拾う。
	if (bPresenting)
		return;

	TGuardValue<bool> PresentingGuard(bPresenting, true);

	// 表示側が未接続なら表示を始めず、要求は表示待ちのまま残す（確認済みにもしない）。
	while (!Active.IsSet() && OnPresentationRequested.IsBound())
	{
		int32 Next = INDEX_NONE;
		for (int32 Index = 0; Index < Queue.Num(); ++Index)
		{
			const FQueuedRequest& Candidate = Queue[Index];
			if (Next == INDEX_NONE || Candidate.Priority > Queue[Next].Priority
				|| (Candidate.Priority == Queue[Next].Priority && Candidate.Sequence < Queue[Next].Sequence))
				Next = Index;
		}

		if (Next == INDEX_NONE)
			break;

		FQueuedRequest Request = MoveTemp(Queue[Next]);
		Queue.RemoveAt(Next);

		// 待っている間に確認済み・条件の消失・OFF・場所の変化があり得るため、表示の直前に確かめ直す。
		if (!IsRequestValid(Request))
		{
			UE_LOG(LogREBoarGetch, Log, TEXT("[Tutorial] %s は表示の条件を満たさなくなったため破棄しました。"), *Request.TutorialId.ToString());
			continue;
		}

		const FBoarTutorialDefinition Definition = *FindDefinition(Request.TutorialId);
		ActiveTutorialId = Request.TutorialId;
		ActivePresentationHandle = ++LastPresentationHandle;
		Active = MoveTemp(Request);

		// 表示を要求しただけでは確認済みにしない。表示側からの正常終了を待つ。
		OnPresentationRequested.Broadcast(Definition, ActivePresentationHandle);
	}
}

void UBoarTutorialComponent::EndActive(EBoarTutorialEndReason Reason)
{
	if (!Active.IsSet())
		return;

	// 通知の中から次の要求・終了が来ても矛盾しないよう、先に表示中を空にしてから通知する。
	const FName TutorialId = ActiveTutorialId;
	const int32 Handle = ActivePresentationHandle;
	Active.Reset();
	ActiveTutorialId = NAME_None;
	ActivePresentationHandle = 0;
	OnPresentationEnded.Broadcast(TutorialId, Handle, Reason);
}

bool UBoarTutorialComponent::NotifyPresentationFinished(int32 PresentationHandle)
{
	// 古いWidget・同じ終了の重複通知は、表示中のHandleと一致しないので受け付けない。
	if (!Active.IsSet() || PresentationHandle != ActivePresentationHandle)
		return false;

	// 確認型は正常に閉じた時点で確認済み。実践型は閉じただけでは完了にしない（成功通知はReportPracticeCompleted）。
	const FName TutorialId = ActiveTutorialId;
	const FBoarTutorialDefinition* Definition = FindDefinition(TutorialId);
	if (Definition && Definition->Completion != EBoarTutorialCompletion::Practice)
	{
		if (UBoarGameInstance* Instance = GetBoarGameInstance())
			Instance->SaveTutorialAcknowledged(TutorialId);
	}

	EndActive(EBoarTutorialEndReason::Finished);
	PresentNext();
	return true;
}

bool UBoarTutorialComponent::NotifyPresentationInterrupted(int32 PresentationHandle, bool bRequeue)
{
	if (!Active.IsSet() || PresentationHandle != ActivePresentationHandle)
		return false;

	FQueuedRequest Interrupted = Active.GetValue();
	EndActive(EBoarTutorialEndReason::Interrupted);

	// 中断は正常終了ではないので確認済みにしない。戻すときは元の受付順のまま待たせ、表示側の再開（PresentNext）を待つ。
	if (bRequeue)
		Queue.Add(MoveTemp(Interrupted));

	return true;
}

bool UBoarTutorialComponent::ReportPracticeCompleted(FName TutorialId)
{
	if (TutorialId.IsNone())
		return false;

	// 実際の成功は表示設定と無関係の事実なので、OFFでも記録する。
	UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bSaved = Instance && Instance->SaveTutorialCompleted(TutorialId);

	Queue.RemoveAll([TutorialId](const FQueuedRequest& Queued) { return Queued.TutorialId == TutorialId; });
	if (ActiveTutorialId == TutorialId)
	{
		EndActive(EBoarTutorialEndReason::PracticeCompleted);
		PresentNext();
	}

	return bSaved;
}

bool UBoarTutorialComponent::CancelTutorial(FName TutorialId)
{
	const int32 Removed = Queue.RemoveAll([TutorialId](const FQueuedRequest& Queued) { return Queued.TutorialId == TutorialId; });
	if (TutorialId.IsNone() || ActiveTutorialId != TutorialId)
		return Removed > 0;

	EndActive(EBoarTutorialEndReason::Interrupted);
	PresentNext();
	return true;
}

void UBoarTutorialComponent::CancelAll(EBoarTutorialEndReason Reason)
{
	Queue.Reset();
	EndActive(Reason);
}

void UBoarTutorialComponent::RevalidateRequests()
{
	Queue.RemoveAll([this](const FQueuedRequest& Queued) { return !IsRequestValid(Queued); });

	if (Active.IsSet() && !IsRequestValid(Active.GetValue()))
	{
		EndActive(EBoarTutorialEndReason::Invalidated);
		PresentNext();
	}
}

TArray<FName> UBoarTutorialComponent::GetQueuedTutorialIds() const
{
	TArray<const FQueuedRequest*> Ordered;
	for (const FQueuedRequest& Queued : Queue)
		Ordered.Add(&Queued);

	Ordered.Sort([](const FQueuedRequest& A, const FQueuedRequest& B)
	{
		return A.Priority != B.Priority ? A.Priority > B.Priority : A.Sequence < B.Sequence;
	});

	TArray<FName> Ids;
	for (const FQueuedRequest* Queued : Ordered)
		Ids.Add(Queued->TutorialId);

	return Ids;
}

void UBoarTutorialComponent::HandleAutoTutorialChanged(bool bEnabled)
{
	// OFFでは表示中・表示待ちを解除するだけで、確認済み・完了済みは追加しない。
	// ONへ戻しても過去の表示待ちは再生しない（すでに破棄済み）。以降の新しい要求だけを受け付ける。
	if (!bEnabled)
		CancelAll(EBoarTutorialEndReason::Disabled);
}
