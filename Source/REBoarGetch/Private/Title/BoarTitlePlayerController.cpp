#include "Title/BoarTitlePlayerController.h"

#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/BoarGameInstance.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "Stage/BoarLevelTransitionLibrary.h"
#include "Presentation/StageFlow/LobbyArrivalTypes.h"
#include "TimerManager.h"
#include "UI/Common/BoarConfirmationWidget.h"
#include "UI/Menu/BoarControlsWidget.h"
#include "UI/Menu/BoarTitleOptionsWidget.h"
#include "UI/Menu/BoarTitleWidget.h"
#include "UI/Common/BoarUIInput.h"
#include "UI/Common/BoarUILayers.h"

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
	OptionsKeys = {EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_Special_Left, EKeys::M};
}

void ABoarTitlePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
		return;

	// イントロ中の入力はControllerのInputKeyだけで受ける。WidgetへFocusを渡さないので、クリックやAlt+Tabでも受付先を失わない。
	ApplyGameInputMode();

	if (PlayerCameraManager)
		PlayerCameraManager->SetManualCameraFade(FullyCovered, StartupCoverColor, false);

	if (TitleWidgetClass)
	{
		TitleWidget = CreateWidget<UBoarTitleWidget>(this, TitleWidgetClass);
		if (TitleWidget)
		{
			TitleWidget->OnLogoEntranceFinished.AddUObject(this, &ABoarTitlePlayerController::HandleLogoEntranceFinished);
			TitleWidget->OnOptionsButtonClicked.AddUObject(this, &ABoarTitlePlayerController::ToggleOptions);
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

	RemoveDialog();
	CloseControls(true);
	if (OptionsWidget)
	{
		OptionsWidget->OnResetRequested.RemoveAll(this);
		OptionsWidget->OnControlsRequested.RemoveAll(this);
		OptionsWidget->RemoveFromParent();
		OptionsWidget = nullptr;
	}

	if (TitleWidget)
	{
		TitleWidget->OnLogoEntranceFinished.RemoveAll(this);
		TitleWidget->OnOptionsButtonClicked.RemoveAll(this);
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

	// 右上のボタンをマウスで押せるようにする。
	ApplyMenuInputMode();
}

bool ABoarTitlePlayerController::IsStartKey(const FKey& Key) const
{
	return BoarUIInput::IsConfirm(Key) || AdditionalStartKeys.Contains(Key);
}

bool ABoarTitlePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Event == IE_Pressed)
		bLastInputGamepad = Params.Key.IsGamepadKey();

	// オプション表示中のキーは、開始入力にも既定の操作にも渡さない。
	if (Flow.IsOptionsActive())
	{
		if (Params.Event == IE_Pressed)
			HandleOptionsKey(Params.Key);

		return true;
	}

	if (OptionsKeys.Contains(Params.Key))
	{
		if (Params.Event == IE_Pressed)
			ToggleOptions();

		return true;
	}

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

	ApplyGameInputMode();

	if (TitleWidget)
		TitleWidget->PlayPressStartAccepted();

	// 画面を覆う演出・入力ロック・同じLevelからの二重遷移防止・ACFが無いときの直接遷移は既存の遷移処理が担う。
	// 背景ループとタイトル用の音は、覆い終わった後のLevel破棄でLevelと一緒に止まる（覆う途中で止めると絵が止まって見える）。
	// ロビー側でタイトルからの入場の転送演出を再生させる。
	UBoarLevelTransitionLibrary::OpenLevelBySoftObjectPtrWithTransition(this, LobbyLevel, EBoarLevelTransitionStyle::Menu, true,
		BoarLobbyArrival::MakeTravelOptions(ELobbyArrivalSource::Title));
}

void ABoarTitlePlayerController::ApplyMenuInputMode()
{
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
}

