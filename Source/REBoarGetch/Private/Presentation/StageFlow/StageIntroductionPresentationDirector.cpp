#include "Presentation/StageFlow/StageIntroductionPresentationDirector.h"

#include "REBoarGetch.h"
#include "Core/BoarGameMode.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"
#include "Presentation/StageFlow/StageIntroductionCameraRig.h"
#include "Stage/StageConfig.h"
#include "UI/Gameplay/BoarStageIntroductionTitleWidget.h"
#include "UI/Common/BoarUILayers.h"

#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraSubsystem.h"
#include "ACFTransitionSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace StageIntroductionPresentation
{
	/** CapsuleのサイズがとれないときのHalf Height（cm）。 */
	constexpr float DefaultCapsuleHalfHeight = 90.f;

	/** Control Rotationの向きからプレイヤーの真後ろへ回す角度（度）。 */
	constexpr float BehindYawOffset = 180.f;
}

AStageIntroductionPresentationDirector::AStageIntroductionPresentationDirector()
{
	// 転送はどのモードも0.7秒（収束0.3秒・輪郭形成0.25秒・フラッシュと実体化0.15秒）。残留はTPS復帰の間に引く。
	// 全景0.8秒 → 特徴的な場所1.0秒（Rig側）→ 転送0.7秒 → TPS復帰0.7秒 ≒ 3.2秒。
	FirstVisitSettings.bPlayOverview = true;
	FirstVisitSettings.OverviewTimeScale = 1.f;
	FirstVisitSettings.MaxLandmarkShots = 2;
	FirstVisitSettings.TransferDuration = .7f;
	FirstVisitSettings.CameraReturnDuration = .7f;

	// 全景0.6秒 → 転送0.7秒 → TPS復帰0.6秒 ≒ 1.9秒。
	ReplaySettings.bPlayOverview = true;
	ReplaySettings.OverviewTimeScale = .75f;
	ReplaySettings.MaxLandmarkShots = 0;
	ReplaySettings.TransferDuration = .7f;
	ReplaySettings.CameraReturnDuration = .6f;

	// 転送0.7秒 → TPS復帰0.5秒 ≒ 1.2秒。
	RetrySettings.bPlayOverview = false;
	RetrySettings.OverviewTimeScale = 1.f;
	RetrySettings.MaxLandmarkShots = 0;
	RetrySettings.TransferDuration = .7f;
	RetrySettings.CameraReturnDuration = .5f;
}

void AStageIntroductionPresentationDirector::BeginPlay()
{
	Super::BeginPlay();

	// 欠けた演出は個別に省き、Gameplayの開始は止めない。未設定を1回だけ知らせる。
	TArray<FString> Missing;
	if (!TransferProfile)
		Missing.Add(TEXT("TransferProfile"));
	if (!TitleWidgetClass)
		Missing.Add(TEXT("TitleWidgetClass"));

	if (!Missing.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageIntro] %s: %s が未設定です。該当する演出を省きます。"), *GetName(),
			*FString::Join(Missing, TEXT(", ")));
	}
}

void AStageIntroductionPresentationDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// 中断（Level遷移・PIE終了・タイムアウト）でも、Playerの見た目・カメラ・HUDを通常へ戻す。完了の通知はしない。
	Materialization.DestroyVFX();
	Materialization.RestoreVisuals();
	RestoreCamera();
	RestoreHUD();

	if (TitleWidget)
	{
		TitleWidget->RemoveFromParent();
		TitleWidget = nullptr;
	}

	Super::EndPlay(Reason);
}

const FStageIntroductionModeSettings& AStageIntroductionPresentationDirector::GetModeSettings() const
{
	switch (Mode)
	{
	case EStageIntroductionMode::Replay:
		return ReplaySettings;
	case EStageIntroductionMode::Retry:
		return RetrySettings;
	default:
		return FirstVisitSettings;
	}
}

