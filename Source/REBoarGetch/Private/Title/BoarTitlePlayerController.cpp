#include "Title/BoarTitlePlayerController.h"

#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "Stage/BoarLevelTransitionLibrary.h"
#include "Presentation/LobbyArrivalTypes.h"
#include "TimerManager.h"
#include "UI/BoarTitleWidget.h"
#include "UI/BoarUIInput.h"

namespace
{
	/** 起動直後に画面を覆う色。イントロの最初の描画まで、Controllerの既定カメラの絵を見せない。 */
	const FLinearColor StartupCoverColor = FLinearColor::Black;
	/** 画面を完全に覆うフェード量。 */
	constexpr float FullyCovered = 1.f;
	/** 画面を覆わないフェード量。 */
	constexpr float Uncovered = 0.f;

	/** SequenceがこのSoft参照のSequenceを持つか（Sequenceを読み込まずにPathで比べる）。 */
	bool UsesSequence(const ALevelSequenceActor& Actor, const TSoftObjectPtr<ULevelSequence>& Sequence)
	{
		const ULevelSequence* Assigned = Actor.GetSequence();
		return Assigned && !Sequence.IsNull() && FSoftObjectPath(Assigned) == Sequence.ToSoftObjectPath();
	}
}

ABoarTitlePlayerController::ABoarTitlePlayerController()
{
	// タイトルはPRESS STARTの名前どおり、ゲームパッドのSTART（OPTIONS）でも開始できるようにする。
	AdditionalStartKeys.Add(EKeys::Gamepad_Special_Right);
}

void ABoarTitlePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
		return;

	// 入力はControllerのInputKeyだけで受ける。WidgetへFocusを渡さないので、クリックやAlt+Tabでも受付先を失わない。
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);

	if (PlayerCameraManager)
		PlayerCameraManager->SetManualCameraFade(FullyCovered, StartupCoverColor, false);

	if (TitleWidgetClass)
	{
		TitleWidget = CreateWidget<UBoarTitleWidget>(this, TitleWidgetClass);
		if (TitleWidget)
		{
			TitleWidget->OnLogoEntranceFinished.AddUObject(this, &ABoarTitlePlayerController::HandleLogoEntranceFinished);
			TitleWidget->AddToViewport();
		}
	}
	else
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Title] %s: TitleWidgetClassが未設定のため、ロゴとPRESS STARTを表示できません。"), *GetNameSafe(GetClass()));
	}

	ResolveSequenceActors();
	IntroStartTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ABoarTitlePlayerController::StartIntro);
}

void ABoarTitlePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(IntroStartTimer);
	UnbindIntroUpdate();

	if (IntroActor)
	{
		if (ULevelSequencePlayer* IntroPlayer = IntroActor->GetSequencePlayer())
			IntroPlayer->OnFinished.RemoveDynamic(this, &ABoarTitlePlayerController::HandleIntroFinished);
	}

	if (TitleWidget)
	{
		TitleWidget->OnLogoEntranceFinished.RemoveAll(this);
		TitleWidget->RemoveFromParent();
		TitleWidget = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ABoarTitlePlayerController::ResolveSequenceActors()
{
	for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
	{
		if (!IntroActor && UsesSequence(**It, IntroSequence))
			IntroActor = *It;
		else if (!BackgroundLoopActor && UsesSequence(**It, BackgroundLoopSequence))
			BackgroundLoopActor = *It;
	}

	if (!IntroActor)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Title] イントロ %s を再生するLevelSequenceActorがMapにありません。イントロを省略します。"), *IntroSequence.ToString());

	if (!BackgroundLoopActor)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Title] 背景ループ %s を再生するLevelSequenceActorがMapにありません。"), *BackgroundLoopSequence.ToString());

	ULevelSequencePlayer* IntroPlayer = IntroActor ? IntroActor->GetSequencePlayer() : nullptr;
	if (!IntroPlayer)
		return;

	IntroPlayer->OnFinished.AddUniqueDynamic(this, &ABoarTitlePlayerController::HandleIntroFinished);
	IntroUpdateHandle = IntroPlayer->OnSequenceUpdated().AddUObject(this, &ABoarTitlePlayerController::HandleIntroUpdated);

	// Marked FrameはTick Resolutionで保存されている。更新通知の時刻（Playerの入力Frame Rate）へ変換して比べる。
	const ULevelSequence* Sequence = IntroActor->GetSequence();
	const UMovieScene* Scene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!Scene)
		return;

	for (const FMovieSceneMarkedFrame& Marker : Scene->GetMarkedFrames())
	{
		if (Marker.Label == LogoMarkerLabel)
		{
			LogoMarkerTime = FFrameRate::TransformTime(FFrameTime(Marker.FrameNumber), Scene->GetTickResolution(), IntroPlayer->GetFrameRate());
			break;
		}
	}

	if (!LogoMarkerTime.IsSet())
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Title] イントロにMarked Frame '%s' がありません。ロゴはイントロ終了時に表示します。"), *LogoMarkerLabel);
}

