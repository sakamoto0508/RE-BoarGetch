#include "Presentation/StageFlow/GameOverPresentationDirector.h"
#include "Presentation/StageFlow/GameOverPresentationCurves.h"
#include "Presentation/Common/PresentationMontage.h"
#include "REBoarGetch.h"
#include "UI/Common/BoarUILayers.h"

#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boar/BoarBase.h"
#include "Boar/BoarMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "UI/Gameplay/BoarGameOverEffectWidget.h"

namespace GameOverPresentation
{

	/** 0除算・極端に短い演出を避けるための各時間の下限（秒）。 */
	constexpr float MinFlashDuration = .02f;
	constexpr float MinKnockDuration = .05f;
	constexpr float MinGlowDecay = .05f;
	constexpr float MinFadeDuration = .01f;
	constexpr float MinNoiseDuration = .02f;
	constexpr float MinCameraDuration = .1f;
	constexpr float MinCameraRiseDuration = .05f;

	/** Hit Stop中の時間倍率の下限。0だとアニメーションが完全に止まり、解除時の値の判定もできなくなるため。 */
	constexpr float MinHitStopTimeScale = .01f;

	/** ダウンアニメーションの再生速度の下限。 */
	constexpr float MinDownPlayRate = .1f;


	/** ダウンMontageの終端からこの秒数手前で一時停止し、倒れた姿勢を保つ（終端まで行くとAnimBPへ戻るため）。 */
	constexpr float DownHoldBeforeEnd = .04f;

	/** CapsuleのHalf Heightが取れないときの既定値と、接地判定でCapsuleの下端からさらに調べる距離（cm）。 */
	constexpr float DefaultCapsuleHalfHeight = 90.f;
	constexpr float GroundProbeExtra = 12.f;

	/** 空中でGameOverになったとき、着地を待つ最長時間（秒）。これを過ぎたら空中のまま止める。 */
	constexpr float LandingWaitTimeout = 3.f;

	/** カメラの注視点を寄せるときのSweep球の半径（cm）と、当たった位置から手前に戻す割合。 */
	constexpr float FocusProbeRadius = 12.f;
	constexpr float FocusProbeBackOff = .05f;
}

UBoarGameOverEffectWidget* AGameOverPresentationDirector::EnsureEffectWidget()
{
	if (EffectWidget || bEffectWidgetUnavailable)
		return EffectWidget;

	ABoarPlayerController* PC = GetPresentationController();
	if (!PC)
		return nullptr;

	// 画面効果Widget（HUDより前、GameOver UIより後ろ）。代替Widgetは使わず、使えない場合は画面効果だけを省く。
	// GameOverの進行・カメラ・Result表示はWidgetの有無に関係なく続行する。
	auto Skip = [this](const FString& Reason)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[GameOver] %s: %s。画面効果を省きます。"), *GetName(), *Reason);
		bEffectWidgetUnavailable = true;
		return nullptr;
	};

	if (!EffectWidgetClass || EffectWidgetClass->HasAnyClassFlags(CLASS_Native))
		return Skip(TEXT("EffectWidgetClass（WBP_GameOverEffect）が未設定です"));

	EffectWidget = CreateWidget<UBoarGameOverEffectWidget>(PC, EffectWidgetClass);
	if (!EffectWidget)
		return Skip(FString::Printf(TEXT("%s を生成できません"), *EffectWidgetClass->GetName()));

	const TArray<FString> Missing = EffectWidget->GetMissingLayerNames();
	if (Missing.Num() == UBoarGameOverEffectWidget::LayerCount)
	{
		EffectWidget = nullptr;
		return Skip(FString::Printf(TEXT("%s にLayerのBindingが1つもありません"), *EffectWidgetClass->GetName()));
	}

	if (!Missing.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[GameOver] %s: %s にLayerのBindingがありません（%s）。該当するLayerを省きます。"),
			*GetName(), *EffectWidgetClass->GetName(), *FString::Join(Missing, TEXT(", ")));
	}

	EffectWidget->AddToViewport(BoarUILayer::Presentation);
	return EffectWidget;
}