bool AStageIntroductionPresentationDirector::IsLevelTransitionActive() const
{
	const UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this);
	return Transitions && Transitions->IsTransitionActive();
}

void AStageIntroductionPresentationDirector::NativePresentationStarted()
{
	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	APlayerController* PC = GetPresentationController();
	if (!Player || !PC)
	{
		// 進行側のタイムアウトに任せず、見せるものが無いことをすぐ伝える。
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageIntro] Playerが無いため、演出を省きます。"));
		SetPhase(EStageIntroductionPhase::Finished);
		FinishPresentation();
		return;
	}

	const float HalfHeight = Player->GetCapsuleComponent()
		? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: StageIntroductionPresentation::DefaultCapsuleHalfHeight;
	PlayerFoot = Player->GetActorLocation() - FVector(0, 0, HalfHeight);
	PlayerYaw = PC->GetControlRotation().Yaw;

	// CameraRigはMapごとに1つ置く想定。複数あれば最初の1つを使う。
	for (TActorIterator<AStageIntroductionCameraRig> It(GetWorld()); It; ++It)
	{
		CameraRig = *It;
		break;
	}

	const AStageIntroductionCameraRig* Rig = CameraRig.Get();
	Timeline = FStageIntroductionTimeline::Build(GetModeSettings(), Rig ? Rig->GetOverviewDuration() : 0.f,
		Rig ? Rig->GetLandmarkDurations() : TArray<float>());

	Materialization.HidePlayer(Player, TransferProfile);
	SetPlayerHUDHidden(true);
	bHUDHidden = true;

	// 遷移の画面効果が開くときに最初のカットが見えるよう、待っている間も最初の構図で止めておく。
	const FStageIntroductionSample First = Timeline.Sample(0.f);
	FStageIntroductionCameraPose Pose = ComputeTransferCameraPose(0.f);
	if (Rig)
		Rig->EvaluateShot(First.Phase, First.ShotIndex, 0.f, Pose);
	SpawnIntroCamera(Pose);

	SetPhase(EStageIntroductionPhase::WaitingTransition);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageIntro] 開始 Mode=%s Rig=%s 合計%.2f秒"), *UEnum::GetValueAsString(Mode),
		*GetNameSafe(Rig), Timeline.GetTotalDuration());
}

void AStageIntroductionPresentationDirector::SetPhase(EStageIntroductionPhase NewPhase)
{
	if (Phase == NewPhase && NewPhase != EStageIntroductionPhase::WaitingTransition)
		return;

	Phase = NewPhase;
	OnIntroductionPhaseChanged(NewPhase);
}

void AStageIntroductionPresentationDirector::StartTimeline()
{
	TimelineTime = 0.f;
	CurrentSegmentIndex = INDEX_NONE;

	// Stage BGMは画面が見えた時点から鳴らす。GameModeは開始済みならGameplay開始時に頭から鳴らし直さない。
	if (bStartStageBGMWithIntroduction)
		if (ABoarGameMode* GameMode = GetWorld()->GetAuthGameMode<ABoarGameMode>())
			GameMode->StartStageBGM();
}