void ABoarTitlePlayerController::StartIntro()
{
	if (!Flow.BeginIntro())
		return;

	ULevelSequencePlayer* IntroPlayer = IntroActor ? IntroActor->GetSequencePlayer() : nullptr;
	if (!IntroPlayer)
	{
		RevealTitle();
		return;
	}

	// Mapの設定でAuto Playにされていても、必ず先頭から1回だけ再生する。
	IntroPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(0), EUpdatePositionMethod::Jump));
	IntroPlayer->Play();
}

void ABoarTitlePlayerController::HandleIntroUpdated(const UMovieSceneSequencePlayer& SequencePlayer, FFrameTime CurrentTime, FFrameTime PreviousTime)
{
	(void)SequencePlayer;
	(void)PreviousTime;

	// 最初に評価された時点でカメラがイントロへ切り替わっているので、覆いを外す。
	RemoveStartupCover();

	// 固定時間ではなくSequenceの再生位置で判断する。処理落ち・スキップでMarked Frameを飛び越えても表示する。
	if (LogoMarkerTime.IsSet() && CurrentTime >= LogoMarkerTime.GetValue())
		StartLogoEntrance();
}

void ABoarTitlePlayerController::HandleIntroFinished()
{
	RevealTitle();
}

void ABoarTitlePlayerController::RevealTitle()
{
	RemoveStartupCover();

	if (Flow.RequestBackgroundLoop())
		StartBackgroundLoop();

	StartLogoEntrance();
	TryEnterWaitingForInput();
}

void ABoarTitlePlayerController::StartBackgroundLoop()
{
	if (ULevelSequencePlayer* IntroPlayer = IntroActor ? IntroActor->GetSequencePlayer() : nullptr)
	{
		// スキップでも自然終了と同じ最終フレームの状態にそろえる。先に完了通知を外し、最終フレームへの移動で再度通知させない。
		IntroPlayer->OnFinished.RemoveDynamic(this, &ABoarTitlePlayerController::HandleIntroFinished);
		UnbindIntroUpdate();
		IntroPlayer->Pause();

		// 終端は排他的なので、最後に表示されるフレームへ移す。Jumpなので途中の音・イベントは発生しない。
		const FFrameTime LastFrame = IntroPlayer->GetEndTime().Time - FFrameTime(1);
		if (IntroPlayer->GetCurrentTime().Time < LastFrame)
			IntroPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(LastFrame, EUpdatePositionMethod::Jump));

		// Pause At Endで止まったままだと評価が続き、背景ループと同じActorを動かして位置・向きが平均されるので止める。
		// 止めた直後に背景ループを先頭へJumpして同じフレームで評価し直すため、カメラ・キャラクターが元の配置に戻って見えることはない。
		IntroPlayer->Stop();
	}

	ULevelSequencePlayer* LoopPlayer = BackgroundLoopActor ? BackgroundLoopActor->GetSequencePlayer() : nullptr;
	if (!LoopPlayer)
		return;

	LoopPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(0), EUpdatePositionMethod::Jump));
	LoopPlayer->Play();
}