TArray<FBoarPresentationStep> AGameOverPresentationDirector::MakePresentationSteps()
{
	// 時刻は並べ替えに使うのでここで確定させる。各段階はDirector自身が保持して実行するため、thisを捕まえてよい。
	const FGameOverPresentationTimeline& T = Timeline;
	return {
		// 倒された瞬間：衝撃音・赤フラッシュ・ヒットストップを同時に出し、近くのBoarを跳ね返してダウンを見せる。
		{ TEXT("Impact"), 0.f, [this]
		{
			BeginRedFlash(Timeline.RedFlashPeakAlpha, Timeline.RedFlashDuration);
			PlayPresentationSound(ImpactSound);
			StopStageBGM(Timeline.StageBGMFadeOutTime);
			BeginHitStop(Timeline.HitStopDuration, Timeline.HitStopTimeScale);
			SettlePlayerOnGround();
			KnockBackNearbyBoars(Timeline.KnockBackRadius, Timeline.KnockBackDistance, Timeline.KnockBackHopHeight,
				Timeline.KnockBackDuration);
		} },
		{ TEXT("Noise"), T.NoiseTime, [this]
		{
			PlayNoiseBurst(Timeline.NoiseDuration, Timeline.NoiseIntensity);
			PlayPresentationSound(NoiseSound);
		} },
		{ TEXT("DownAnimation"), T.DownAnimationTime, [this] { PlayDownAnimation(); } },
		{ TEXT("GadgetGlowAndHUD"), T.GadgetGlowTime, [this]
		{
			BeginGadgetGlowDecay(Timeline.GadgetGlowDecayTime);
			FadeOutHUD(Timeline.HUDFadeOutDuration);
		} },
		{ TEXT("Warning"), T.WarningTime, [this] { BeginWarning(Timeline.WarningFadeInTime); } },
		{ TEXT("SystemDownSound"), T.SystemDownSoundTime, [this] { PlayPresentationSound(SystemDownSound); } },
		{ TEXT("CameraPullBack"), T.CameraPullBackTime,
			[this] { BeginCameraPullBack(Timeline.CameraPullBackDuration, Timeline.CameraRiseDuration); } },
		{ TEXT("BodyFall"), T.BodyFallTime, [this]
		{
			PlayPresentationSound(BodyFallSound);
			PlayNoiseBurst(Timeline.NoiseDuration, Timeline.BodyFallNoiseIntensity);
		} },
		{ TEXT("Finish"), T.FinishTime, [this] { FinishPresentation(); } },
	};
}

void AGameOverPresentationDirector::HandleGameOverUIShown()
{
	SetWarningAlphaForUI(Timeline.WarningAlphaWithUI);
	OnGameOverUIShown();
}

void AGameOverPresentationDirector::BeginRedFlash(float PeakAlpha, float Duration)
{
	FlashPeak = PeakAlpha;
	FlashDuration = FMath::Max(GameOverPresentation::MinFlashDuration, Duration);
	FlashAge = 0.f;

	if (UBoarGameOverEffectWidget* W = EnsureEffectWidget())
	{
		W->SetFlashAlpha(FlashPeak);
	}
}

void AGameOverPresentationDirector::BeginHitStop(float Duration, float TimeScale)
{
	using namespace GameOverPresentation;

	if (Duration <= 0.f || bHitStopActive)
		return;

	// 制作ルールに従い、World全体の時間は変えず、見せたい対象だけを減速する。
	// GameOver確定時（ResolveStageEnd）に捕獲演出の減速は中断・復元済みのため、同じBoarへ二重に掛からない。
	HitStopTimeScale = FMath::Clamp(TimeScale, MinHitStopTimeScale, 1.f);
	HitStopRemaining = Duration;
	bHitStopActive = true;
	ApplyHitStopToTargets();
}

