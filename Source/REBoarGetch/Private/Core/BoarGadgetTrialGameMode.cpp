#include "Core/BoarGadgetTrialGameMode.h"
#include "REBoarGetch.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Core/BoarCaptureResolution.h"
#include "Core/BoarGameInstance.h"
#include "Player/BoarPlayerController.h"
#include "Stage/NetPracticeBoar.h"
#include "Stage/StageRunData.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"

ABoarGadgetTrialGameMode::ABoarGadgetTrialGameMode()
{
	bGadgetTest = true;
}

void ABoarGadgetTrialGameMode::RegisterPendingCapture(ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	(void)bStartsNewCaptureUse;
	// 練習用Dummyは自前で復元する（収容しない）。本物のBoarだけを演出完了まで確定待ちにする。
	if (!IsValid(Boar) || !Boar->IsCaptured() || Boar->IsA<ANetPracticeBoar>() || HandledCapturedBoars.Contains(Boar))
		return;
	// 二重登録では期限を延ばさない（最初の登録から上限時間で必ず確定させる）。
	if (PendingCapturedBoars.Contains(Boar))
		return;

	PendingCapturedBoars.Add(Boar, GetWorld()->GetTimeSeconds() + PendingCaptureTimeoutSeconds);
	SchedulePendingTimeout();
}

TArray<ABoarBase*> ABoarGadgetTrialGameMode::CompletePendingCaptures(const TArray<TWeakObjectPtr<ABoarBase>>& Boars)
{
	TArray<ABoarBase*> Confirmed;

	for (const TWeakObjectPtr<ABoarBase>& Boar : Boars)
	{
		if (PendingCapturedBoars.Remove(Boar) == 0)
			continue;
		if (ConfirmCapture(Boar.Get()))
			Confirmed.Add(Boar.Get());
	}

	return Confirmed;
}

void ABoarGadgetTrialGameMode::DiscardPendingCapture(const TWeakObjectPtr<ABoarBase>& Boar)
{
	PendingCapturedBoars.Remove(Boar);
}

void ABoarGadgetTrialGameMode::ConfirmCaptureWithoutPresentation(ABoarBase* Boar, bool bStartsNewCaptureUse)
{
	(void)bStartsNewCaptureUse;
	// 演出を再生できなかった捕獲は、この時点が収容の確定。
	ConfirmCapture(Boar);
}

bool ABoarGadgetTrialGameMode::IsCapturePending(const ABoarBase* Boar) const
{
	return PendingCapturedBoars.Contains(TWeakObjectPtr<ABoarBase>(const_cast<ABoarBase*>(Boar)));
}

bool ABoarGadgetTrialGameMode::ConfirmCapture(ABoarBase* Boar)
{
	if (!IsValid(Boar) || !Boar->IsCaptured() || Boar->IsA<ANetPracticeBoar>() || HandledCapturedBoars.Contains(Boar))
		return false;

	PendingCapturedBoars.Remove(Boar);
	HandledCapturedBoars.Add(Boar);

	// 収容先の選び方・収容処理は通常Stageと共通。Runは本編の保存へ渡さない使い捨てで、回復アイテムも出さない。
	FStageRunData DiscardedRun;
	BoarCaptureResolution::Resolve(GetWorld(), Boar, DiscardedRun, nullptr, 0.f);
	EvaluateTrialCompletion(Boar);
	return true;
}

void ABoarGadgetTrialGameMode::EvaluateTrialCompletion(const ABoarBase* Boar)
{
	if (bTrialCompleted || !IsValid(Boar))
		return;

	// 捕獲しただけでは完了にしない。檻に入ったことを確認できた時点が試用完了。
	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
	{
		if (It->IsBoarHoused(Boar))
		{
			CompleteTrial();
			return;
		}
	}
}

void ABoarGadgetTrialGameMode::CompleteTrial()
{
	bTrialCompleted = true;
	UE_LOG(LogREBoarGetch, Log, TEXT("[GadgetTrial] 試験用Cageへの収容を確認しました。試用完了: %s"), *TrialCompletedId.ToString());

	auto* PC = Cast<ABoarPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);

	// 完了済みIDはTutorial進捗基盤で保存する（自動表示OFFでも記録される）。失敗しても今回の完了通知・帰還は妨げない。
	if (PC && PC->Tutorial)
		bTrialCompletionSaved = PC->Tutorial->ReportPracticeCompleted(TrialCompletedId);
	else if (auto* Instance = GetGameInstance<UBoarGameInstance>())
		bTrialCompletionSaved = Instance->SaveTutorialCompleted(TrialCompletedId);

	if (!bTrialCompletionSaved)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GadgetTrial] 試用完了 %s をディスクへ保存できませんでした。今回の入場では完了として扱い、次の保存で再試行します。"),
			*TrialCompletedId.ToString());

	// 通知はTutorialの表示設定と無関係の達成通知。ゲームは止めず、自動帰還もしない。
	if (PC && PC->TutorialPresenter)
		PC->TutorialPresenter->PresentNotice(CompletedHeader, CompletedMessage, CompletedNoticeSeconds, CompletedSound);

	OnTrialCompleted.Broadcast();
}

void ABoarGadgetTrialGameMode::SchedulePendingTimeout()
{
	UWorld* World = GetWorld();
	if (!World || PendingCapturedBoars.IsEmpty())
		return;

	double Earliest = TNumericLimits<double>::Max();
	for (const TPair<TWeakObjectPtr<ABoarBase>, double>& Pending : PendingCapturedBoars)
		Earliest = FMath::Min(Earliest, Pending.Value);

	// 期限を過ぎてから最初のTimerで確定する。ゲーム時間なのでPause中は進まない（通常Stageと同じ）。
	constexpr float MinDelay = 0.01f;
	const float Delay = FMath::Max(MinDelay, static_cast<float>(Earliest - World->GetTimeSeconds()));
	World->GetTimerManager().SetTimer(PendingTimeoutHandle, this, &ABoarGadgetTrialGameMode::ConfirmExpiredPendingCaptures, Delay, false);
}

void ABoarGadgetTrialGameMode::ConfirmExpiredPendingCaptures()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	TArray<TWeakObjectPtr<ABoarBase>> Expired;

	for (const TPair<TWeakObjectPtr<ABoarBase>, double>& Pending : PendingCapturedBoars)
		if (Pending.Value <= Now)
			Expired.Add(Pending.Key);

	if (!Expired.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GadgetTrial] 捕獲演出から%.1f秒以内に完了通知が届かなかったため、%d体の捕獲を確定します。"),
			PendingCaptureTimeoutSeconds, Expired.Num());
		CompletePendingCaptures(Expired);
	}

	SchedulePendingTimeout();
}

void ABoarGadgetTrialGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Level遷移で確定待ちを持ち越さない（次の入場はBoar・Cageを含めて作り直される）。
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(PendingTimeoutHandle);
	PendingCapturedBoars.Reset();
	HandledCapturedBoars.Reset();
	Super::EndPlay(EndPlayReason);
}
