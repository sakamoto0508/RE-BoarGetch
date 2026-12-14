#include "Presentation/StageFlow/LobbyArrivalPresentationDirector.h"

#include "REBoarGetch.h"
#include "Player/BoarPlayerCharacter.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"

#include "ACFTransitionSubsystem.h"
#include "Components/CapsuleComponent.h"

ALobbyArrivalPresentationDirector::ALobbyArrivalPresentationDirector()
{
	// どちらも 転送0.7秒（収束0.3秒・輪郭形成0.25秒・フラッシュと実体化0.15秒）＋残留0.5秒 ＝ 1.2秒。区切りは DA_PlayerTransfer の Timing。
	FromTitleTiming.TransferDuration = .7f;
	FromTitleTiming.SettleDuration = .5f;
	FromStageTiming.TransferDuration = .7f;
	FromStageTiming.SettleDuration = .5f;
}

void ALobbyArrivalPresentationDirector::BeginPlay()
{
	Super::BeginPlay();

	if (!TransferProfile)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[LobbyArrival] %s: TransferProfile が未設定です。転送演出を省きます。"), *GetName());
}

void ALobbyArrivalPresentationDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// 中断（Level遷移・PIE終了・タイムアウト）でも、Playerの見た目を通常へ戻しVFXを残さない。完了の通知はしない。
	Materialization.DestroyVFX();
	Materialization.RestoreVisuals();
	Super::EndPlay(Reason);
}

const FLobbyArrivalTiming& ALobbyArrivalPresentationDirector::GetTiming() const
{
	return Source == ELobbyArrivalSource::Stage ? FromStageTiming : FromTitleTiming;
}

bool ALobbyArrivalPresentationDirector::IsLevelTransitionActive() const
{
	const UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this);
	return Transitions && Transitions->IsTransitionActive();
}

void ALobbyArrivalPresentationDirector::NativePresentationStarted()
{
	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player || !TransferProfile)
	{
		// 見せるものが無ければ待たずに完了し、操作をすぐ解放する。
		CompleteArrival();
		return;
	}

	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	PlayerFoot = Player->GetActorLocation() - FVector(0, 0, Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.f);

	// 遷移の画面効果が開いた瞬間にPlayerが既に立っていると転送に見えないため、待機中から隠しておく。
	Materialization.HidePlayer(Player, TransferProfile);
	SetPhase(ELobbyArrivalPhase::WaitingTransition);
	UE_LOG(LogREBoarGetch, Log, TEXT("[LobbyArrival] 開始 Source=%s 転送%.2f秒＋余韻%.2f秒"), *UEnum::GetValueAsString(Source),
		GetTiming().TransferDuration, GetTiming().SettleDuration);
}

void ALobbyArrivalPresentationDirector::SetPhase(ELobbyArrivalPhase NewPhase)
{
	if (Phase == NewPhase && NewPhase != ELobbyArrivalPhase::WaitingTransition)
		return;

	Phase = NewPhase;
	OnArrivalPhaseChanged(NewPhase);
}

void ALobbyArrivalPresentationDirector::TickPresentation(float RealDeltaSeconds)
{
	if (Phase == ELobbyArrivalPhase::Finished)
		return;

	const FLobbyArrivalTiming& Timing = GetTiming();
	if (Phase == ELobbyArrivalPhase::WaitingTransition)
	{
		// Map読み込み・遷移の画面効果が終わるまで時間を進めない（覆われたまま実体化が終わらないように）。
		if (IsLevelTransitionActive())
			return;

		ArrivalTime = 0.f;
		SetPhase(ELobbyArrivalPhase::Transfer);
		if (IsActorBeingDestroyed())
			return;

		PlayPresentationSound(TransferProfile->StartSound);
		Materialization.BeginTransfer(this, PlayerFoot, Timing.TransferDuration);
	}
	else
	{
		ArrivalTime += RealDeltaSeconds;
	}

	// 長いフレームで転送区間を飛び越えても、実体化（SE・発光）を1回通ってから余韻へ進める。
	const float Alpha = FMath::Clamp(ArrivalTime / Timing.TransferDuration, 0.f, 1.f);
	if (Materialization.Update(this, Alpha))
		PlayPresentationSound(TransferProfile->MaterializeSound);

	if (Phase == ELobbyArrivalPhase::Transfer && ArrivalTime >= Timing.TransferDuration)
	{
		// 実体化を終えた。残留区間で発光と残留粒子を引いていき、完了時に元の見た目へ戻す。
		SetPhase(ELobbyArrivalPhase::Settle);
		if (IsActorBeingDestroyed())
			return;
	}

	if (Phase == ELobbyArrivalPhase::Settle)
		Materialization.UpdateAfterglow(Timing.SettleDuration > 0.f ? (ArrivalTime - Timing.TransferDuration) / Timing.SettleDuration : 1.f);

	if (ArrivalTime >= Timing.TransferDuration + Timing.SettleDuration)
		CompleteArrival();
}

void ALobbyArrivalPresentationDirector::CompleteArrival()
{
	if (Phase == ELobbyArrivalPhase::Finished)
		return;

	Materialization.RestoreVisuals();
	Materialization.DestroyVFX();

	// BP通知から中断された場合は、完了を通知しない。
	SetPhase(ELobbyArrivalPhase::Finished);
	if (IsActorBeingDestroyed())
		return;

	FinishPresentation();
	Destroy();
}