void AGameOverPresentationDirector::ApplyHitStopToTargets()
{
	if (ABoarPlayerCharacter* Player = GetPresentationPlayer())
	{
		AddHitStopTarget(Player->GetMesh(), nullptr);
	}

	// BPがKnockBackNearbyBoarsをHit Stopの後に呼んでも対象に含めるよう、毎Tick追加分を確認する。
	for (const FKnockback& K : Knockbacks)
	{
		if (ABoarBase* Boar = Cast<ABoarBase>(K.Actor.Get()))
		{
			AddHitStopTarget(Boar->GetMesh(), Cast<UBoarMovementComponent>(Boar->GetCharacterMovement()));
		}
	}
}

void AGameOverPresentationDirector::AddHitStopTarget(USkeletalMeshComponent* Mesh, UBoarMovementComponent* Movement)
{
	if (!Mesh || HitStopTargets.ContainsByPredicate([Mesh](const FHitStopTarget& T) { return T.Mesh.Get() == Mesh; }))
		return;

	FHitStopTarget& T = HitStopTargets.AddDefaulted_GetRef();
	T.Mesh = Mesh;
	if (const TOptional<float> Rate = T.AnimRate.Apply(Mesh->GlobalAnimRateScale, HitStopTimeScale))
	{
		Mesh->GlobalAnimRateScale = *Rate;
	}

	if (Movement)
	{
		T.Movement = Movement;
		if (const TOptional<float> Scale = T.MoveScale.Apply(Movement->GetPresentationTimeScale(), HitStopTimeScale))
		{
			Movement->SetPresentationTimeScale(*Scale);
		}
	}
}

void AGameOverPresentationDirector::EndHitStop()
{
	if (!bHitStopActive)
		return;

	bHitStopActive = false;

	// 自分が設定した値のまま残っているものだけを戻し、他の処理が変えた値は上書きしない。
	for (FHitStopTarget& T : HitStopTargets)
	{
		if (USkeletalMeshComponent* Mesh = T.Mesh.Get())
		{
			if (const TOptional<float> Original = T.AnimRate.Restore(Mesh->GlobalAnimRateScale))
			{
				Mesh->GlobalAnimRateScale = *Original;
			}
		}

		if (UBoarMovementComponent* Movement = T.Movement.Get())
		{
			if (const TOptional<float> Original = T.MoveScale.Restore(Movement->GetPresentationTimeScale()))
			{
				Movement->SetPresentationTimeScale(*Original);
			}
		}
	}

	HitStopTargets.Reset();
}

void AGameOverPresentationDirector::SettlePlayerOnGround()
{
	using namespace GameOverPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	UCharacterMovementComponent* Move = Player ? Player->GetCharacterMovement() : nullptr;
	if (!Move)
		return;

	const float Half = Player->GetCapsuleComponent()
		? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: DefaultCapsuleHalfHeight;

	// 足元に地面が無ければ落下させ、着地を待ってから止める（TickPresentation）。
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GameOverGround), false, Player);
	const FVector From = Player->GetActorLocation();
	if (!GetWorld()->LineTraceTestByChannel(From, From - FVector(0, 0, Half + GroundProbeExtra), ECC_Visibility, Params))
	{
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = FVector(0, 0, FMath::Min(0.f, Move->Velocity.Z));
		bWaitingForLanding = true;
	}
}