void AStageIntroductionPresentationDirector::TickPresentation(float RealDeltaSeconds)
{
	if (Phase == EStageIntroductionPhase::Finished)
	{
		// Gameplay開始後の余韻：タイトルだけを少し残してから消え、Director自身も片付ける。
		LingerAge += RealDeltaSeconds;
		if (TitleWidget && LingerAge >= TitleLingerSeconds)
		{
			TitleWidget->HideTitle(TitleFadeOutTime);
			TitleWidget = nullptr;
		}

		if (LingerAge >= TitleLingerSeconds + TitleFadeOutTime)
			Destroy();
		return;
	}

	if (Phase == EStageIntroductionPhase::WaitingTransition)
	{
		// Map読み込み・遷移の画面効果が終わるまで演出の時間を進めない（覆われたまま演出が終わらないように）。
		if (IsLevelTransitionActive())
			return;

		StartTimeline();
	}
	else
	{
		TimelineTime += RealDeltaSeconds;
	}

	if (Phase == EStageIntroductionPhase::CameraReturn)
	{
		// PCMのブレンドはゲーム時間で進むため、実時間の終了に加えてブレンドの終了も待ってからカメラを片付ける。
		// 実体化したMeshの発光を、TPS復帰の間に引いていく（残留区間）。
		const float ReturnLength = ReturnEndTime - ReturnStartTime;
		Materialization.UpdateAfterglow(ReturnLength > 0.f ? (TimelineTime - ReturnStartTime) / ReturnLength : 1.f);
		if (TimelineTime >= ReturnEndTime && !IsReturnBlendActive())
			CompleteIntroduction();
		return;
	}

	const FStageIntroductionSample Sample = Timeline.Sample(TimelineTime);
	// 長いフレームでTPS復帰区間を丸ごと通過した場合は、ブレンドを新たに始めず通常の完了経路で復元する。
	if (Sample.Phase == EStageIntroductionPhase::Finished)
	{
		CompleteIntroduction();
		return;
	}

	if (Sample.SegmentIndex != CurrentSegmentIndex && Timeline.GetSegments().IsValidIndex(Sample.SegmentIndex))
	{
		CurrentSegmentIndex = Sample.SegmentIndex;
		EnterSegment(Timeline.GetSegments()[Sample.SegmentIndex]);
		if (IsActorBeingDestroyed() || Phase == EStageIntroductionPhase::CameraReturn)
			return;
	}

	switch (Sample.Phase)
	{
	case EStageIntroductionPhase::Overview:
	case EStageIntroductionPhase::Landmark:
		if (const AStageIntroductionCameraRig* Rig = CameraRig.Get())
		{
			FStageIntroductionCameraPose Pose;
			if (Rig->EvaluateShot(Sample.Phase, Sample.ShotIndex, Sample.Alpha, Pose))
				ApplyCameraPose(Pose);
		}
		break;

	case EStageIntroductionPhase::Transfer:
		ApplyCameraPose(ComputeTransferCameraPose(Sample.Alpha));
		UpdateTransfer(Sample.Alpha);
		break;

	default:
		break;
	}
}

void AStageIntroductionPresentationDirector::EnterSegment(const FStageIntroductionSegment& Segment)
{
	// 演出中にRigが消えた場合は、カメラのカットを省いて転送へ進める。
	if ((Segment.Phase == EStageIntroductionPhase::Overview || Segment.Phase == EStageIntroductionPhase::Landmark)
		&& !CameraRig.IsValid())
	{
		TimelineTime = FMath::Max(TimelineTime, Timeline.GetPhaseStartTime(EStageIntroductionPhase::Transfer));
		return;
	}

	if (Segment.Phase == EStageIntroductionPhase::Transfer)
	{
		BeginTransfer(Segment.Duration);
	}
	else if (Segment.Phase == EStageIntroductionPhase::CameraReturn)
	{
		// 転送の最後のフレームを飛ばしても、実体化を終えてから戻る。残った発光はTPS復帰の間に引き、完了時に元の見た目へ戻す。
		if (Materialization.HasTransferStarted())
			UpdateTransfer(1.f);
		BeginCameraReturn(Segment.Duration);
		return;
	}

	// BP通知から中断されても、開始処理で後から演出を作り直さないよう通知を最後にする。
	SetPhase(Segment.Phase);
}

// ---- カメラ ----