void ABoarTitlePlayerController::StartLogoEntrance()
{
	if (!Flow.RequestLogo())
		return;

	if (LogoEntranceSound)
	{
		if (UBoarAudioManagerSubsystem* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
			Audio->PlaySoundEffect2D(this, LogoEntranceSound);
	}

	if (TitleWidget)
	{
		TitleWidget->PlayLogoEntrance();
		return;
	}

	// Widgetが無くても入力待ちへ進めるよう、ロゴは表示済みとして扱う。
	HandleLogoEntranceFinished();
}

void ABoarTitlePlayerController::HandleLogoEntranceFinished()
{
	Flow.NotifyLogoEntranceFinished();
	TryEnterWaitingForInput();
}

void ABoarTitlePlayerController::TryEnterWaitingForInput()
{
	if (!Flow.TryEnterWaitingForInput())
		return;

	if (TitleWidget)
		TitleWidget->ShowPressStart();
}

bool ABoarTitlePlayerController::IsStartKey(const FKey& Key) const
{
	return BoarUIInput::IsConfirm(Key) || AdditionalStartKeys.Contains(Key);
}

bool ABoarTitlePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (!IsStartKey(Params.Key))
		return Super::InputKey(Params);

	// 押した瞬間だけを使う。長押しのRepeatや離した通知で、スキップから遷移へ続けて進めない。
	if (Params.Event == IE_Pressed)
		HandleConfirmPressed();

	return true;
}

void ABoarTitlePlayerController::HandleConfirmPressed()
{
	switch (Flow.HandleConfirm())
	{
	case EBoarTitleConfirmResult::SkipIntro:
		RevealTitle();
		break;
	case EBoarTitleConfirmResult::StartTransition:
		BeginLobbyTransition();
		break;
	default:
		break;
	}
}

void ABoarTitlePlayerController::BeginLobbyTransition()
{
	UBoarAudioManagerSubsystem* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;

	if (LobbyLevel.IsNull() || !FPackageName::DoesPackageExist(LobbyLevel.ToSoftObjectPath().GetLongPackageName()))
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Title] %s: LobbyLevel '%s' が未設定か存在しないため、遷移を中止して入力待ちへ戻ります。"),
			*GetNameSafe(GetClass()), *LobbyLevel.ToString());
		Flow.CancelTransition();
		if (Audio)
			Audio->PlayUISound(this, EBoarUISound::Reject);
		return;
	}

	if (Audio)
		Audio->PlayUISound(this, EBoarUISound::Confirm);

	if (TitleWidget)
		TitleWidget->PlayPressStartAccepted();

	// 画面を覆う演出・入力ロック・同じLevelからの二重遷移防止・ACFが無いときの直接遷移は既存の遷移処理が担う。
	// 背景ループとタイトル用の音は、覆い終わった後のLevel破棄でLevelと一緒に止まる（覆う途中で止めると絵が止まって見える）。
	// ロビー側でタイトルからの入場の転送演出を再生させる。
	UBoarLevelTransitionLibrary::OpenLevelBySoftObjectPtrWithTransition(this, LobbyLevel, EBoarLevelTransitionStyle::Menu, true,
		BoarLobbyArrival::MakeTravelOptions(ELobbyArrivalSource::Title));
}

void ABoarTitlePlayerController::RemoveStartupCover()
{
	if (bStartupCoverRemoved)
		return;

	bStartupCoverRemoved = true;
	if (PlayerCameraManager)
		PlayerCameraManager->StartCameraFade(FullyCovered, Uncovered, StartupFadeInSeconds, StartupCoverColor, false, false);
}

void ABoarTitlePlayerController::UnbindIntroUpdate()
{
	if (!IntroUpdateHandle.IsValid())
		return;

	if (ULevelSequencePlayer* IntroPlayer = IntroActor ? IntroActor->GetSequencePlayer() : nullptr)
		IntroPlayer->OnSequenceUpdated().Remove(IntroUpdateHandle);

	IntroUpdateHandle.Reset();
}