void ABoarTitlePlayerController::ApplyGameInputMode()
{
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void ABoarTitlePlayerController::ToggleOptions()
{
	if (Flow.GetState() == EBoarTitleState::Options)
	{
		CloseOptions();
		return;
	}

	if (!OptionsWidgetClass)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Title] %s: OptionsWidgetClassが未設定のため、オプションを開けません。"), *GetNameSafe(GetClass()));
		return;
	}

	if (!Flow.OpenOptions())
		return;

	if (!OptionsWidget)
	{
		OptionsWidget = CreateWidget<UBoarTitleOptionsWidget>(this, OptionsWidgetClass);
		OptionsWidget->OnResetRequested.AddUObject(this, &ABoarTitlePlayerController::HandleResetRequested);
		OptionsWidget->OnControlsRequested.AddUObject(this, &ABoarTitlePlayerController::OpenControls);
		OptionsWidget->AddToViewport(BoarUILayer::Menu);
	}

	PlayUISound(EBoarUISound::Open);
	OptionsWidget->OpenPanel();
}

void ABoarTitlePlayerController::CloseOptions()
{
	if (!Flow.CloseOptions())
		return;

	PlayUISound(EBoarUISound::Close);
	if (OptionsWidget)
		OptionsWidget->ClosePanel();

	// 閉じたパネルにFocusが残ると、次の決定キーがPRESS STARTへ届かない。
	UWidgetBlueprintLibrary::SetFocusToGameViewport();
}

void ABoarTitlePlayerController::OpenControls(UWidget* ReturnFocus, bool bGamepad)
{
	if (!ControlsWidgetClass)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Title] %s: ControlsWidgetClassが未設定のため、操作一覧を開けません。"), *GetNameSafe(GetClass()));
		return;
	}
	if (!OptionsWidget || !Flow.OpenControls())
		return;

	ControlsWidget = CreateWidget<UBoarControlsWidget>(this, ControlsWidgetClass);
	if (!ControlsWidget)
	{
		Flow.CloseControls();
		return;
	}

	ControlsReturnFocus = ReturnFocus;
	// パネルは隠して無効にし、ゲームパッドの移動で背後の項目へFocusが移らないようにする（閉じたら同じ項目へ戻す）。
	OptionsWidget->SetIsEnabled(false);
	OptionsWidget->SetVisibility(ESlateVisibility::Collapsed);
	ControlsWidget->OnClosed.AddUniqueDynamic(this, &ABoarTitlePlayerController::HandleControlsClosed);
	ControlsWidget->AddToViewport(BoarUILayer::Confirmation);
	ControlsWidget->Open(bGamepad);
	ControlsWidget->SetKeyboardFocus();
	PlayUISound(EBoarUISound::Open);
}

void ABoarTitlePlayerController::HandleControlsClosed() { CloseControls(false); }

void ABoarTitlePlayerController::CloseControls(bool bImmediate)
{
	if (!ControlsWidget)
		return;

	ControlsWidget->OnClosed.RemoveAll(this);
	ControlsWidget->Dismiss(bImmediate);
	ControlsWidget = nullptr;
	if (!Flow.CloseControls() || bImmediate)
	{
		ControlsReturnFocus = nullptr;
		return;
	}

	PlayUISound(EBoarUISound::Cancel);
	if (OptionsWidget)
	{
		OptionsWidget->SetIsEnabled(true);
		OptionsWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		if (IsValid(ControlsReturnFocus))
			ControlsReturnFocus->SetKeyboardFocus();
		else
			OptionsWidget->FocusInitialChoice();
	}
	ControlsReturnFocus = nullptr;
}

void ABoarTitlePlayerController::HandleResetRequested()
{
	if (!Flow.OpenResetConfirm())
		return;

	if (!ShowDialog(ResetConfirmWidgetClass))
	{
		// 確認できないまま削除へ進ませない。
		Flow.CancelResetConfirm();
		PlayUISound(EBoarUISound::Reject);
		return;
	}

	DialogWidget->OnDecision.AddUniqueDynamic(this, &ABoarTitlePlayerController::HandleResetDecision);
	PlayUISound(EBoarUISound::Open);
}