void AStageIntroductionPresentationDirector::SpawnIntroCamera(const FStageIntroductionCameraPose& Pose)
{
	APlayerController* PC = GetPresentationController();
	if (!PC || IntroCamera)
		return;

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	IntroCamera = GetWorld()->SpawnActor<ACameraActor>(Pose.Location, Pose.Rotation, SpawnParams);
	if (!IntroCamera)
		return;

	IntroCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
	IntroCamera->GetCameraComponent()->SetFieldOfView(Pose.FOV);

	// ACFは通常TPSカメラを裏で評価し続け、外部ViewTargetの間は画面に乗せない。
	// 戻りのブレンドはPCMのViewTarget Blendだけが行うため二重ブレンドにならない。
	if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(PC))
		Cameras->AddExternalViewTarget(IntroCamera, this);

	PC->SetViewTarget(IntroCamera);
}

void AStageIntroductionPresentationDirector::ApplyCameraPose(const FStageIntroductionCameraPose& Pose)
{
	if (!IntroCamera)
		return;

	IntroCamera->SetActorLocationAndRotation(Pose.Location, Pose.Rotation);
	IntroCamera->GetCameraComponent()->SetFieldOfView(Pose.FOV);
}

FStageIntroductionCameraPose AStageIntroductionPresentationDirector::ComputeTransferCameraPose(float Alpha) const
{
	const FVector Focus = PlayerFoot + FVector(0, 0, TransferFocusHeight);

	// TPSと同じControl Rotationの後方から少し横へずらし、終わりに向けてTPSの位置へ寄せる。
	const FVector Back = FRotator(0.f, PlayerYaw + StageIntroductionPresentation::BehindYawOffset + TransferCameraYawOffset, 0.f).Vector();
	const float Distance = TransferCameraDistance - TransferCameraPushIn * FStageIntroductionTimeline::EaseShotAlpha(Alpha, nullptr);
	FVector Desired = Focus + Back * Distance + FVector(0, 0, TransferCameraHeight);

	// 地形や柵へめり込まないよう、注視点から引いたSweepで届く位置までにする。
	if (const UWorld* World = GetWorld())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(StageIntroCamera), false, GetPresentationPlayer());
		FHitResult Hit;
		if (World->SweepSingleByChannel(Hit, Focus, Desired, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(FMath::Max(UE_KINDA_SMALL_NUMBER, CameraProbeRadius)), Params))
		{
			Desired = Hit.Location;
		}
	}

	FStageIntroductionCameraPose Pose;
	Pose.Location = Desired;
	Pose.Rotation = (Focus - Desired).Rotation();
	Pose.FOV = TransferCameraFOV;
	return Pose;
}

void AStageIntroductionPresentationDirector::BeginCameraReturn(float BlendTime)
{
	ReturnStartTime = TimelineTime;
	ReturnEndTime = TimelineTime + BlendTime;

	// 操作開始の時点でHUDが見えているよう、復帰のブレンドに合わせて戻す。
	RestoreHUD();

	APlayerController* PC = GetPresentationController();
	if (PC && PC->GetPawn() && IntroCamera && PC->GetViewTarget() == IntroCamera)
		PC->SetViewTargetWithBlend(PC->GetPawn(), BlendTime, VTBlend_Cubic);

	SetPhase(EStageIntroductionPhase::CameraReturn);
	if (!IsActorBeingDestroyed())
		ShowTitle();
}

bool AStageIntroductionPresentationDirector::IsReturnBlendActive() const
{
	const APlayerController* PC = GetPresentationController();
	const APlayerCameraManager* PCM = PC ? PC->PlayerCameraManager.Get() : nullptr;
	return PCM && IntroCamera && PCM->ViewTarget.Target == IntroCamera
		&& PC->GetPawn() && PCM->PendingViewTarget.Target == PC->GetPawn();
}

