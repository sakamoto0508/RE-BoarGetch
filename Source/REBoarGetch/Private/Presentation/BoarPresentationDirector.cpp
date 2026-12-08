#include "Presentation/BoarPresentationDirector.h"
#include "REBoarGetch.h"
#include "Presentation/BoarPresentationTiming.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"

ABoarPresentationDirector::ABoarPresentationDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);
}

void ABoarPresentationDirector::BeginPresentation(ABoarPlayerController* InController, FSimpleDelegate InOnFinished)
{
	Controller = InController;
	OnFinished = MoveTemp(InOnFinished);
	LastRealTime = GetWorld()->GetRealTimeSeconds();
	NativePresentationStarted();
	// C++側の開始失敗で既に完了・破棄された場合、BPで演出を起動し直さない。
	if (!bFinished && IsValid(this) && !IsActorBeingDestroyed())
		OnPresentationStarted();
}

void ABoarPresentationDirector::FinishPresentation()
{
	if (bFinished)
		return;

	// 完了通知で所有側の処理が再入しても、同じ演出の完了を再通知しない。
	bFinished = true;
	UE_LOG(LogREBoarGetch, Log, TEXT("[Presentation] %s 終了（%.2f秒）"), *GetClass()->GetName(), Age);
	// コールバックはこの関数だけが所有し、通知中にDirectorが破棄されても実行中のDelegateを保ちます。
	FSimpleDelegate Completion = MoveTemp(OnFinished);
	OnFinished.Unbind();
	Completion.ExecuteIfBound();
}

ABoarPlayerController* ABoarPresentationDirector::GetPresentationController() const
{
	return Controller.Get();
}

ABoarPlayerCharacter* ABoarPresentationDirector::GetPresentationPlayer() const
{
	return Controller.IsValid() ? Cast<ABoarPlayerCharacter>(Controller->GetPawn()) : nullptr;
}

void ABoarPresentationDirector::PlayPresentationSound(USoundBase* Sound, float Pitch)
{
	if (Sound && GetGameInstance())
		if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>()) Audio->PlaySoundEffect2D(
			this, Sound, 1.f, Pitch);
}

void ABoarPresentationDirector::PlayPresentationBGM(USoundBase* Music, float FadeInTime)
{
	if (Music && GetGameInstance())
		if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>()) Audio->PlayBGM(
			this, Music, FadeInTime, true);
}

void ABoarPresentationDirector::StopStageBGM(float FadeOutTime)
{
	if (GetGameInstance())
		if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->StopBGM(FadeOutTime);
}

void ABoarPresentationDirector::SetPlayerHUDHidden(bool bHideHUD)
{
	if (Controller.IsValid())
		Controller->SetPlayerHUDHidden(bHideHUD);
}

void ABoarPresentationDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetRealTimeSeconds();

	// ヒッチやブレークポイントで大きく飛んでも、演出が1フレームで進みすぎないよう0.1秒で打ち切る。
	const float Dt = FMath::Clamp(float(Now - LastRealTime), 0.f, BoarPresentationTiming::MaxFrameDeltaTime);
	LastRealTime = Now;
	Age += Dt;
	TickPresentation(Dt);
}