void AGameOverPresentationDirector::KnockBackNearbyBoars(float Radius, float Distance, float HopHeight, float Duration)
{
	using namespace GameOverPresentation;

	Knockbacks.Reset();
	KnockAge = 0.f;
	KnockDuration = FMath::Max(MinKnockDuration, Duration);
	KnockHop = HopHeight;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	const APlayerController* PC = GetPresentationController();

	if (!Player || Radius <= 0.f || Distance <= 0.f)
		return;

	const FVector P = Player->GetActorLocation();
	const FVector ToCamera = (PC && PC->PlayerCameraManager)
		? (PC->PlayerCameraManager->GetCameraLocation() - P).GetSafeNormal2D()
		: FVector::ZeroVector;

	for (TActorIterator<ABoarBase> It(GetWorld()); It; ++It)
	{
		if (It->IsCaptured() || FVector::Dist2D(It->GetActorLocation(), P) > Radius)
			continue;

		// カメラとプレイヤーの間にいるBoarは横へ逃がし、ダウンの見え方を遮らないようにします。
		const FVector Dir = FGameOverPresentationCurves::GetKnockbackDirection(
			P, It->GetActorLocation(), Player->GetActorForwardVector(), ToCamera);

		Knockbacks.Add({*It, It->GetActorLocation(), Dir * Distance});
	}
}

float AGameOverPresentationDirector::PlayDownAnimation()
{
	using namespace GameOverPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (bDownStarted || !Player)
		return 0.f;

	bDownStarted = true;
	USkeletalMeshComponent* Mesh = Player->GetMesh();
	UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
	const float Rate = FMath::Max(MinDownPlayRate, DownPlayRate);

	// 被弾時の再生中Montage（ガジェット等）を止めてから、FullBody Slotでダウンを再生します。
	if (Anim)
	{
		Anim->Montage_Stop(StopOtherMontagesBlend);
	}

	if (Anim && DownMontage && Anim->Montage_Play(DownMontage, Rate) > 0.f)
		return DownMontage->GetPlayLength() / Rate;

	if (Mesh && DownAnimation && bAllowSingleNodeFallback)
	{
		Mesh->PlayAnimation(DownAnimation, false);
		Mesh->SetPlayRate(Rate);
		bSingleNode = bDownHeld = true;
		return DownAnimation->GetPlayLength() / Rate;
	}

	UE_LOG(LogREBoarGetch, Warning, TEXT("[GameOver] ダウンアニメーションが未設定のため、カメラとUIだけで続行します。"));
	return 0.f;
}

void AGameOverPresentationDirector::UpdateDown()
{
	using namespace GameOverPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player || !DownMontage || bSingleNode)
		return;

	UAnimInstance* Anim = Player->GetMesh()->GetAnimInstance();
	if (!Anim)
		return;

	if (bAllowSingleNodeFallback && ++MontageCheckFrames == FPresentationMontage::SlotCheckFrame)
	{
		// Slotが現在のAnimGraph経路に無いとMontageは見た目に反映されません。その場合は同じアニメをSingle Nodeで再生します。
		if (UAnimSequenceBase* Sequence = FPresentationMontage::SwitchToSingleNodeIfSlotInactive(
			*Player->GetMesh(), *DownMontage, DownAnimation.Get(), FMath::Max(MinDownPlayRate, DownPlayRate)))
		{
			bSingleNode = bDownHeld = true;

			UE_LOG(LogREBoarGetch, Log,
				TEXT("[GameOver] Slot '%s' がAnimGraphで有効ではないため、%s を単体ノードとして再生します。"),
				*FPresentationMontage::GetSlotName(*DownMontage).ToString(), *GetNameSafe(Sequence));
			return;
		}
	}

	if (!bDownHeld)
	{
		// 倒れた最終姿勢で止め、UI表示後もAnimBP（Idle等）へ戻しません。
		const float HoldAt = DownMontage->GetPlayLength() - DownHoldBeforeEnd;
		if (Anim->Montage_IsActive(DownMontage) && Anim->Montage_GetPosition(DownMontage) >= HoldAt)
		{
			Anim->Montage_Pause(DownMontage);
			bDownHeld = true;
		}
	}
}