void AStageIntroductionPresentationDirector::RestoreCamera()
{
	if (APlayerController* PC = GetPresentationController())
	{
		// 中断時はPawnへカットで戻す（ACFの通常カメラは裏で更新済みなので最新の構図から再開する）。
		if (IsReturnBlendActive())
		{
			// PCMはブレンド先と同じViewTargetへの要求を無視するため、先にこの演出のブレンドを解除する。
			PC->SetViewTarget(IntroCamera);
			PC->SetViewTarget(PC->GetPawn());
		}
		else if (IntroCamera && PC->GetViewTarget() == IntroCamera)
		{
			PC->SetViewTarget(PC->GetPawn());
		}

		if (IntroCamera)
			if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(PC))
				Cameras->RemoveExternalViewTarget(IntroCamera, this);
	}

	if (IsValid(IntroCamera))
		IntroCamera->Destroy();

	IntroCamera = nullptr;
}

// ---- 転送・実体化 ----

void AStageIntroductionPresentationDirector::BeginTransfer(float Duration)
{
	if (Materialization.HasTransferStarted())
		return;

	ApplyCameraPose(ComputeTransferCameraPose(0.f));
	if (TransferProfile)
		PlayPresentationSound(TransferProfile->StartSound);
	Materialization.BeginTransfer(this, PlayerFoot, Duration);
}

void AStageIntroductionPresentationDirector::UpdateTransfer(float Alpha)
{
	// 実体化（フラッシュ）の瞬間だけSEを重ねる。音量・同時発音は既存のAudio Manager経路に任せる。
	if (Materialization.Update(this, Alpha) && TransferProfile)
		PlayPresentationSound(TransferProfile->MaterializeSound);
}

// ---- 完了 ----

void AStageIntroductionPresentationDirector::ShowTitle()
{
	APlayerController* PC = GetPresentationController();
	if (TitleWidget || !TitleWidgetClass || !PC)
		return;

	const ABoarGameMode* GameMode = GetWorld()->GetAuthGameMode<ABoarGameMode>();
	const UStageConfig* Config = GameMode ? GameMode->GetStageConfig() : nullptr;
	if (!Config)
		return;

	TitleWidget = CreateWidget<UBoarStageIntroductionTitleWidget>(PC, TitleWidgetClass);
	if (!TitleWidget)
		return;

	TitleWidget->AddToViewport(BoarUILayer::Presentation);
	TitleWidget->ShowTitle(Config->DisplayName, Config->TargetCaptureCount);
}

bool AStageIntroductionPresentationDirector::RequestSkip()
{
	const bool bSkippable = !IsPresentationFinished()
		&& (Phase == EStageIntroductionPhase::Overview || Phase == EStageIntroductionPhase::Landmark
			|| Phase == EStageIntroductionPhase::Transfer)
		&& TimelineTime >= MinSkipAge;
	if (!bSkippable)
		return false;

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageIntro] スキップ（%.2f秒の時点）"), TimelineTime);

	// 転送の途中でも、VFXを片付けてPlayerを通常の見た目へ戻してからTPSへ戻す。
	Materialization.DestroyVFX();
	Materialization.RestoreVisuals();

	// 全景・特徴的な場所のカメラからでも、復帰はPlayerの近くからの短いブレンドにする。
	ApplyCameraPose(ComputeTransferCameraPose(1.f));
	BeginCameraReturn(SkipReturnDuration);
	return true;
}

void AStageIntroductionPresentationDirector::CompleteIntroduction()
{
	if (Phase == EStageIntroductionPhase::Finished)
		return;

	const bool bSkippedReturnSegment = Phase != EStageIntroductionPhase::CameraReturn;
	Materialization.RestoreVisuals();
	RestoreCamera();
	Materialization.DestroyVFX();
	RestoreHUD();
	LingerAge = 0.f;

	// BP通知やWidget生成から中断された場合は、完了を通知しない。
	SetPhase(EStageIntroductionPhase::Finished);
	if (bSkippedReturnSegment && !IsActorBeingDestroyed())
		ShowTitle();
	if (!IsActorBeingDestroyed())
		FinishPresentation();
}

void AStageIntroductionPresentationDirector::RestoreHUD()
{
	if (!bHUDHidden)
		return;

	bHUDHidden = false;
	SetPlayerHUDHidden(false);
}