void ABoarTitlePlayerController::HandleResetDecision(bool bConfirmed)
{
	if (!bConfirmed)
	{
		if (Flow.CancelResetConfirm())
		{
			PlayUISound(EBoarUISound::Cancel);
			ReturnToOptions();
		}
		return;
	}

	if (!Flow.BeginReset())
		return;

	UBoarGameInstance* GameInstance = GetGameInstance<UBoarGameInstance>();
	const bool bSucceeded = GameInstance && GameInstance->ResetProgress();
	Flow.FinishReset();

	PlayUISound(bSucceeded ? EBoarUISound::Confirm : EBoarUISound::Reject);
	if (ShowDialog(bSucceeded ? ResetSucceededWidgetClass : ResetFailedWidgetClass))
		DialogWidget->OnDecision.AddUniqueDynamic(this, &ABoarTitlePlayerController::HandleResetResultClosed);
	else
		HandleResetResultClosed(false);
}

void ABoarTitlePlayerController::HandleResetResultClosed(bool bConfirmed)
{
	(void)bConfirmed;

	if (!Flow.CloseResetResult())
		return;

	PlayUISound(EBoarUISound::Close);
	ReturnToOptions();
}

bool ABoarTitlePlayerController::ShowDialog(TSubclassOf<UBoarConfirmationWidget> DialogClass)
{
	RemoveDialog();
	if (!DialogClass)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Title] %s: セーブリセットのダイアログのWidgetが未設定です。"), *GetNameSafe(GetClass()));
		return false;
	}

	DialogWidget = CreateWidget<UBoarConfirmationWidget>(this, DialogClass);
	if (!DialogWidget)
		return false;

	// マウスはダイアログの暗幕が遮る。ゲームパッドの移動で背後の項目へFocusが移らないよう、パネルも無効にする。
	if (OptionsWidget)
		OptionsWidget->SetIsEnabled(false);

	DialogWidget->AddToViewport(BoarUILayer::Confirmation);
	DialogWidget->FocusInitialChoice();
	return true;
}

void ABoarTitlePlayerController::RemoveDialog()
{
	if (!DialogWidget)
		return;

	DialogWidget->OnDecision.RemoveAll(this);
	DialogWidget->RemoveFromParent();
	DialogWidget = nullptr;
}

void ABoarTitlePlayerController::ReturnToOptions()
{
	RemoveDialog();
	if (!OptionsWidget)
		return;

	OptionsWidget->SetIsEnabled(true);
	OptionsWidget->FocusResetChoice();
}

void ABoarTitlePlayerController::HandleOptionsKey(const FKey& Key)
{
	const bool bBack = BoarUIInput::IsBack(Key);
	switch (Flow.GetState())
	{
	case EBoarTitleState::Options:
		if (bBack || OptionsKeys.Contains(Key))
		{
			CloseOptions();
			return;
		}
		break;
	case EBoarTitleState::ResetConfirm:
		if (bBack)
		{
			HandleResetDecision(false);
			return;
		}
		break;
	case EBoarTitleState::ResetResult:
		if (bBack)
		{
			HandleResetResultClosed(false);
			return;
		}
		break;
	case EBoarTitleState::Controls:
		// 戻る（×・Esc）は操作一覧が自分で受ける。ここへ届くのはFocusが外れたときと、オプションのキー（△・M）。
		// どちらも操作一覧だけを閉じ、パネルまで同時には閉じない。
		if (bBack || OptionsKeys.Contains(Key))
		{
			CloseControls();
			return;
		}
		if (!Key.IsMouseButton() && ControlsWidget && !ControlsWidget->HasKeyboardFocus())
			ControlsWidget->SetKeyboardFocus();
		return;
	default:
		return;
	}

	// 画面の何も無い場所をクリックするとFocusがゲーム画面へ移り、キー・ゲームパッドで操作できなくなる。次のキーで戻す。
	if (Key.IsMouseButton())
		return;

	if (DialogWidget)
	{
		if (!DialogWidget->HasFocusedDescendants())
			DialogWidget->FocusInitialChoice();
	}
	else if (OptionsWidget && !OptionsWidget->HasFocusedDescendants())
	{
		OptionsWidget->FocusInitialChoice();
	}
}

void ABoarTitlePlayerController::PlayUISound(EBoarUISound Sound)
{
	if (UBoarAudioManagerSubsystem* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
		Audio->PlayUISound(this, Sound);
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