void AGameOverPresentationDirector::BeginGadgetGlowDecay(float DecayTime)
{
	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (bGlowActive || !Player || !GadgetGlowMaterial)
		return;

	bGlowActive = true;
	GlowAge = 0.f;
	GlowDecay = FMath::Max(GameOverPresentation::MinGlowDecay, DecayTime);

	GadgetGlowMID = UMaterialInstanceDynamic::Create(GadgetGlowMaterial, this);
	GadgetGlowMID->SetVectorParameterValue(TEXT("GlowColor"), GadgetGlowColor);
	GadgetGlowMID->SetScalarParameterValue(TEXT("GlowAmount"), 0.f);

	// Playerに付いているガジェット（Attached Actor）の、表示中のMeshすべてへOverlayを掛ける。
	TArray<AActor*> Attached;
	Player->GetAttachedActors(Attached, true, true);

	for (AActor* A : Attached)
	{
		TArray<UMeshComponent*> Meshes;
		A->GetComponents<UMeshComponent>(Meshes);

		for (UMeshComponent* Mesh : Meshes)
		{
			if (!Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame)
				continue;

			GadgetMeshes.Add({Mesh, Mesh->GetOverlayMaterial()});
			Mesh->SetOverlayMaterial(GadgetGlowMID);
		}
	}
}

void AGameOverPresentationDirector::UpdateGadgetGlow(float Dt)
{
	if (!GadgetGlowMID)
		return;

	GlowAge += Dt;

	if (FGameOverPresentationCurves::IsGadgetGlowFinished(GlowAge, GlowDecay))
	{
		// 発光が消えたら元のOverlayへ戻します（電源が落ちた状態）。
		RestoreGadgetGlow();
		return;
	}

	GadgetGlowMID->SetScalarParameterValue(TEXT("GlowAmount"), FGameOverPresentationCurves::GetGadgetGlowAmount(GlowAge, GlowDecay));
}

void AGameOverPresentationDirector::RestoreGadgetGlow()
{
	for (const FGameOverGadgetMesh& M : GadgetMeshes)
	{
		if (M.Mesh.IsValid())
		{
			M.Mesh->SetOverlayMaterial(M.OriginalOverlay);
		}
	}

	GadgetMeshes.Reset();
	GadgetGlowMID = nullptr;
}

void AGameOverPresentationDirector::FadeOutHUD(float Duration)
{
	bHUDFading = true;
	HUDFadeAge = 0.f;
	HUDFadeDuration = FMath::Max(GameOverPresentation::MinFadeDuration, Duration);
}

void AGameOverPresentationDirector::BeginWarning(float FadeInTime)
{
	bWarning = true;
	WarningAge = 0.f;
	WarningFade = FMath::Max(GameOverPresentation::MinFadeDuration, FadeInTime);
	EnsureEffectWidget();
}

void AGameOverPresentationDirector::PlayNoiseBurst(float Duration, float Intensity)
{
	NoiseDuration = FMath::Max(GameOverPresentation::MinNoiseDuration, Duration);
	NoiseIntensity = Intensity;
	NoiseAge = 0.f;
	EnsureEffectWidget();
}

void AGameOverPresentationDirector::SetWarningAlphaForUI(float Alpha)
{
	// GameOver UIが表示されたら、フラッシュ・ノイズを止めて警告の濃さだけをUI側から操作する。
	UIWarningAlpha = Alpha;
	FlashPeak = 0.f;
	NoiseIntensity = 0.f;

	if (EffectWidget)
	{
		EffectWidget->SetFlashAlpha(0.f);
		EffectWidget->SetNoiseAmount(0.f);
		EffectWidget->SetWarningAlpha(Alpha);
		EffectWidget->SetVignetteAlpha(VignetteAlpha * Alpha);
	}
}

FVector AGameOverPresentationDirector::ComputeBodyFocus() const
{
	const ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player)
		return Focus;

	// pelvisとheadの中間（Boneが無ければMeshのBoundsの中心）を注視する。
	const USkeletalMeshComponent* Mesh = Player->GetMesh();
	static const FName Pelvis(TEXT("pelvis"));
	static const FName Head(TEXT("head"));

	if (Mesh && Mesh->GetBoneIndex(Pelvis) != INDEX_NONE && Mesh->GetBoneIndex(Head) != INDEX_NONE)
		return (Mesh->GetBoneLocation(Pelvis) + Mesh->GetBoneLocation(Head)) * .5f + FocusOffset;

	return (Mesh ? Mesh->Bounds.Origin : Player->GetActorLocation()) + FocusOffset;
}

