#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "REBoarGetch.h"
#include "Presentation/Common/BoarPresentationTiming.h"
#include "Capture/CapturePresentationComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageFlow/StageClearPresentationDirector.h"

UStageClearPresentationComponent::UStageClearPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UStageClearPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(false);
}

bool UStageClearPresentationComponent::StartPresentation(FName InFirstClearRewardCoinId)
{
	// 多重起動防止：1回のStageで開始できるのは1度だけです。演出BP未設定なら呼び出し側が即時完了します。
	if (!bEnabled || !DirectorClass || Phase != EStageClearPresentationPhase::Idle)
		return false;

	const auto* PC = GetLocalPresentationController();
	if (!PC || !IsValid(PC->GetPawn()))
		return false;

	Phase = EStageClearPresentationPhase::WaitingCapture;
	PhaseAge = TotalAge = 0.f;
	FirstClearRewardCoinId = InFirstClearRewardCoinId;
	SetComponentTickEnabled(true);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 演出を要求しました"));
	return true;
}

void UStageClearPresentationComponent::BeginDirector()
{
	auto* PC = GetLocalPresentationController();
	const auto Spawn = SpawnDirector(DirectorClass, Director);
	// 生成中に中断された要求からは、後続の処理を開始しない。
	if (Spawn == EBoarDirectorSpawn::Interrupted)
		return;
	if (Spawn == EBoarDirectorSpawn::Failed)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] 演出Directorを生成できないため、Resultを表示します。"));
		Finish();
		return;
	}

	Phase = EStageClearPresentationPhase::Playing;
	PhaseAge = 0.f;
	// 段階（MakePresentationSteps）を組む前に渡し、報酬がある時だけ降下演出の段階と後続の待ちを入れる。
	Director->SetFirstClearRewardCoin(FirstClearRewardCoinId);
	BeginPlayback(PC, this, Director, &UStageClearPresentationComponent::FinishFromDirector);
}

void UStageClearPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                     FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsPresentationActive())
		return;

	// ヒッチで大きく飛んでも演出の段階を飛ばさないよう、1フレームの進みを0.1秒までにする。
	const float Dt = FMath::Min(DeltaTime, BoarPresentationTiming::MaxFrameDeltaTime);
	TotalAge += Dt;
	PhaseAge += Dt;

	if (Phase == EStageClearPresentationPhase::WaitingCapture)
	{
		const auto* PC = GetLocalPresentationController();
		UCapturePresentationComponent* Capture = PC ? PC->CapturePresentation.Get() : nullptr;
		if (Capture && Capture->HasPendingCaptures() && PhaseAge < CaptureWaitTimeout)
			return;
		const uint64 Request = GetPresentationRevision();
		if (Capture && Capture->HasPendingCaptures())
			Capture->CancelPresentation();

		// 捕獲の確定通知でClear演出自体が中断されたら、Directorは起動しない。
		if (IsValid(this) && Request == GetPresentationRevision() && Phase == EStageClearPresentationPhase::WaitingCapture)
			BeginDirector();
		return;
	}

	// 演出BPが完了報告しない・Playerが消えた場合も、残りを省略してResultへ進めます。
	if (Phase == EStageClearPresentationPhase::Playing && (TotalAge > SafetyTimeout || !IsValid(Director)))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] 演出がタイムアウトしたかDirectorが失われたため、Resultを表示します。"));
		Finish();
	}
}

void UStageClearPresentationComponent::FinishFromDirector(TWeakObjectPtr<AStageClearPresentationDirector> Source)
{
	if (Source.IsValid() && Source.Get() == Director)
		Finish();
}

void UStageClearPresentationComponent::Finish()
{
	if (Phase != EStageClearPresentationPhase::WaitingCapture && Phase != EStageClearPresentationPhase::Playing)
		return;

	Phase = EStageClearPresentationPhase::Finished;
	StopWatching(Director);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 演出終了（%.2f秒）"), TotalAge);

	// 演出BPはResult表示中も残し、勝利カメラ・消失状態を保持します（Level遷移で破棄）。
	if (auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		Mode-> CompleteStageEndPresentation();
}

void UStageClearPresentationComponent::NotifyResultShown()
{
	if (IsValid(Director))
		Director->OnResultShown();
}

void UStageClearPresentationComponent::CancelPresentation()
{
	// 生成中はまだIdleの場合もあるため、必ず要求を無効化してから破棄する。
	Phase = EStageClearPresentationPhase::Idle;
	DestroyDirector(DetachDirector(Director));
}
