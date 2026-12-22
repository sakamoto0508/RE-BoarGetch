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

bool UBoarTutorialComponent::IsLevelPackage(const FString& WorldPackageName, const TSoftObjectPtr<UWorld>& Level)
{
	// PIEではPackage名に接頭辞が付くため、外して短いLevel名で比べる（UWorld::GetMapNameは接頭辞を含むので使わない）。
	return !Level.IsNull()
		&& FPackageName::GetShortName(UWorld::RemovePIEPrefix(WorldPackageName)) == Level.ToSoftObjectPath().GetAssetName();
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

const FBoarTutorialDefinition* UBoarTutorialComponent::ResolveDefinition(const FQueuedRequest& Request) const
{
	return Request.PreviewDefinition ? Request.PreviewDefinition.Get() : FindDefinition(Request.TutorialId);
}

bool UBoarTutorialComponent::IsQueued(FName TutorialId) const
{
	return Queue.ContainsByPredicate([TutorialId](const FQueuedRequest& Queued) { return Queued.TutorialId == TutorialId; });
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

	const FBoarTutorialDefinition* Definition = ResolveDefinition(Request);
	if (!Definition || !Definition->IsUsable())
		return false;

	// 確認型は確認済みで、実践型は実践完了で役目を終える（実践型は説明を閉じただけでは終わらない）。
	// 開発時の表示確認は保存しないので、確認済みかどうかも見ない。
	const bool bDone = !Request.PreviewDefinition && (Definition->Completion == EBoarTutorialCompletion::Practice
		? Instance->IsTutorialCompleted(Request.TutorialId)
		: Instance->IsTutorialAcknowledged(Request.TutorialId));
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
	if (ActiveTutorialId == TutorialId || IsQueued(TutorialId))
		return false;

	FQueuedRequest Request;
	Request.TutorialId = TutorialId;
	Request.bHasCondition = Condition.IsBound();
	Request.Condition = MoveTemp(Condition);
	if (!IsRequestValid(Request))
		return false;

	// 条件の実行中に同じIDが再入で登録された場合も、二重に積まない。
	if (ActiveTutorialId == TutorialId || IsQueued(TutorialId))
		return false;

	Request.Priority = FindDefinition(TutorialId)->Priority;
	Request.Sequence = NextSequence++;
	Queue.Add(MoveTemp(Request));
	PresentNext();
	NotifyRequestQueued();
	return true;
}

#if !UE_BUILD_SHIPPING
bool UBoarTutorialComponent::RequestPreview(const FBoarTutorialDefinition& Definition)
{
	if (Definition.TutorialId.IsNone() || ActiveTutorialId == Definition.TutorialId || IsQueued(Definition.TutorialId))
		return false;

	FQueuedRequest Request;
	Request.TutorialId = Definition.TutorialId;
	Request.PreviewDefinition = MakeShared<const FBoarTutorialDefinition>(Definition);
	if (!IsRequestValid(Request))
		return false;

	Request.Priority = Definition.Priority;
	Request.Sequence = NextSequence++;
	Queue.Add(MoveTemp(Request));
	PresentNext();
	NotifyRequestQueued();
	return true;
}
#endif

void UBoarTutorialComponent::RemoveInvalidRequests()
{
	// 条件はGameplay側の関数なので、その中から要求・取消が再入し得る。参照を持ったまま条件を実行せず、
	// 写しで確かめてから受付順（Sequence）で探し直して取り除く。
	TArray<uint64> Sequences;
	for (const FQueuedRequest& Queued : Queue)
		Sequences.Add(Queued.Sequence);

	for (const uint64 Sequence : Sequences)
	{
		auto Matches = [Sequence](const FQueuedRequest& Queued) { return Queued.Sequence == Sequence; };
		const FQueuedRequest* Found = Queue.FindByPredicate(Matches);
		if (!Found)
			continue;

		const FQueuedRequest Copy = *Found;
		if (IsRequestValid(Copy))
			continue;

		UE_LOG(LogREBoarGetch, Log, TEXT("[Tutorial] %s は表示の条件を満たさなくなったため破棄しました。"), *Copy.TutorialId.ToString());
		Queue.RemoveAll(Matches);
	}
}

void UBoarTutorialComponent::PresentNext()
{
	// 表示側が同期的に終了を返すと、ここへ再入する。続きは外側のループが拾う。
	if (bPresenting)
		return;

	TGuardValue<bool> PresentingGuard(bPresenting, true);
	bStopPresenting = false;

	// 表示側が未接続なら表示を始めず、要求は表示待ちのまま残す（確認済みにもしない）。
	while (!Active.IsSet() && OnPresentationRequested.IsBound() && !bStopPresenting)
	{
		// 待っている間に確認済み・条件の消失・OFF・場所の変化があり得るため、選ぶ前に有効な要求だけにする。
		// 今は出せない（演出中など）が条件を満たしている要求は、捨てずに残して表示側の復帰を待つ。
		RemoveInvalidRequests();

		int32 Next = INDEX_NONE;
		for (int32 Index = 0; Index < Queue.Num(); ++Index)
		{
			const FQueuedRequest& Candidate = Queue[Index];
			if (Next != INDEX_NONE && (Candidate.Priority < Queue[Next].Priority
				|| (Candidate.Priority == Queue[Next].Priority && Candidate.Sequence > Queue[Next].Sequence)))
				continue;

			const FBoarTutorialDefinition* Definition = ResolveDefinition(Candidate);
			if (Definition && (!CanPresent.IsBound() || CanPresent.Execute(*Definition)))
				Next = Index;
		}

		if (Next == INDEX_NONE)
			break;

		FQueuedRequest Request = MoveTemp(Queue[Next]);
		Queue.RemoveAt(Next);

		// 選んだ後に条件を実行し直すのは、選ぶまでの間（表示側の問い合わせ）に状況が変わっていないかの確認。
		if (!IsRequestValid(Request))
		{
			UE_LOG(LogREBoarGetch, Log, TEXT("[Tutorial] %s は表示の条件を満たさなくなったため破棄しました。"), *Request.TutorialId.ToString());
			continue;
		}

		const FBoarTutorialDefinition Definition = *ResolveDefinition(Request);
		ActiveTutorialId = Request.TutorialId;
		ActivePresentationHandle = ++LastPresentationHandle;
		Active = MoveTemp(Request);

		// 表示を要求しただけでは確認済みにしない。表示側からの正常終了を待つ。
		// 通知の中で表示側が同期的に終了・中断・次の要求をしても、状態は通知前に確定済みなので、続きはこのループが拾う。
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
	// 開発時の表示確認は保存しない。
	const FName TutorialId = ActiveTutorialId;
	const FBoarTutorialDefinition* Definition = ResolveDefinition(Active.GetValue());
	if (Definition && !Active->PreviewDefinition && Definition->Completion != EBoarTutorialCompletion::Practice)
	{
		// 保存の成否は確認の事実と別。失敗時はGameInstanceが保存待ちとして持ち、次の保存で書く。
		if (UBoarGameInstance* Instance = GetBoarGameInstance())
			Instance->SaveTutorialAcknowledged(TutorialId);
	}

	// 保存の通知（進行の変更）の中から同じ表示が終了・中断され、次の表示が始まっている場合がある。
	// そのときは新しい表示を誤って閉じないよう、ここでは何もしない（確認の記録は済んでいる）。
	if (Active.IsSet() && ActivePresentationHandle == PresentationHandle)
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
	// 終了通知の中から同じIDが新しく要求されていれば、そちらを残す。
	if (bRequeue && ActiveTutorialId != Interrupted.TutorialId && !IsQueued(Interrupted.TutorialId))
		Queue.Add(MoveTemp(Interrupted));

	// 表示要求の通知の中から戻された場合、同じPresentNextの中で出し直し続けないようにする。
	if (bRequeue && bPresenting)
		bStopPresenting = true;

	NotifyRequestQueued();
	return true;
}

void UBoarTutorialComponent::NotifyRequestQueued()
{
	// すぐに表示できず表示待ちに残った要求だけを知らせる（表示を始めた・破棄された要求では見張らない）。
	if (!Queue.IsEmpty())
		OnRequestQueued.Broadcast();
}

bool UBoarTutorialComponent::ReportPracticeCompleted(FName TutorialId)
{
	if (TutorialId.IsNone())
		return false;

	// 実際の成功は表示設定と無関係の事実なので、OFFでも記録する。開発時の表示確認の項目は保存しない。
	const bool bPreview = (Active.IsSet() && ActiveTutorialId == TutorialId && Active->PreviewDefinition)
		|| Queue.ContainsByPredicate([TutorialId](const FQueuedRequest& Queued) { return Queued.TutorialId == TutorialId && Queued.PreviewDefinition; });
	UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bSaved = !bPreview && Instance && Instance->SaveTutorialCompleted(TutorialId);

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
	RemoveInvalidRequests();

	if (!Active.IsSet())
		return;

	// 条件の実行中に表示中が入れ替わり得るため、確かめた表示と同じHandleのときだけ終える。
	const int32 Handle = ActivePresentationHandle;
	const FQueuedRequest Copy = Active.GetValue();
	if (!IsRequestValid(Copy) && Active.IsSet() && ActivePresentationHandle == Handle)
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