void AGameOverPresentationDirector::BeginCameraPullBack(float Duration, float RiseDuration)
{
	using namespace GameOverPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	APlayerController* PC = GetPresentationController();
	if (bCameraStarted || !Player || !PC)
		return;

	bCameraStarted = true;
	CameraAge = 0.f;
	CameraDuration = FMath::Max(MinCameraDuration, Duration);
	CameraRiseDuration = FMath::Max(MinCameraRiseDuration, RiseDuration);

	Arm = Player->FindComponentByClass<USpringArmComponent>();
	Camera = Player->FindComponentByClass<UCameraComponent>();

	if (!Arm.IsValid())
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GameOver] PlayerにSpringArmが無いため、カメラは動かしません。"));
		return;
	}

	// EndPlayで戻すため、演出前の値を控える。
	OrigArmLength = Arm->TargetArmLength;
	OrigTargetOffset = Arm->TargetOffset;
	OrigSocketOffset = Arm->SocketOffset;

	// 既存のCamera Lagはそのまま使い、判定Channel切替時の距離変化も滑らかにします。
	// 接触したBoarがCameraをBlockしてカメラが寄り切らないよう、演出中だけ判定Channelを替えます。
	OrigProbeChannel = Arm->ProbeChannel;
	Arm->ProbeChannel = CameraProbeChannel;

	if (Camera.IsValid())
	{
		OrigFOV = Camera->FieldOfView;
	}

	StartControlRotation = PC->GetControlRotation();
	StartControlRotation.Pitch = FRotator::NormalizeAxis(StartControlRotation.Pitch);
	Focus = Arm->GetComponentLocation() + OrigTargetOffset;

	// この演出はSpringArm / FollowCameraを動かすため、ACFの通常カメラが有効なら後退中はACFの出力を抑制して
	// 最終カメラのAuthorityを演出へ渡す（ACFは裏で評価を続ける）。解除はEndPlay。Directorが破棄されればACF側でも自動で外れる。
	if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(PC))
	{
		Cameras->SuppressOutput(this, ACFHandOffBlendTime);
		bSuppressedACF = true;
	}
}

void AGameOverPresentationDirector::UpdateCamera(float Dt)
{
	using namespace GameOverPresentation;

	APlayerController* PC = GetPresentationController();
	if (!Arm.IsValid() || !PC)
		return;

	CameraAge += Dt;
	const FGameOverCameraSample Sample = FGameOverPresentationCurves::SampleCamera(
		CameraAge, CameraDuration, CameraRiseDuration, CameraCurve, CameraEaseExponent);
	const float Retreat = Sample.Retreat;
	const float Rise = Sample.Rise;

	// 操作入力は遮断済みなので、演出がControl Rotationを直接動かします。
	PC->SetControlRotation(FGameOverPresentationCurves::GetCameraRotation(StartControlRotation, CameraEndPitch, CameraYawDrift, Sample));

	Arm->TargetArmLength = OrigArmLength + PullBackDistance * Retreat;
	Arm->SocketOffset = FMath::Lerp(OrigSocketOffset, FVector::ZeroVector, Rise);

	// 注視点は倒れていく身体（pelvisとheadの中間）へ滑らかに追従し、常に画面中央に捉えます。
	Focus = FMath::VInterpTo(Focus, ComputeBodyFocus(), Dt, FocusInterpSpeed);
	const FVector Origin = Arm->GetComponentLocation();
	FVector Wanted = FMath::Lerp(OrigTargetOffset, Focus - Origin, Rise);

	// Arm原点が壁の中に入らないよう、Capsule中心から注視点までをSweepして縮めます（後退側はSpringArm自身の衝突判定で回避）。
	if (ABoarPlayerCharacter* Player = GetPresentationPlayer())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GameOverCameraFocus), false, Player);
		TArray<AActor*> Attached;
		Player->GetAttachedActors(Attached, true);
		Params.AddIgnoredActors(Attached);

		FHitResult Hit;

		if (!Wanted.IsNearlyZero() && GetWorld()->SweepSingleByChannel(Hit, Origin, Origin + Wanted, FQuat::Identity,
			CameraProbeChannel, FCollisionShape::MakeSphere(FocusProbeRadius), Params))
		{
			Wanted *= FMath::Max(0.f, Hit.Time - FocusProbeBackOff);
		}
	}

	Arm->TargetOffset = Wanted;

	if (Camera.IsValid() && CameraEndFOV > 0.f)
	{
		Camera->SetFieldOfView(FMath::Lerp(OrigFOV, CameraEndFOV, Retreat));
	}
}

