#include "Component/StageClearPresentationComponent.h"
#include "REBoarGetch.h"
#include "Presentation/BoarPresentationTiming.h"
#include "Component/CapturePresentationComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageClearPresentationDirector.h"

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

void UStageClearPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CancelPresentation();
	Super::EndPlay(Reason);
}

bool UStageClearPresentationComponent::StartPresentation()
{
	// 多重起動防止：1回のStageで開始できるのは1度だけです。演出BP未設定なら呼び出し側が即時完了します。
	if (!bEnabled || !DirectorClass || Phase != EStageClearPresentationPhase::Idle)
		return false;

	const auto* PC = Cast<ABoarPlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController() || !PC->GetPawn())
		return false;

	Phase = EStageClearPresentationPhase::WaitingCapture;
	PhaseAge = TotalAge = 0.f;
	SetComponentTickEnabled(true);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 演出を要求しました"));
	return true;
}

void UStageClearPresentationComponent::BeginDirector()
{
	auto* PC = Cast<ABoarPlayerController>(GetOwner());
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Director = PC
			? GetWorld()->SpawnActor<AStageClearPresentationDirector>(
				DirectorClass, FTransform::Identity, Params)
			: nullptr;

	if (!Director)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] 演出Directorを生成できないため、Resultを表示します。"));
		Finish();
		return;
	}

	Phase = EStageClearPresentationPhase::Playing;
	PhaseAge = 0.f;
	Director->BeginPresentation(PC, FSimpleDelegate::CreateUObject(
		this, &UStageClearPresentationComponent::FinishFromDirector, TWeakObjectPtr<AStageClearPresentationDirector>(Director.Get())));
}

void UStageClearPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                     FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ヒッチで大きく飛んでも演出の段階を飛ばさないよう、1フレームの進みを0.1秒までにする。
	const float Dt = FMath::Min(DeltaTime, BoarPresentationTiming::MaxFrameDeltaTime);
	TotalAge += Dt;
	PhaseAge += Dt;

	if (Phase == EStageClearPresentationPhase::WaitingCapture)
	{
		const auto* PC = Cast<ABoarPlayerController>(GetOwner());
		UCapturePresentationComponent* Capture = PC ? PC->CapturePresentation.Get() : nullptr;
		if (Capture && Capture->HasPendingCaptures() && PhaseAge < CaptureWaitTimeout)
			return;
		if (Capture && Capture->HasPendingCaptures())
			Capture->CancelPresentation();

		// 捕獲の確定通知でClear演出自体が中断されたら、Directorは起動しない。
		if (Phase == EStageClearPresentationPhase::WaitingCapture)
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
	SetComponentTickEnabled(false);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 演出終了（%.2f秒）"), TotalAge);

	// 演出BPはResult表示中も残し、勝利カメラ・消失状態を保持します（Level遷移で破棄）。
	if (auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		Mode -> CompleteStageEndPresentation();
}

void UStageClearPresentationComponent::NotifyResultShown()
{
	if (IsValid(Director))
		Director->OnResultShown();
}

void UStageClearPresentationComponent::CancelPresentation()
{
	if (Phase == EStageClearPresentationPhase::Idle)
		return;

	AStageClearPresentationDirector* CancelledDirector = Director;
	// EndPlayの同期処理から完了が届いても無視できるよう、破棄の前に演出との関連を外します。
	Director = nullptr;
	Phase = EStageClearPresentationPhase::Idle;
	SetComponentTickEnabled(false);

	if (IsValid(CancelledDirector))
		CancelledDirector->Destroy();
}
