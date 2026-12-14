#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "REBoarGetch.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageFlow/GameOverPresentationDirector.h"

UGameOverPresentationComponent::UGameOverPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

float UGameOverPresentationComponent::GetPresentationAge() const
{
	return Phase == EGameOverPresentationPhase::Idle || !GetWorld()
			? 0.f
			: float(GetWorld()->GetRealTimeSeconds() - StartRealTime);
}

bool UGameOverPresentationComponent::StartPresentation()
{
	// 多重起動防止：1回のGameOverで開始できるのは1度だけです。演出BP未設定なら呼び出し側が即時完了します。
	if (!bEnabled || !DirectorClass || Phase != EGameOverPresentationPhase::Idle)
		return false;

	auto* PC = GetLocalPresentationController();
	if (!PC)
		return false;

	const auto Spawn = SpawnDirector(DirectorClass, Director);
	// 中断を生成失敗として扱うと、呼び出し元が古い要求でゲーム進行を再開してしまう。
	if (Spawn == EBoarDirectorSpawn::Interrupted)
		return true;
	if (Spawn == EBoarDirectorSpawn::Failed)
		return false;

	Phase = EGameOverPresentationPhase::Playing;
	StartRealTime = GetWorld()->GetRealTimeSeconds();
	SetComponentTickEnabled(true);
	UE_LOG(LogREBoarGetch, Log, TEXT("[GameOver] 演出開始（%s）"), *GetNameSafe(DirectorClass));
	BeginPlayback(PC, this, Director, &UGameOverPresentationComponent::FinishFromDirector);
	return true;
}

void UGameOverPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                   FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 演出BPが完了報告しない・破棄された場合も必ずUIへ進めます（ヒットストップの影響を受けない実時間）。
	if (Phase == EGameOverPresentationPhase::Playing && (GetPresentationAge() >= SafetyTimeout || !IsValid(Director)))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GameOver] 演出がタイムアウトしたかDirectorが失われたため、GameOver UIを表示します。"));
		Finish();
	}
}

void UGameOverPresentationComponent::FinishFromDirector(TWeakObjectPtr<AGameOverPresentationDirector> Source)
{
	if (Source.IsValid() && Source.Get() == Director)
		Finish();
}

void UGameOverPresentationComponent::Finish()
{
	if (Phase != EGameOverPresentationPhase::Playing)
		return;

	Phase = EGameOverPresentationPhase::Finished;
	StopWatching(Director);
	UE_LOG(LogREBoarGetch, Log, TEXT("[GameOver] 演出終了（%.2f秒）"), GetPresentationAge());

	// 演出BPはUI表示中も残し、倒れた姿勢・カメラ・警告ラインを保持します（Level遷移で破棄）。
	if (auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		Mode-> CompleteStageEndPresentation();
}

void UGameOverPresentationComponent::NotifyGameOverUIShown()
{
	if (IsValid(Director))
		Director->HandleGameOverUIShown();
}

void UGameOverPresentationComponent::CancelPresentation()
{
	// 生成中はまだIdleの場合もあるため、必ず要求を無効化してから破棄する。
	Phase = EGameOverPresentationPhase::Idle;
	DestroyDirector(DetachDirector(Director));
}