void AGameOverPresentationDirector::UpdateKnockback(float Dt)
{
	// 跳ね返りはヒットストップ明けから動きます。
	if (bHitStopActive)
		return;

	KnockAge += Dt;
	const float T = FMath::Clamp(KnockAge / KnockDuration, 0.f, 1.f);

	for (const FKnockback& K : Knockbacks)
	{
		if (AActor* A = K.Actor.Get())
		{
			// Sweepで壁・檻に当たったらそこで止まります（めり込み防止）。
			A->SetActorLocation(FGameOverPresentationCurves::GetKnockbackLocation(K.Start, K.Offset, KnockHop, T), true);
		}
	}

	if (T >= 1.f)
	{
		Knockbacks.Reset();
	}
}

void AGameOverPresentationDirector::UpdateEffects(float Dt)
{
	if (bHUDFading)
	{
		HUDFadeAge += Dt;
		const float Hud = FGameOverPresentationCurves::GetHUDOpacity(HUDFadeAge, HUDFadeDuration);

		if (ABoarPlayerController* PC = GetPresentationController())
		{
			PC->SetPlayerHUDOpacity(Hud);

			if (Hud <= 0.f)
			{
				PC->SetPlayerHUDHidden(true);
				bHUDFading = false;
			}
		}
	}

	// GameOver UIが警告の濃さを操作し始めたら（UIWarningAlpha >= 0）、ここでは触らない。
	if (!EffectWidget || UIWarningAlpha >= 0.f)
		return;

	// 赤いフラッシュは2乗カーブで素早く消える。
	FlashAge += Dt;
	EffectWidget->SetFlashAlpha(FGameOverPresentationCurves::GetFlashAlpha(FlashPeak, FlashAge, FlashDuration));

	if (bWarning)
	{
		WarningAge += Dt;
		const float Warning = FGameOverPresentationCurves::GetWarningAlpha(WarningAge, WarningFade);
		EffectWidget->SetWarningAlpha(Warning);
		EffectWidget->SetVignetteAlpha(VignetteAlpha * Warning);
	}

	NoiseAge += Dt;
	EffectWidget->SetNoiseAmount(FGameOverPresentationCurves::GetNoiseAmount(NoiseIntensity, NoiseAge, NoiseDuration));
}

void AGameOverPresentationDirector::TickPresentation(float Dt)
{
	if (bHitStopActive)
	{
		HitStopRemaining -= Dt;

		if (HitStopRemaining <= 0.f)
		{
			EndHitStop();
		}
		else
		{
			ApplyHitStopToTargets();
		}
	}

	if (bWaitingForLanding)
	{
		ABoarPlayerCharacter* Player = GetPresentationPlayer();
		UCharacterMovementComponent* Move = Player ? Player->GetCharacterMovement() : nullptr;
		if (!Move)
		{
			bWaitingForLanding = false;
		}
		else if (Move->IsMovingOnGround() || GetPresentationAge() > GameOverPresentation::LandingWaitTimeout)
		{
			Move->StopMovementImmediately();
			Move->DisableMovement();
			bWaitingForLanding = false;
		}
	}

	if (!Knockbacks.IsEmpty())
	{
		UpdateKnockback(Dt);
	}

	if (bDownStarted)
	{
		UpdateDown();
	}

	UpdateGadgetGlow(Dt);

	if (bCameraStarted)
	{
		UpdateCamera(Dt);
	}

	UpdateEffects(Dt);
	UpdateCameraDarken(Dt);
}

void AGameOverPresentationDirector::BeginCameraDarken(float FadeInTime)
{
	if (bDarkenStarted)
		return;

	bDarkenStarted = true;
	DarkenAge = 0.f;
	DarkenFade = FMath::Max(GameOverPresentation::MinFadeDuration, FadeInTime > 0.f ? FadeInTime : CameraDarkenFadeIn);

	// カメラ（どのViewTargetでも）に効くUnbound Post Process。SpringArm演出・ACFどちらのカメラでも同じ見え方になる。
	DarkenPostProcess = NewObject<UPostProcessComponent>(this, NAME_None, RF_Transient);
	DarkenPostProcess->bUnbound = true;
	DarkenPostProcess->Priority = CameraDarkenPriority;
	DarkenPostProcess->BlendWeight = 0.f;

	FPostProcessSettings& S = DarkenPostProcess->Settings;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = CameraVignetteIntensity;
	S.bOverride_SceneColorTint = true;
	S.SceneColorTint = CameraDarkenTint;
	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(CameraDarkenSaturation, CameraDarkenSaturation, CameraDarkenSaturation, 1.f);

	DarkenPostProcess->RegisterComponent();
}

void AGameOverPresentationDirector::UpdateCameraDarken(float Dt)
{
	if (!bCameraDarken)
		return;

	if (!bDarkenStarted)
	{
		if (CameraDarkenDelay >= 0.f && GetPresentationAge() >= CameraDarkenDelay)
		{
			BeginCameraDarken();
		}

		return;
	}

	if (!DarkenPostProcess)
		return;

	DarkenAge += Dt;

	// 視界がゆっくり狭まって暗くなる（Ease In-Out）。GameOver UI表示中もこの暗さを保つ。
	DarkenPostProcess->BlendWeight = FGameOverPresentationCurves::GetDarkenWeight(DarkenAge, DarkenFade);
}

void AGameOverPresentationDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	EndHitStop();
	RestoreGadgetGlow();

	// ACFの出力抑制を解除する前に通常カメラを戻し、演出用のSpringArm・FOVを次の出力へ持ち越さない。
	if (Arm.IsValid() && bCameraStarted)
	{
		Arm->TargetArmLength = OrigArmLength;
		Arm->TargetOffset = OrigTargetOffset;
		Arm->SocketOffset = OrigSocketOffset;
		Arm->ProbeChannel = OrigProbeChannel;

		if (Camera.IsValid())
		{
			Camera->SetFieldOfView(OrigFOV);
		}
	}

	if (bSuppressedACF)
	{
		bSuppressedACF = false;

		if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(GetPresentationController()))
		{
			Cameras->ReleaseOutputSuppression(this, 0.f);
		}
	}

	if (ABoarPlayerCharacter* Player = GetPresentationPlayer(); Player && Player->GetMesh())
	{
		FPresentationMontage::Stop(*Player->GetMesh(), DownMontage, bSingleNode, bDownStarted,
			StopDownMontageBlend);
	}

	if (ABoarPlayerController* PC = GetPresentationController())
	{
		PC->SetPlayerHUDOpacity(1.f);
	}

	if (EffectWidget)
	{
		EffectWidget->RemoveFromParent();
	}

	EffectWidget = nullptr;

	// Retry・Level遷移で暗転を残さない。
	if (DarkenPostProcess)
	{
		DarkenPostProcess->BlendWeight = 0.f;
		DarkenPostProcess->DestroyComponent();
		DarkenPostProcess = nullptr;
	}

	Super::EndPlay(Reason);
}
