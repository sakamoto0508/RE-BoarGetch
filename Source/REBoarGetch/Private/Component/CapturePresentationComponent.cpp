#include "Component/CapturePresentationComponent.h"
#include "REBoarGetch.h"

#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraSubsystem.h"
#include "Effects/ACFCameraEffect.h"
#include "ACFCameraPreset.h"
#include "Nodes/ACFCameraNode_SpiralOrbit.h"
#include "Presentation/CaptureCameraPresentationData.h"
#include "Presentation/PlayerTransferProfile.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Boar/BoarBase.h"
#include "Core/BoarGameMode.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Shakes/PerlinNoiseCameraShakePattern.h"

namespace CapturePresentation
{
	/**
	 * プレイヤーの転送と同じ見た目で、転送VFXへ渡すBoarの半径（cm）。Boarは前後に長いため、長さだけで決めると
	 * リング・フラッシュがプレイヤーよりずっと大きくなる。幅と長さの平均を使う。
	 */
	float GetTransferStyleRadius(const FVector& Extent)
	{
		return FMath::Max(1.f, static_cast<float>(Extent.X + Extent.Y) * .5f);
	}

	/** 複数体捕獲の強調が、最初の捕獲からこの秒数以内（同じフレームの複数Hit）なら通常のEffectを即座に置き換える。 */
	constexpr float SameFrameMultiCaptureWindow = .05f;

	/** 収容でこれ以上（cm）動いたBoarだけをCage受信演出の対象にする。 */
	constexpr float HousedMoveTolerance = 1.f;

	// ---- Orbitの事前確認 ----

	/** 軌道上をSweepする球の半径（cm）。調べる点の数はFCaptureCameraが決める。 */
	constexpr float OrbitProbeRadius = 12.f;

	/** デバッグ表示で計画した螺旋を描く分割数。 */
	constexpr int32 DebugSpiralSegments = 32;

	// ---- 既定のCamera Shake（BP_CaptureSuccessCameraShakeのClass Defaultsで上書きできる） ----

	constexpr float ShakeDuration = .25f;
	constexpr float ShakeBlendInTime = .02f;
	constexpr float ShakeBlendOutTime = .09f;
	constexpr float ShakePitchAmplitude = .3f;
	constexpr float ShakeYawAmplitude = .17f;
	constexpr float ShakeRollAmplitude = .12f;
	constexpr float ShakeFrequency = 24.f;
}

UCaptureSuccessCameraShake::UCaptureSuccessCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace CapturePresentation;

	bSingleInstance = true;

	// 位置は揺らさず、回転だけを短く細かく揺らす。
	auto* Pattern = CreateDefaultSubobject<UPerlinNoiseCameraShakePattern>(TEXT("CaptureShake"));
	Pattern->Duration = ShakeDuration;
	Pattern->BlendInTime = ShakeBlendInTime;
	Pattern->BlendOutTime = ShakeBlendOutTime;
	Pattern->LocationAmplitudeMultiplier = 0.f;
	Pattern->Pitch.Amplitude = ShakePitchAmplitude;
	Pattern->Yaw.Amplitude = ShakeYawAmplitude;
	Pattern->Roll.Amplitude = ShakeRollAmplitude;
	Pattern->Pitch.Frequency = Pattern->Yaw.Frequency = Pattern->Roll.Frequency = ShakeFrequency;
	Pattern->FOV.Amplitude = 0.f;

	SetRootShakePattern(Pattern);
}

UCapturePresentationComponent::UCapturePresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UCapturePresentationComponent::GetTotalDuration() const
{
	return MakeVisualTimeline().GetTotal();
}

FCaptureVisualTimeline UCapturePresentationComponent::MakeVisualTimeline() const
{
	FCaptureVisualTimeline Timeline;
	Timeline.DataStart = HitStopDuration + SlowDuration;
	Timeline.DissolveDuration = CaptureDissolveDuration;
	Timeline.FinishDuration = TransferFinishDuration;
	return Timeline;
}

FCaptureGlowSettings UCapturePresentationComponent::MakeGlowSettings() const
{
	FCaptureGlowSettings Settings;
	Settings.StartColor = GlowStartColor;
	Settings.PeakColor = GlowPeakColor;
	Settings.HitFlashDuration = HitFlashDuration;
	Settings.HitFlashColor = HitFlashColor;
	Settings.HitFlashGlowAmount = HitFlashGlowAmount;
	return Settings;
}

void UCapturePresentationComponent::BeginPlay()
{
	Super::BeginPlay();

	LastRealTime = GetWorld()->GetRealTimeSeconds();
	TickHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &ThisClass::OnWorldTick);

	ReportMissingVisualAssets();
}

// 必須の演出アセットが未設定なら開始時に1回だけErrorを出す。欠けた演出は個別に省かれ、捕獲処理は継続する。
// 演出全体を意図的にOFF（bEnabled=false）にしている場合は報告しない。効果音は任意（未設定なら無音）。
void UCapturePresentationComponent::ReportMissingVisualAssets() const
{
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!bEnabled || !PC || !PC->IsLocalController())
		return;

	TArray<FString> Missing;

	if (!GlowMaterial)
		Missing.Add(TEXT("GlowMaterial（Boarの発光）"));

	if (!DataMaterial)
		Missing.Add(TEXT("DataMaterial（データ化）"));

	if (!CaptureVFX)
		Missing.Add(TEXT("CaptureVFX（捕獲リング）"));

	if (!CageReceptionVFX)
		Missing.Add(TEXT("CageReceptionVFX（Cage受信）"));

	if (!DataFragmentVFX)
		Missing.Add(TEXT("DataFragmentVFX（データ粒子）"));

	if (!ImpactVFX)
		Missing.Add(TEXT("ImpactVFX（命中インパクト）"));

	if (!TeleportVFX)
		Missing.Add(TEXT("TeleportVFX（青白いテレポート）"));

	if (bUseFocusCamera && !FocusSequence && !CameraPresentation)
		Missing.Add(TEXT("FocusSequence（ACFの捕獲Focusカメラ）"));

	if (!CameraShake || CameraShake->HasAnyClassFlags(CLASS_Abstract))
		Missing.Add(TEXT("CameraShake（BP_CaptureSuccessCameraShake）"));

	if (!Missing.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Capture] %s.%s: %s が未設定です。該当する演出だけを省きます（捕獲処理は継続します）。"),
			*GetNameSafe(GetOwner()), *GetName(), *FString::Join(Missing, TEXT("、")));
	}
}

void UCapturePresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// Worldの購読を先に外し、破棄に伴う片付けの後に演出が更新されないようにする。
	FWorldDelegates::OnWorldTickStart.Remove(TickHandle);
	CancelPresentation(false);
	Super::EndPlay(Reason);
}

bool UCapturePresentationComponent::PresentCapturedBoar(ABoarBase* Boar, bool bSharedFeedback)
{
	using namespace CapturePresentation;

	auto* PC = Cast<APlayerController>(GetOwner());
	if (!bEnabled || !PC || !PC->IsLocalController() || !IsValid(Boar) || !Boar->IsCaptured())
		return false;

	if (Targets.ContainsByPredicate([Boar](const FCaptureVisualTarget& T) { return T.Boar == Boar; }))
		return true;

	if (Targets.IsEmpty())
	{
		LastRealTime = GetWorld()->GetRealTimeSeconds();
	}

	// ---- 対象1体分の見た目（発光・インパクト・捕獲リング） ----
	FCaptureVisualTarget T;
	T.Boar = Boar;
	T.Mesh = Boar->GetMesh();
	T.CaptureLocation = Boar->GetActorLocation();

	if (T.Mesh.IsValid())
	{
		T.bOriginalVisible = T.Mesh->IsVisible();
	}

	// プレイヤーの転送と同じ見た目：プレイヤーのスキャンMaterialで全身を発光させ、データ化で頭から足元へスキャンする。
	if (T.Mesh.IsValid() && SquashTransferProfile && SquashTransferProfile->GlowMaterial)
	{
		const FBoxSphereBounds Bounds = T.Mesh->Bounds;
		T.CaptureMinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
		T.CaptureHeight = FMath::Max(1.f, Bounds.BoxExtent.Z * 2.f);
		T.OriginalOverlay = T.Mesh->GetOverlayMaterial();
		T.bTransferStyle = true;
		T.Glow = UMaterialInstanceDynamic::Create(SquashTransferProfile->GlowMaterial, this);
		T.Glow->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, SquashTransferProfile->CoreColor);
		T.Glow->SetVectorParameterValue(BoarPlayerTransferParam::GridColor, SquashTransferProfile->Color);
		T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, T.CaptureMinZ);
		T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, T.CaptureHeight);
		T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, 1.f);
		T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::ScanReverse, 0.f);
		T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount,
			FCaptureVisual::SampleGlow(0.f, MakeVisualTimeline(), MakeGlowSettings()).Amount);
		T.Mesh->SetOverlayMaterial(T.Glow);
	}
	else if (T.Mesh.IsValid() && GlowMaterial)
	{
		const FBoxSphereBounds Bounds = T.Mesh->Bounds;
		T.CaptureMinZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
		T.CaptureHeight = FMath::Max(1.f, Bounds.BoxExtent.Z * 2.f);
		T.OriginalOverlay = T.Mesh->GetOverlayMaterial();
		T.Glow = UMaterialInstanceDynamic::Create(GlowMaterial, this);

		// 命中の瞬間は白いフラッシュから始め、UpdateTargetで通常の発光へ戻す。
		const FCaptureGlowSample Glow = FCaptureVisual::SampleGlow(0.f, MakeVisualTimeline(), MakeGlowSettings());
		T.Glow->SetScalarParameterValue(TEXT("GlowAmount"), Glow.Amount);
		T.Glow->SetVectorParameterValue(TEXT("GlowColor"), Glow.Color);
		T.Mesh->SetOverlayMaterial(T.Glow);
	}

	// 命中インパクト（Boarごと）。捕獲の確定とは無関係の使い捨て演出。
	SpawnImpact(T);

	if (CaptureVFX)
	{
		T.VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, CaptureVFX,
			Boar->GetActorLocation() - FVector(0, 0, CaptureRingHeightOffset),
			FRotator::ZeroRotator, FVector(VFXScale), false, false);

		if (T.VFX)
		{
			T.VFX->SetVariableLinearColor(TEXT("User.Color"),
				FLinearColor(CaptureColor.R, CaptureColor.G, CaptureColor.B, FCaptureVisual::RingAlphaOnSpawn));
			T.VFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
			T.VFX->SetCanRenderWhileSeeking(true);
			T.VFX->Activate(true);
		}
	}

	Targets.Add(T);
	Boar->OnDestroyed.AddUniqueDynamic(this, &ThisClass::OnTargetDestroyed);

	// 1回のNet使用で捕獲した数。NetGadgetは使用ごとの最初の捕獲だけbSharedFeedback=trueで呼ぶ。
	if (bSharedFeedback)
	{
		SameUseCaptureCount = 1;
		bMultiFeedbackPlayed = false;
	}
	else
	{
		++SameUseCaptureCount;
	}

	if (bSharedFeedback)
	{
		CaptureAudio.Begin(this, Boar, NetHitSound, TransferRiseSound, AudioSettings);
	}
	else
	{
		// 捕獲音を鳴らしているNetの2体目以降も、確定音の対象に加える。
		CaptureAudio.AddTarget(Boar);
	}

	if (bSharedFeedback && !bSharedActive)
	{
		// ---- 共有演出の開始（Net 1回につき1回） ----
		bSharedActive = true;
		SharedAge = 0.f;

		// 捕獲Orbitカメラ（ACF Sequence + Spiral Orbit）。ACFの通常カメラが出ているときだけ、Net 1回につき1回。
		// 注視点は命中時のBoundsから決めてFocus Proxyに保持し、Boarが消えてもOrbitの中心は動かない。
		// 前のNetのOrbitがまだ回っている間は新しいOrbitを始めない（カメラが途中で跳ばない・Requestが重複しない）。
		FocusPoints.Reset();
		const FVector Focus = ComputeFocusPoint(Boar);
		FocusPoints.Add(Focus);

		UACFCameraSubsystem* Cameras = GetACFSubsystem();
		const bool bOrbitRunning = ActiveFocus.IsValid() && Cameras && Cameras->IsCameraSequencePlaying(ActiveFocus);
		UACFCameraSequence* OrbitSequence = bUseFocusCamera && !bOrbitRunning ? ResolveFocusSequence() : nullptr;

		if (OrbitSequence && IsOrbitFeasible(OrbitSequence, Focus, Boar))
		{
			if (!PlayFocusCamera(OrbitSequence, PlaceFocusProxy(Focus)))
			{
				ReleaseFocusCamera(true);
			}
		}

		// 捕獲時のカメラの揺れは1つにまとめる。
		// - Orbitを再生したとき: CS_CaptureOrbitのShot Effects（DA_CaptureOrbitShake）がOrbitと同時に揺らすので、ここでは何も重ねない。
		// - Orbitを省略したとき（ACFあり）: ACFのCamera Effect＋UE Camera Shake。
		// - ACFが無いとき: FollowCameraのFOV Punch In＋UE Camera Shake（従来どおり）。復元はRestoreSharedState()が担当する。
		const bool bOrbitStarted = ActiveFocus.IsValid() && Cameras && Cameras->IsCameraSequencePlaying(ActiveFocus);
		bUsingACFEffect = bOrbitStarted || PlayCameraEffect(CameraEffect, T.CaptureLocation, false);

		CameraPunchIn.Begin(!bUsingACFEffect && PC->GetPawn()
			? PC->GetPawn()->FindComponentByClass<UCameraComponent>() : nullptr);

		// World全体の時間は変えず、捕獲地点の周囲にいる未捕獲Boarだけを減速する。
		LocalSlow.Reset();
		LocalSlow.Collect(GetWorld(), T.CaptureLocation, LocalSlowRadius);
		LocalSlow.Apply(FCaptureTimeControl::GetScale(
			HitStopDuration > 0 ? ECaptureTimePhase::HitStop : ECaptureTimePhase::Slow, MakeTimeControlSettings()));

		if (!bOrbitStarted && PC->PlayerCameraManager && CameraShake && !CameraShake->HasAnyClassFlags(CLASS_Abstract))
		{
			APlayerCameraManager* Manager = PC->PlayerCameraManager;
			ActiveShake = Manager->StartCameraShake(CameraShake);
			ShakeManager = Manager;
		}
	}
	else if (bSharedActive && SharedAge < HitStopDuration + SlowDuration)
	{
		// 同じ演出中に別の地点で捕獲した場合も、その周囲を同じ減速へ加える（共有演出は開始し直さない）。
		LocalSlow.Collect(GetWorld(), T.CaptureLocation, LocalSlowRadius);
		const FCaptureTimeControlSettings Settings = MakeTimeControlSettings();
		LocalSlow.Apply(FCaptureTimeControl::GetScale(FCaptureTimeControl::GetPhase(SharedAge, Settings), Settings));

		// 同じNetで捕獲したBoarが増えたら、Orbitの中心をBoar群の中心へ移す（Orbitは1つのまま、Spiral Orbitが滑らかに追う）。
		if (bFocusOnGroupCenter && IsValid(FocusProxy) && !FocusPoints.IsEmpty())
		{
			FocusPoints.Add(ComputeFocusPoint(Boar));
			FocusProxy->SetActorLocation(FCaptureCamera::GetGroupCenter(FocusPoints));
		}
	}

	// 複数体の強調はNet 1回につき1回だけ。個々のBoarの見た目（発光・インパクト・データ化）は体ごとに出す。
	if (bSharedActive && !bMultiFeedbackPlayed && SameUseCaptureCount >= MultiCaptureThreshold)
	{
		PlayMultiCaptureFeedback(T.CaptureLocation, Boar);
	}

	return true;
}

FCaptureAudioTimeline UCapturePresentationComponent::MakeCaptureAudioTimeline() const
{
	FCaptureAudioTimeline Timeline;
	Timeline.TeleportStart = GetTeleportStart();
	Timeline.CollapseStart = HitStopDuration + SlowDuration + CaptureDissolveDuration;
	Timeline.End = GetTotalDuration();
	return Timeline;
}

void UCapturePresentationComponent::ConfirmCaptureAudio(const TArray<ABoarBase*>& Confirmed)
{
	if (!CaptureAudio.IsActive())
		return;

	const bool bAnyAudioTargetConfirmed = Confirmed.ContainsByPredicate([this](const ABoarBase* Boar)
	{
		return CaptureAudio.Contains(Boar);
	});

	if (!bAnyAudioTargetConfirmed)
		return;

	CaptureAudio.Stop(this);

	USoundBase* ConfirmSound = FCaptureAudio::UseMultiCaptureConfirm(SameUseCaptureCount, MultiCaptureThreshold)
		? MultiCaptureConfirmSound.Get() : CaptureConfirmSound.Get();
	CaptureAudio.PlayConfirmation(this, ConfirmSound, AudioSettings.ConfirmVolume);
}

void UCapturePresentationComponent::SpawnImpact(const FCaptureVisualTarget& T)
{
	if (!ImpactVFX || !T.Boar.IsValid())
		return;

	FVector Location = T.CaptureLocation;

	if (T.Mesh.IsValid())
	{
		// 足元(0)〜頭頂(1)のうちImpactHeightRatioの高さに出す。
		const FBoxSphereBounds Bounds = T.Mesh->Bounds;
		Location = Bounds.Origin;
		Location.Z = Bounds.Origin.Z - Bounds.BoxExtent.Z + Bounds.BoxExtent.Z * 2.f * ImpactHeightRatio;
	}

	// 自動で破棄される使い捨て。粒子の動きはNiagara側で決め、C++は位置・色・Scaleだけを渡す。
	if (UNiagaraComponent* VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, ImpactVFX, Location, FRotator::ZeroRotator, FVector(ImpactVFXScale), true, false))
	{
		VFX->SetVariableLinearColor(TEXT("User.Color"), ImpactColor);
		VFX->Activate(true);
	}
}

UACFCameraSubsystem* UCapturePresentationComponent::GetACFSubsystem() const
{
	const auto* PC = Cast<APlayerController>(GetOwner());
	return PC && PC->IsLocalController() ? UACFCameraBlueprintLibrary::GetCameraSubsystem(PC) : nullptr;
}

bool UCapturePresentationComponent::PlayCameraEffect(UACFCameraEffectPreset* Preset, const FVector& Source,
	bool bReplaceImmediately)
{
	UACFCameraSubsystem* Cameras = GetACFSubsystem();
	if (!Preset || !Cameras || !Cameras->CanPlayCameraEffects())
		return false;

	ReleaseCameraEffect(bReplaceImmediately);

	FACFCameraEffectParams Params;
	Params.bUseSourceLocation = true;
	Params.SourceLocation = Source;
	Params.Instigator = this; // このComponentが破棄されたらACF側でも止まる。

	ActiveCameraEffect = Cameras->PlayCameraEffect(Preset, Params);
	return ActiveCameraEffect.IsValid();
}

// 自分が再生したEffectだけを止める（Stop All は使わない）。何度呼んでも安全。
void UCapturePresentationComponent::ReleaseCameraEffect(bool bImmediate)
{
	if (!ActiveCameraEffect.IsValid())
		return;

	if (UACFCameraSubsystem* Cameras = GetACFSubsystem())
	{
		Cameras->StopCameraEffect(ActiveCameraEffect, bImmediate);
	}

	ActiveCameraEffect.Invalidate();
}

void UCapturePresentationComponent::PlayMultiCaptureFeedback(const FVector& Source, ABoarBase* Boar)
{
	bMultiFeedbackPlayed = true;

	// 通常のEffectと重ねず入れ替える。同じフレームの複数Hitなら通常分は即座に消す。
	// Orbitカメラは入れ替えない（途中で入れ替えると視点が跳ぶ）。複数体は注視点をBoar群の中心へ移す（PresentCapturedBoar）。
	if (bUsingACFEffect && MultiCaptureCameraEffect && !IsValid(FocusProxy))
	{
		PlayCameraEffect(MultiCaptureCameraEffect, Source, SharedAge < CapturePresentation::SameFrameMultiCaptureWindow);
	}
}

ACaptureFocusProxy::ACaptureFocusProxy()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Focus"));
}

FVector UCapturePresentationComponent::ComputeFocusPoint(const ABoarBase* Boar) const
{
	if (!IsValid(Boar))
		return FVector::ZeroVector;

	if (const USkeletalMeshComponent* Mesh = Boar->GetMesh())
	{
		// 足元(0)〜頭頂(1)のうちFocusHeightRatioの高さ。
		return FCaptureCamera::GetFocusFromBounds(Mesh->Bounds.Origin, Mesh->Bounds.BoxExtent, FocusHeightRatio);
	}

	return Boar->GetActorLocation();
}

AActor* UCapturePresentationComponent::PlaceFocusProxy(const FVector& FocusPoint)
{
	if (IsValid(FocusProxy))
	{
		FocusProxy->SetActorLocation(FocusPoint);
		return FocusProxy;
	}

	FActorSpawnParameters Spawn;
	Spawn.Owner = GetOwner();
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Spawn.ObjectFlags |= RF_Transient;

	FocusProxy = GetWorld() ? GetWorld()->SpawnActor<ACaptureFocusProxy>(FocusPoint, FRotator::ZeroRotator, Spawn) : nullptr;
	return FocusProxy;
}

const UACFCameraNode_SpiralOrbit* UCapturePresentationComponent::FindSpiralOrbit(const UACFCameraSequence* Sequence) const
{
	if (!Sequence || Sequence->Shots.IsEmpty() || !Sequence->Shots[0].Preset)
		return nullptr;

	for (const UACFCameraNode* Node : Sequence->Shots[0].Preset->Nodes)
	{
		if (const auto* Orbit = Cast<UACFCameraNode_SpiralOrbit>(Node); Orbit && Orbit->bEnabled)
		{
			return Orbit;
		}
	}

	return nullptr;
}

float UCapturePresentationComponent::ComputeOrbitStartYaw(const UACFCameraNode_SpiralOrbit& Orbit, const FVector& Focus) const
{
	const auto* PC = Cast<APlayerController>(GetOwner());
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const FVector PawnLocation = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	return FCaptureCamera::GetOrbitStartYaw(Orbit.StartMode, Orbit.StartAngleOffset,
		PC ? TOptional<float>(PC->GetControlRotation().Yaw) : TOptional<float>(), Pawn ? &PawnLocation : nullptr, Focus);
}

bool UCapturePresentationComponent::IsOrbitFeasible(const UACFCameraSequence* Sequence, const FVector& Focus, const ABoarBase* Boar) const
{
	using namespace CapturePresentation;

	const UACFCameraNode_SpiralOrbit* Orbit = FindSpiralOrbit(Sequence);
	UWorld* World = GetWorld();
	if (!Orbit || !World)
		return Sequence != nullptr; // Orbit以外のShotはACF自身のFallback（Skip If Infeasible）に任せる。

	const auto* PC = Cast<APlayerController>(GetOwner());
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CaptureOrbitProbe), false);
	Query.AddIgnoredActor(Boar);

	if (PC && PC->GetPawn())
	{
		Query.AddIgnoredActor(PC->GetPawn());
	}

	if (IsValid(FocusProxy))
	{
		Query.AddIgnoredActor(FocusProxy);
	}

	// 螺旋の軌道を等間隔（各区間の中央）で調べ、注視点からカメラ位置までの途中で何かに当たる点を数える。
	const float StartYaw = ComputeOrbitStartYaw(*Orbit, Focus);
	const int32 Samples = FCaptureCamera::GetProbeSampleCount(OrbitProbeSamples);
	int32 Blocked = 0;

	for (int32 I = 0; I < Samples; ++I)
	{
		const float SampleTime = FCaptureCamera::GetProbeSampleTime(I, Samples, Orbit->Duration);
		const FACFCameraSpiralSample S = Orbit->SampleSpiral(Focus, StartYaw, SampleTime);
		const float Distance = FVector::Dist(S.LookAt, S.Location);

		FHitResult Hit;
		const bool bHit = World->SweepSingleByChannel(Hit, S.LookAt, S.Location, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(OrbitProbeRadius), Query);
		if (FCaptureCamera::IsProbeBlocked(bHit, Hit.Distance, Distance, OrbitMinClearanceRatio))
		{
			++Blocked;
		}
	}

	const float Fraction = static_cast<float>(Blocked) / Samples;
	const bool bFeasible = FCaptureCamera::IsOrbitFeasible(Blocked, Samples, OrbitMaxBlockedFraction);

	UE_LOG(LogREBoarGetch, Log, TEXT("[CaptureOrbit] 事前確認: %d/%d 点が塞がり（%.0f%%、上限 %.0f%%）-> %s"),
		Blocked, Samples, Fraction * 100.f, OrbitMaxBlockedFraction * 100.f,
		bFeasible ? TEXT("Orbitを再生") : TEXT("省略（通常カメラ）"));

	return bFeasible;
}

UACFCameraSequence* UCapturePresentationComponent::ResolveFocusSequence()
{
	// 1つのDataAsset（回転＋揺れ＋Collision＋時間）から毎回組み立てる。安価（Preset・Effect・Sequenceの3オブジェクト）で、
	// PIE中にDataAssetを変更しても次の捕獲から反映される。
	if (CameraPresentation)
	{
		if (UACFCameraSequence* Built = CameraPresentation->BuildSequence(this))
		{
			// プレイヤーと同じ転送では、捕獲確定の後に残留（光の筋→光の柱）が続くため、消えるまでカメラを残す。
			// 組み立てたSequenceはこの捕獲専用（Transient）なので書き換えてよい。
			if (SquashTransferProfile && SquashTransferProfile->GlowMaterial && !Built->Shots.IsEmpty())
			{
				float& ShotDuration = Built->Shots[0].Duration;
				ShotDuration = FMath::Max(ShotDuration, GetTotalDuration() + TransferResidualCameraHold);
			}

			return Built;
		}
	}

	return FocusSequence;
}

bool UCapturePresentationComponent::PlayFocusCamera(UACFCameraSequence* Sequence, AActor* Target)
{
	auto* PC = Cast<APlayerController>(GetOwner());
	UACFCameraSubsystem* Cameras = GetACFSubsystem();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	// ACFの通常カメラが出ていないとき（ACF無効・Sequencer・勝利カメラなど）は再生しない。従来のFallbackに任せる。
	if (!Sequence || !Cameras || !Pawn || !IsValid(Target) || !Cameras->CanPlayCameraEffects())
		return false;

	FACFCameraSequenceParams Params;

	// Attacker=Player（Spiral OrbitのStart Mode=Follow Target用）、Target=Focus Proxy（Orbitの中心。Boarが消えても残る）。
	Params.Attacker = Pawn;
	Params.Target = Target;

	// このComponentが破棄されたらACF側でも終わる。他の演出のSequenceは止めない。
	Params.Instigator = this;
	Params.bStopOtherSequences = false;

	FACFCameraSequenceHandle Previous = ActiveFocus;
	const FACFCameraSequenceHandle Started = Cameras->PlayCameraSequence(Sequence, Params);
	if (!Started.IsValid())
		return false;

	ActiveFocus = Started;
	ActiveFocusSequence = Sequence;

	// 新しい再生のRequestが出た後で前の再生を外す（同じPriorityでは後から出した要求が勝つので画面は跳ばない）。
	if (Previous.IsValid() && Previous != Started && Cameras->IsCameraSequencePlaying(Previous))
	{
		Cameras->CancelCameraSequence(Previous);
	}

	// デバッグ用の記録（実際のカメラ位置が注視点の周りを何度回ったかを測る）。
	OrbitFocusAtStart = Target->GetActorLocation();
	const UACFCameraNode_SpiralOrbit* Orbit = FindSpiralOrbit(Sequence);
	OrbitStartYaw = Orbit ? ComputeOrbitStartYaw(*Orbit, OrbitFocusAtStart) : 0.f;
	OrbitRealAge = 0.f;
	OrbitMeasure.Reset();
	OrbitTrail.Reset();

	CaptureAudio.StartOrbit(this, OrbitSound, OrbitSoundVolume, Orbit ? Orbit->Duration : 0.f, OrbitSoundFadeOutTime);

	return true;
}

void UCapturePresentationComponent::ReleaseFocusCamera(bool bCancel)
{
	// ACFは終了を同期通知するため、その通知から中断が再入しても同じSequenceを再度止めない。
	FACFCameraSequenceHandle Releasing = ActiveFocus;
	ActiveFocus.Invalidate();
	ActiveFocusSequence = nullptr;

	const TWeakObjectPtr<UCapturePresentationComponent> Self(this);
	if (UACFCameraSubsystem* Cameras = GetACFSubsystem(); Releasing.IsValid()
		&& Cameras && Cameras->IsCameraSequencePlaying(Releasing))
	{
		if (bCancel)
		{
			Cameras->CancelCameraSequence(Releasing);
		}
		else
		{
			Cameras->FinishCameraSequence(Releasing);
		}
	}

	if (!Self.IsValid())
		return;

	CaptureAudio.StopOrbit(this, !bCancel, OrbitSoundFadeOutTime);

	// Return Blend中もACFはRequestの最後の注視点を保持するので、Proxyは再生の終了と同時に破棄してよい。
	AActor* Proxy = FocusProxy;
	FocusProxy = nullptr;
	FocusPoints.Reset();
	if (IsValid(Proxy))
	{
		Proxy->Destroy();
	}
}

namespace CaptureOrbitDebug
{
	static int32 Enabled = 0;
	static FAutoConsoleVariableRef CVar(
		TEXT("Boar.Capture.OrbitDebug"),
		Enabled,
		TEXT("1 = 捕獲Orbitを描画（計画した螺旋・注視点・実カメラの軌跡）し、進行度・角度・半径・高さ・Handle・段階を画面に表示します。"));
}

void UCapturePresentationComponent::UpdateFocusCamera(float RealDelta)
{
	if (!ActiveFocus.IsValid())
		return;

	UACFCameraSubsystem* Cameras = GetACFSubsystem();
	auto* PC = Cast<APlayerController>(GetOwner());

	if (!Cameras || !Cameras->IsCameraSequencePlaying(ActiveFocus))
	{
		// Shotが終わりReturn BlendでTPSへ戻り始めた（またはACF側で終了した）。実カメラの計測結果を1行残す。
		UE_LOG(LogREBoarGetch, Log, TEXT("[CaptureOrbit] 終了: カメラは注視点の周りを %.0f 度移動、高さ %.0f -> %.0f cm、%.2f 秒（実時間）"),
			OrbitMeasure.Degrees, OrbitMeasure.GetMinHeightOrZero(), OrbitMeasure.GetMaxHeightOrZero(), OrbitRealAge);

		ReleaseFocusCamera(false);
		return;
	}

	OrbitRealAge += RealDelta;
	CaptureAudio.UpdateOrbit(this, OrbitRealAge, OrbitSoundFadeOutTime);
	const FVector Focus = IsValid(FocusProxy) ? FocusProxy->GetActorLocation() : OrbitFocusAtStart;

	// 実際に描画されたカメラ位置を注視点基準の円柱座標で測る（Yawは巻き戻して累積する）。
	if (PC && PC->PlayerCameraManager)
	{
		OrbitMeasure.AddCameraOffset(PC->PlayerCameraManager->GetCameraLocation() - Focus);

		if (CaptureOrbitDebug::Enabled)
		{
			OrbitTrail.Add(PC->PlayerCameraManager->GetCameraLocation());
		}
	}

	if (!CaptureOrbitDebug::Enabled)
		return;

#if ENABLE_DRAW_DEBUG
	using CapturePresentation::DebugSpiralSegments;

	const FACFCameraSequenceState State = Cameras->GetCameraSequenceState(ActiveFocus);
	const UACFCameraSequence* Sequence = ActiveFocusSequence;
	const UACFCameraNode_SpiralOrbit* Orbit = FindSpiralOrbit(Sequence);
	UWorld* World = GetWorld();

	DrawDebugSphere(World, Focus, 12.f, 8, FColor::Cyan, false, 0.f, SDPG_Foreground);

	FACFCameraSpiralSample Ideal;

	if (Orbit)
	{
		// 計画した螺旋（黄）と、その時刻の理想位置（緑の点）。実カメラの軌跡は白。
		FVector Prev = Orbit->SampleSpiral(Focus, OrbitStartYaw, 0.f).Location;

		for (int32 I = 1; I <= DebugSpiralSegments; ++I)
		{
			const float SampleTime = Orbit->Duration * I / static_cast<float>(DebugSpiralSegments);
			const FVector P = Orbit->SampleSpiral(Focus, OrbitStartYaw, SampleTime).Location;
			DrawDebugLine(World, Prev, P, FColor::Yellow, false, 0.f, SDPG_Foreground, 1.f);
			Prev = P;
		}

		Ideal = Orbit->SampleSpiral(Focus, OrbitStartYaw, State.ShotTime);
		DrawDebugPoint(World, Ideal.Location, 10.f, FColor::Green, false, 0.f, SDPG_Foreground);
	}

	for (int32 I = 1; I < OrbitTrail.Num(); ++I)
	{
		DrawDebugLine(World, OrbitTrail[I - 1], OrbitTrail[I], FColor::White, false, 0.f, SDPG_Foreground, 1.f);
	}

	// VFXの段階（命中からの実時間）。
	const float TeleportStart = GetTeleportStart();
	const float DataStart = HitStopDuration + SlowDuration;
	const float Commit = GetTotalDuration();

	const TCHAR* VFXPhase = TEXT("Done");

	if (OrbitRealAge < TeleportStart)
	{
		VFXPhase = TEXT("Impact");
	}
	else if (OrbitRealAge < DataStart)
	{
		VFXPhase = TEXT("Spiral (envelop)");
	}
	else if (OrbitRealAge < Commit)
	{
		VFXPhase = TEXT("Pillar + dissolve");
	}
	else if (OrbitRealAge < Commit + TeleportTailDuration)
	{
		VFXPhase = TEXT("Tail (particles)");
	}

	const TCHAR* CameraPhase = TEXT("Hold (return next)");

	if (!State.bInControl)
	{
		CameraPhase = TEXT("Waiting / interrupted");
	}
	else if (Orbit && State.ShotTime < Orbit->Duration)
	{
		CameraPhase = TEXT("Orbit");
	}

	if (GEngine)
	{
		// Component毎に固定のKeyを使い、画面上の表示を毎フレーム上書きする。
		const uint64 MessageKey = static_cast<uint64>(reinterpret_cast<UPTRINT>(this));
		GEngine->AddOnScreenDebugMessage(MessageKey, 0.f, FColor::Cyan, FString::Printf(
			TEXT("[CaptureOrbit] %s  handle=%s shot=%d t=%.2f/%.2f  progress=%.0f%%  angle(ideal)=%.0f/%.0f deg  angle(actual)=%.0f deg\n")
			TEXT("radius(ideal)=%.0f  height(ideal)=%.0f  height(actual)=%.0f..%.0f  focus=%s  VFX=%s"),
			CameraPhase, *ActiveFocus.ToString(), State.ShotIndex, State.ShotTime, State.ShotDuration, Ideal.Progress * 100.f,
			Ideal.AngleTravelled, Orbit ? Orbit->RotationDegrees : 0.f, OrbitMeasure.Degrees, Ideal.Radius, Ideal.Height,
			OrbitMeasure.MinHeight, OrbitMeasure.MaxHeight, *Focus.ToCompactString(), VFXPhase));
	}
#endif
}

void UCapturePresentationComponent::UpdateLingering(float RealDelta)
{
	for (int32 I = Lingering.Num() - 1; I >= 0; --I)
	{
		FCaptureLingeringVFX& L = Lingering[I];
		L.Age += RealDelta;

		if (IsValid(L.VFX))
		{
			L.VFX->SetDesiredAge(L.Age);
		}

		if (!IsValid(L.VFX) || L.Age >= L.EndAge)
		{
			if (IsValid(L.VFX))
			{
				L.VFX->DestroyComponent();
			}

			Lingering.RemoveAt(I);
		}
	}
}

void UCapturePresentationComponent::DestroyLingering()
{
	for (FCaptureLingeringVFX& L : Lingering)
	{
		if (IsValid(L.VFX))
		{
			L.VFX->DestroyComponent();
		}
	}

	Lingering.Reset();
}

float UCapturePresentationComponent::GetTeleportStart() const
{
	return FCaptureVisual::GetTeleportStart(MakeVisualTimeline(), TeleportLeadTime);
}

void UCapturePresentationComponent::StartTeleport(FCaptureVisualTarget& T)
{
	T.bTeleportStarted = true;

	const bool bPlayerVFX = T.bTransferStyle && SquashTransferProfile && SquashTransferProfile->TransferVFX;
	if ((!TeleportVFX && !bPlayerVFX) || !T.Boar.IsValid())
		return;

	// 足元を原点に、Boarの大きさをUser Parameterで渡す。Actorには付けない（Boarが消えても位置が残る）。
	TOptional<TPair<FVector, FVector>> Bounds;
	if (T.Mesh.IsValid())
	{
		Bounds.Emplace(T.Mesh->Bounds.Origin, T.Mesh->Bounds.BoxExtent);
	}
	const FCaptureTeleportShape Shape = FCaptureVisual::GetTeleportShape(T.CaptureLocation, Bounds.GetPtrOrNull());

	if (T.bTransferStyle && SquashTransferProfile->TransferVFX)
	{
		StartTransferStyleVFX(T, Shape);
		return;
	}

	T.TeleportVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TeleportVFX, Shape.Foot, FRotator::ZeroRotator,
		FVector::OneVector, false, false);
	if (!T.TeleportVFX)
		return;

	T.TeleportVFX->SetVariableLinearColor(TEXT("User.Color"), TeleportColor);
	T.TeleportVFX->SetVariableLinearColor(TEXT("User.CoreColor"), TeleportCoreColor);
	T.TeleportVFX->SetVariableFloat(TEXT("User.Radius"), Shape.Radius * TeleportVFXScale);
	T.TeleportVFX->SetVariableFloat(TEXT("User.Height"), Shape.Height * TeleportVFXScale);

	// Niagara内の時刻：0=テレポート開始、User.CommitTime=捕獲確定（Boar消失・Cage収容。Gameplayの時刻のまま）、
	// その後User.TailDurationで光柱が弱まり粒子が上空へ抜ける。
	const float CommitTime = FCaptureVisual::GetTeleportCommitTime(MakeVisualTimeline(), GetTeleportStart());
	T.TeleportVFX->SetVariableFloat(TEXT("User.CommitTime"), CommitTime);
	T.TeleportVFX->SetVariableFloat(TEXT("User.TransferDuration"), CommitTime);
	T.TeleportVFX->SetVariableFloat(TEXT("User.TailDuration"), TeleportTailDuration);

	// HitStop・Slow中もリングと同じ実時間で進める。年齢はUpdateTarget（確定後はUpdateLingering）から指定する。
	T.TeleportVFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
	T.TeleportVFX->SetCanRenderWhileSeeking(true);
	T.TeleportVFX->Activate(true);
}

FCaptureTimeControlSettings UCapturePresentationComponent::MakeTimeControlSettings() const
{
	FCaptureTimeControlSettings Settings;
	Settings.HitStopDuration = HitStopDuration;
	Settings.SlowDuration = SlowDuration;
	Settings.HitStopAnimRate = HitStopAnimRate;
	Settings.SlowAnimRate = SlowAnimRate;
	Settings.bMatchMovementToAnimation = bMatchMovementToAnimation;
	Settings.HitStopMoveScale = HitStopMoveScale;
	Settings.SlowMoveScale = SlowMoveScale;
	return Settings;
}

void UCapturePresentationComponent::ReleaseCameraShake()
{
	UCameraShakeBase* Shake = ActiveShake;
	APlayerCameraManager* Manager = ShakeManager.Get();
	ActiveShake = nullptr;
	ShakeManager.Reset();

	// Controllerのカメラ管理先が切り替わっても、開始したManagerだけに停止を依頼する。
	if (IsValid(Shake) && Manager)
	{
		Manager->StopCameraShake(Shake, true);
	}
}

// 共有状態の解放。正常終了・キャンセル・対象Destroy・Pause・EndPlayのどこから何度呼ばれても安全。
void UCapturePresentationComponent::RestoreSharedState()
{
	// Orbitカメラ（ActiveFocus）はここでは止めない。共有演出（約1.1秒）より長く回り、Shotの終わりにACFのReturn Blendで
	// 自然に戻る（UpdateFocusCameraが終了を検出）。止めるのはCancelPresentation・EndPlayだけ。Pause中はACFも止まる。

	LocalSlow.Restore();
	CameraPunchIn.Restore();
	ReleaseCameraShake();

	// Stage終了カメラ・Pause・キャンセルへ残さないよう即座に止める（正常終了時は既にEnvelopeが終わっている）。
	ReleaseCameraEffect(true);
	bUsingACFEffect = false;
}

// 対象ごとの見た目の復元とVFX破棄。一度だけ実行し、生成物の参照も手放す。
void UCapturePresentationComponent::RestoreTarget(FCaptureVisualTarget& T, bool bKeepTeleportTail)
{
	// 正常な確定（とBoarの消滅）では、テレポートVFXだけを余韻用に引き継ぐ（光柱が弱まり粒子が上空へ抜けるまで）。
	if (bKeepTeleportTail && !T.bRestored && IsValid(T.TeleportVFX))
	{
		FCaptureLingeringVFX L;
		L.VFX = T.TeleportVFX;
		L.Age = FMath::Max(0.f, T.Age - GetTeleportStart());
		L.EndAge = FMath::Max(L.Age, GetTotalDuration() - GetTeleportStart() + TeleportTailDuration);
		Lingering.Add(L);
		T.TeleportVFX = nullptr;
	}

	// 潰れる転送のビーム・データ片も、確定後に上空へ抜けきるまで残す。
	if (bKeepTeleportTail && !T.bRestored && IsValid(T.CompressVFX) && SquashTransferProfile)
	{
		const FBoarPlayerTransferDeparture Squash = *MakeSquashDeparture();
		FCaptureLingeringVFX L;
		L.VFX = T.CompressVFX;
		L.Age = FMath::Max(0.f, T.Age - MakeVisualTimeline().DataStart - Squash.GetSquashStart());
		L.EndAge = FMath::Max(L.Age, Squash.Squash.Duration + Squash.Compress.Duration + TeleportTailDuration);
		Lingering.Add(L);
		T.CompressVFX = nullptr;
	}

	if (!T.RestoreVisuals())
		return;

	if (T.Boar.IsValid())
	{
		T.Boar->OnDestroyed.RemoveDynamic(this, &ThisClass::OnTargetDestroyed);
	}
}

void UCapturePresentationComponent::CancelPresentation(bool bCommitCaptures)
{
	++CancellationGeneration;
	const auto* Stage = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;

	// 最後の捕獲でClearになった場合も、確定済みの短い和音は自然に終える。
	CaptureAudio.Stop(this, bCommitCaptures && Stage && Stage->GetStageState() == EBoarStageState::Cleared);

	// 先に演出リストと周囲Boarの減速を片付け、Gameplayへの通知が再入しても同じ対象を確定しない。
	// Clear・GameOver・Retry・Level破棄ではFocusカメラをカットで外し、次のカメラ（勝利カメラ等）へ持ち越さない。
	ReleaseFocusCamera(true);
	RestoreSharedState();
	bSharedActive = false;

	TArray<TWeakObjectPtr<ABoarBase>> Pending;

	for (auto& T : Targets)
	{
		Pending.Add(T.Boar);
		RestoreTarget(T);
	}

	Targets.Reset();

	for (auto& R : Receptions)
	{
		if (IsValid(R.VFX))
		{
			R.VFX->DestroyComponent();
		}
	}

	Receptions.Reset();

	DestroyLingering();

	// 確定待ちの所有者はGameMode。bCommitCaptures時は確定を依頼し（Stage終了後はGameMode側の判定で確定されない）、
	// そうでなければ（Level破棄・見た目だけの片付け）確定せずに確定待ちから外す。
	auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;
	if (!IsValid(Mode) || Pending.IsEmpty())
		return;

	if (!bCommitCaptures)
	{
		for (const TWeakObjectPtr<ABoarBase>& Boar : Pending)
		{
			Mode->DiscardPendingCapture(Boar);
		}

		return;
	}

	const TWeakObjectPtr<UCapturePresentationComponent> Self(this);
	const bool bWasCommitting = bCommittingCaptures;
	bCommittingCaptures = true;
	Mode->CompletePendingCaptures(Pending);
	if (Self.IsValid())
	{
		bCommittingCaptures = bWasCommitting;
	}
}

void UCapturePresentationComponent::OnTargetDestroyed(AActor* Actor)
{
	auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;

	for (int32 I = Targets.Num() - 1; I >= 0; --I)
	{
		if (Targets[I].Boar.Get() == Actor || !Targets[I].Boar.IsValid())
		{
			// 消えたBoarの捕獲は確定しない。確定待ちからも外す。
			if (IsValid(Mode))
			{
				Mode->DiscardPendingCapture(Targets[I].Boar);
			}

			RestoreTarget(Targets[I], true);
			Targets.RemoveAt(I);
		}
	}

	if (Targets.IsEmpty())
	{
		if (CaptureAudio.IsActive())
		{
			CaptureAudio.Stop(this);
		}

		RestoreSharedState();
		bSharedActive = false;
	}
}

void UCapturePresentationComponent::StartDataConversion(FCaptureVisualTarget& T)
{
	T.bDataStarted = true;

	// プレイヤーの転送と同じ見た目では、スキャンを終えてからグリッドの輪郭へ切り替える（UpdateTransferStyle）。
	// 上昇するデータ片は潰れる転送のVFXが出すため、Data Fragment VFX は使わない。
	if (T.bTransferStyle)
		return;

	ABoarBase* Boar = T.Boar.Get();
	USkeletalMeshComponent* Source = T.Mesh.Get();
	if (!Boar || !Source)
		return;

	if (DataMaterial && Source->GetSkeletalMeshAsset())
	{
		// 元のMeshと同じ姿勢で動く残像Proxyを作り、DataMaterialで描く（元のMeshとMaterialは変更しない）。
		USkeletalMeshComponent* Proxy = NewObject<USkeletalMeshComponent>(Boar, NAME_None, RF_Transient);
		Proxy->SetMobility(EComponentMobility::Movable);
		Proxy->SetupAttachment(Source->GetAttachParent() ? Source->GetAttachParent() : Boar->GetRootComponent());
		Proxy->SetRelativeTransform(Source->GetRelativeTransform());
		Proxy->SetSkeletalMeshAsset(Source->GetSkeletalMeshAsset());
		Proxy->SetLeaderPoseComponent(Source);
		Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Proxy->SetGenerateOverlapEvents(false);
		Proxy->SetCanEverAffectNavigation(false);
		Proxy->SetCastShadow(false);

		T.DataMaterial = UMaterialInstanceDynamic::Create(DataMaterial, this);
		T.DataMaterial->SetVectorParameterValue(TEXT("GlowColor"), CaptureColor);
		T.DataMaterial->SetScalarParameterValue(TEXT("CaptureMinZ"), T.CaptureMinZ);
		T.DataMaterial->SetScalarParameterValue(TEXT("CaptureHeight"), T.CaptureHeight);
		T.DataMaterial->SetScalarParameterValue(TEXT("DissolveProgress"), 0.f);

		for (int32 Slot = 0; Slot < FMath::Max(1, Proxy->GetNumMaterials()); ++Slot)
		{
			Proxy->SetMaterial(Slot, T.DataMaterial);
		}

		Proxy->RegisterComponent();
		T.DataMesh = Proxy;
		Source->SetVisibility(false, false);
	}

	// 上昇するデータ粒子はNiagaraが生成・移動・消失させる。C++は開始と、実時間の進行・終了時刻・色だけを渡す。
	if (!DataFragmentVFX)
		return;

	T.DataVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DataFragmentVFX, T.CaptureLocation,
		FRotator::ZeroRotator, FVector::OneVector, false, false);
	if (!T.DataVFX)
		return;

	T.DataVFX->SetVariableLinearColor(TEXT("User.Color"), CaptureColor);
	T.DataVFX->SetVariableFloat(TEXT("User.FragmentEndTime"), CaptureDissolveDuration + TransferFinishDuration);
	T.DataVFX->SetVariableFloat(TEXT("User.FragmentFadeTime"), TransferFinishDuration);

	// HitStop・SlowMotion中もリングと同じ実時間で進めるため、年齢はOnWorldTickから指定する。
	T.DataVFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
	T.DataVFX->SetCanRenderWhileSeeking(true);
	T.DataVFX->Activate(true);
}

TOptional<FBoarPlayerTransferDeparture> UCapturePresentationComponent::MakeSquashDeparture() const
{
	if (!SquashTransferProfile)
		return {};

	return SquashTransferProfile->Departure.FitTo(CaptureDissolveDuration + TransferFinishDuration);
}

void UCapturePresentationComponent::SpawnCompressVFX(FCaptureVisualTarget& T, const FBoarPlayerTransferDeparture& Squash)
{
	T.bSquashStarted = true;
	if (!Squash.CompressVFX || !IsValid(T.DataMesh))
		return;

	const FVector Center = T.DataMesh->Bounds.Origin;
	const FVector Pivot(Center.X, Center.Y, T.CaptureMinZ + T.CaptureHeight * Squash.Shape.PivotHeight);
	T.CompressVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Squash.CompressVFX, Pivot, FRotator::ZeroRotator,
		FVector::OneVector, false, false, ENCPoolMethod::None, true);
	if (!T.CompressVFX)
		return;

	// プレイヤーの転送と同じSystemを、捕獲の色・Boarの大きさで出す。年齢はUpdateDataConversionから実時間で指定する。
	const FVector Extent = T.DataMesh->Bounds.BoxExtent;
	// プレイヤーの転送と同じ色にする（Squash Transfer Profile の Color / Core Color）。
	T.CompressVFX->SetVariableLinearColor(BoarPlayerTransferParam::Color, SquashTransferProfile->Color);
	T.CompressVFX->SetVariableLinearColor(BoarPlayerTransferParam::CoreColor, SquashTransferProfile->CoreColor);
	T.CompressVFX->SetVariableFloat(BoarPlayerTransferParam::Radius, CapturePresentation::GetTransferStyleRadius(Extent));
	T.CompressVFX->SetVariableFloat(BoarPlayerTransferParam::Height, T.CaptureHeight);
	T.CompressVFX->SetVariableFloat(BoarPlayerTransferParam::SquashDuration, Squash.Squash.Duration);
	T.CompressVFX->SetVariableFloat(BoarPlayerTransferParam::BurstTime, Squash.Squash.Duration + Squash.Compress.Duration);
	T.CompressVFX->SetVariableFloat(BoarPlayerTransferParam::TailDuration, TeleportTailDuration);
	T.CompressVFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
	T.CompressVFX->SetCanRenderWhileSeeking(true);
	T.CompressVFX->Activate(true);

	UE_LOG(LogREBoarGetch, Log, TEXT("[Capture] %s の残像が潰れ始めました（潰れ%.2f秒・圧縮%.2f秒）"),
		*GetNameSafe(T.Boar.Get()), Squash.Squash.Duration, Squash.Compress.Duration);
}

void UCapturePresentationComponent::UpdateTransferStyle(FCaptureVisualTarget& T, const FCaptureVisualTimeline& Timeline,
	const FBoarPlayerTransferDeparture& Squash)
{
	const float DataAge = T.Age - Timeline.DataStart;

	if (T.Glow && !IsValid(T.DataMesh))
	{
		if (DataAge < 0.f)
		{
			// 命中からデータ化まで：全身がプレイヤーと同じ発光で、エネルギーが集まるにつれて強くなる（命中フラッシュも同じ強さの曲線）。
			T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount,
				FCaptureVisual::SampleGlow(T.Age, Timeline, MakeGlowSettings()).Amount);
		}
		else
		{
			// データ化：頭から足元へスキャン線が下り、通った所からグリッドの輪郭へ変わる（線より上がグリッド）。
			T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::ScanReverse, 1.f);
			T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress,
				FMath::Clamp(DataAge / FMath::Max(KINDA_SMALL_NUMBER, Squash.ScanDuration), 0.f, 1.f));
			T.Glow->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);
		}
	}

	// スキャンを終えたら、同じ姿勢のグリッドの輪郭（代理Mesh）へ切り替える。この後、潰れて圧縮される。
	if (T.bDataStarted && DataAge >= Squash.ScanDuration && !IsValid(T.DataMesh))
	{
		CreateFormProxy(T);
	}
}

void UCapturePresentationComponent::CreateFormProxy(FCaptureVisualTarget& T)
{
	USkeletalMeshComponent* Source = T.Mesh.Get();
	UMaterialInterface* Form = SquashTransferProfile ? SquashTransferProfile->HologramMaterial.Get() : nullptr;
	if (!T.Boar.IsValid() || !Source || !Source->GetSkeletalMeshAsset() || !Form)
		return;

	USkeletalMeshComponent* Proxy = NewObject<USkeletalMeshComponent>(T.Boar.Get(), NAME_None, RF_Transient);
	Proxy->SetMobility(EComponentMobility::Movable);
	Proxy->SetupAttachment(Source->GetAttachParent() ? Source->GetAttachParent() : T.Boar->GetRootComponent());
	Proxy->SetRelativeTransform(Source->GetRelativeTransform());
	Proxy->SetSkeletalMeshAsset(Source->GetSkeletalMeshAsset());
	Proxy->SetLeaderPoseComponent(Source);
	Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Proxy->SetGenerateOverlapEvents(false);
	Proxy->SetCanEverAffectNavigation(false);
	Proxy->SetCastShadow(false);

	T.DataMaterial = UMaterialInstanceDynamic::Create(Form, this);
	T.DataMaterial->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, SquashTransferProfile->Color);
	T.DataMaterial->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, T.CaptureMinZ);
	T.DataMaterial->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, T.CaptureHeight);
	T.DataMaterial->SetScalarParameterValue(BoarPlayerTransferParam::DissolveProgress, 1.f);
	T.DataMaterial->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);

	for (int32 Slot = 0; Slot < FMath::Max(1, Proxy->GetNumMaterials()); ++Slot)
	{
		Proxy->SetMaterial(Slot, T.DataMaterial);
	}

	Proxy->RegisterComponent();
	T.DataMesh = Proxy;

	// 元のMeshは隠し、発光のOverlayも元へ戻す（RestoreVisualsで表示は戻る）。
	if (T.Glow && Source->GetOverlayMaterial() == T.Glow)
	{
		Source->SetOverlayMaterial(T.OriginalOverlay);
	}
	Source->SetVisibility(false, false);
}

void UCapturePresentationComponent::StartTransferStyleVFX(FCaptureVisualTarget& T, const FCaptureTeleportShape& Shape)
{
	const UBoarPlayerTransferProfile* Profile = SquashTransferProfile;
	const FBoarPlayerTransferDeparture Squash = *MakeSquashDeparture();

	T.TeleportVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Profile->TransferVFX, Shape.Foot + FVector(0, 0, Profile->VFXLift),
		FRotator::ZeroRotator, FVector::OneVector, false, false, ENCPoolMethod::None, true);
	if (!T.TeleportVFX)
		return;

	// Niagara内の時刻：0＝テレポート開始（エネルギー収束）、データ化の開始でスキャンが下り始め、データの塊が弾ける捕獲確定の瞬間がフラッシュ。
	const float ScanStart = FMath::Max(0.f, MakeVisualTimeline().DataStart - GetTeleportStart());
	T.TeleportVFX->SetVariableLinearColor(BoarPlayerTransferParam::Color, Profile->Color);
	T.TeleportVFX->SetVariableLinearColor(BoarPlayerTransferParam::CoreColor, Profile->CoreColor);
	const float Radius = IsValid(T.Mesh.Get()) ? CapturePresentation::GetTransferStyleRadius(T.Mesh->Bounds.BoxExtent) : Shape.Radius;
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::Radius, Radius * Profile->VFXScale);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::Height, Shape.Height * Profile->VFXScale);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::FormTime, ScanStart);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::ScanTime, ScanStart);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::FlashTime, ScanStart + Squash.GetTotalDuration());
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::ScanDuration, Squash.ScanDuration);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::FlashScale, Squash.FlashScale);
	// 消える側の残留（光の筋→光の点→光の玉→光の柱）はCompress VFXが出すため、到着用の火花・光の粒は出さない。
	T.TeleportVFX->SetVariableInt(BoarPlayerTransferParam::SparkCount, 0);
	T.TeleportVFX->SetVariableInt(BoarPlayerTransferParam::MoteCount, 0);
	T.TeleportVFX->SetVariableFloat(BoarPlayerTransferParam::TailDuration, TeleportTailDuration);
	T.TeleportVFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
	T.TeleportVFX->SetCanRenderWhileSeeking(true);
	T.TeleportVFX->Activate(true);
}

void UCapturePresentationComponent::StartCageReception(const FVector& Location)
{
	using namespace CapturePresentation;

	// 未設定時は別アセットで代用せずスキップする（BeginPlayでError報告済み）。
	UNiagaraSystem* System = CageReceptionVFX.Get();
	if (!System)
		return;

	FCaptureReception R;
	R.VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System,
		Location - FVector(0, 0, CaptureRingHeightOffset),
		FRotator::ZeroRotator, FVector(VFXScale * FCaptureVisual::ReceptionSpawnScale), false, false);

	if (R.VFX)
	{
		R.VFX->SetVariableLinearColor(TEXT("User.Color"),
			FLinearColor(ReceptionColor.R, ReceptionColor.G, ReceptionColor.B, FCaptureVisual::ReceptionAlpha));
		R.VFX->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
		R.VFX->SetCanRenderWhileSeeking(true);
		R.VFX->Activate(true);
		Receptions.Add(R);
	}
}

void UCapturePresentationComponent::OnWorldTick(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld())
		return;

	// Hit Stop・Slow中もWorldの時間は止めないが、演出は常に実時間で進める。
	const double Now = World->GetRealTimeSeconds();
	const float RealDelta = FMath::Max(0.f, float(Now - LastRealTime));
	LastRealTime = Now;

	// Orbitカメラと余韻VFXは捕獲確定の後も続くので、それらが残っている間も進める（Stage終了・中断で確実に止めるため）。
	const bool bNothingToUpdate = Targets.IsEmpty() && Receptions.IsEmpty() && Lingering.IsEmpty()
		&& !ActiveFocus.IsValid() && !IsValid(FocusProxy) && !CaptureAudio.HasConfirmationVoice();

	if (bNothingToUpdate)
		return;

	auto* Mode = World->GetAuthGameMode<ABoarGameMode>();
	if (Mode && Mode->GetStageState() != EBoarStageState::Playing)
	{
		CancelPresentation();
		return;
	}

	// Pause中は演出を進めないが、周囲のBoarやカメラを減速したままにはしない。
	if (UGameplayStatics::IsGamePaused(this))
	{
		RestoreSharedState();
		return;
	}

	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->GetPawn())
	{
		CancelPresentation();
		return;
	}

	// 実行順：共有演出 → 個別対象 → 共有状態の解放 → 捕獲確定 → Cage受信。順序は従来どおり。
	if (bSharedActive)
	{
		UpdateSharedFeedback(RealDelta);
	}

	if (CaptureAudio.IsActive())
	{
		CaptureAudio.Update(this, RealDelta, MakeCaptureAudioTimeline(), AudioSettings);
	}

	TArray<TWeakObjectPtr<ABoarBase>> Finished;
	UpdateTargets(RealDelta, Finished);

	// Gameplayへ通知する前に共有状態（局所減速・カメラ）を戻す。この通知から既存のClear処理が始まることがあるため。
	if (Targets.IsEmpty())
	{
		RestoreSharedState();
		bSharedActive = false;
	}

	if (!CommitFinishedCaptures(Mode, Finished))
		return;

	if (Targets.IsEmpty() && CaptureAudio.IsActive())
	{
		CaptureAudio.Stop(this);
	}

	UpdateReceptions(RealDelta, Mode);
	UpdateLingering(RealDelta);
	UpdateFocusCamera(RealDelta);
}

// Hit Stop・Slow・Camera Punch In・効果音（Net 1回につき1組）。
void UCapturePresentationComponent::UpdateSharedFeedback(float RealDelta)
{
	using namespace CapturePresentation;

	SharedAge += RealDelta;

	// Hit Stop → Slow → 通常速度。毎回値を設定し直すので、Pause解除後も同じ段階の減速へ戻る。
	const FCaptureTimeControlSettings Settings = MakeTimeControlSettings();
	if (const ECaptureTimePhase Phase = FCaptureTimeControl::GetPhase(SharedAge, Settings);
		Phase != ECaptureTimePhase::Normal)
	{
		LocalSlow.Apply(FCaptureTimeControl::GetScale(Phase, Settings));
	}
	else
	{
		LocalSlow.Restore();
	}

	CameraPunchIn.Update(CameraZoomAmount, SharedAge, CameraDuration);

	if (SharedAge >= FMath::Max(GetTotalDuration(), CameraDuration))
	{
		RestoreSharedState();
		bSharedActive = false;
	}
}

// 全対象を更新し、演出を終えた対象を後片付けしてOutFinishedへ（捕獲順を保って）入れる。
void UCapturePresentationComponent::UpdateTargets(float RealDelta, TArray<TWeakObjectPtr<ABoarBase>>& OutFinished)
{
	for (int32 I = Targets.Num() - 1; I >= 0; --I)
	{
		auto& T = Targets[I];
		if (!UpdateTarget(T, RealDelta))
			continue;

		OutFinished.Insert(T.Boar, 0);
		RestoreTarget(T, true);
		Targets.RemoveAt(I);
	}
}

// 1体分の発光・リング・データ化・データ粒子を進める。演出が終わった（または対象が無効になった）らtrue。
bool UCapturePresentationComponent::UpdateTarget(FCaptureVisualTarget& T, float RealDelta)
{
	T.Age += RealDelta;
	const FCaptureVisualTimeline Timeline = MakeVisualTimeline();

	T.UpdateGlowAndRing(Timeline, MakeGlowSettings(), CaptureColor, VFXScale);

	// ---- 青白いテレポート光：データ化の少し前に出し、転送完了（捕獲確定）で終わる ----
	if (!T.bTeleportStarted && T.Age >= GetTeleportStart())
	{
		StartTeleport(T);
	}

	if (IsValid(T.TeleportVFX))
	{
		T.TeleportVFX->SetDesiredAge(FMath::Max(0.f, T.Age - GetTeleportStart()));
	}

	// ---- データ化（Dissolve → 上昇しながら吸い込まれる） ----
	if (T.Age >= Timeline.DataStart && !T.bDataStarted)
	{
		StartDataConversion(T);
	}

	const TOptional<FBoarPlayerTransferDeparture> Squash = MakeSquashDeparture();
	if (Squash && T.bTransferStyle)
	{
		UpdateTransferStyle(T, Timeline, *Squash);
	}

	if (Squash && T.bDataStarted && !T.bSquashStarted && T.Age - Timeline.DataStart >= Squash->GetSquashStart())
	{
		SpawnCompressVFX(T, *Squash);
	}

	T.UpdateDataConversion(Timeline, TransferEndWidthScale, TransferRiseDistance, Squash.GetPtrOrNull());

	return !T.Boar.IsValid() || !T.Boar->IsCaptured() || T.Age >= GetTotalDuration();
}

// 演出を終えた対象をGameModeへ通知し、確定（収容）できたBoarにだけCage受信演出を出す。
// 確定可否・二重確定防止・収容数の再集計はGameModeが担当する（タイミングは従来どおり）。
bool UCapturePresentationComponent::CommitFinishedCaptures(ABoarGameMode* Mode,
	const TArray<TWeakObjectPtr<ABoarBase>>& Finished)
{
	if (!Mode || Finished.IsEmpty())
		return true;

	// 確定前の位置を控え、収容で移動したBoarだけを受信演出の対象にする。
	TMap<TWeakObjectPtr<ABoarBase>, FVector> CaptureLocations;

	for (const TWeakObjectPtr<ABoarBase>& Boar : Finished)
	{
		if (Boar.IsValid() && Boar->IsCaptured())
		{
			CaptureLocations.Add(Boar, Boar->GetActorLocation());
		}
	}

	// 確定通知中にClear要求などで状態が変わっても、HasPendingCaptures()は通知中をtrueで返す。
	// 通知の中でこのComponentが破棄されることがあるため、戻ったら生存を確認する。
	const TWeakObjectPtr<UCapturePresentationComponent> Self(this);
	const uint32 PreviousCancellation = CancellationGeneration;
	const bool bWasCommitting = bCommittingCaptures;
	bCommittingCaptures = true;
	const TArray<ABoarBase*> Confirmed = Mode->CompletePendingCaptures(Finished);

	if (!Self.IsValid())
		return false;

	bCommittingCaptures = bWasCommitting;
	// 同期通知の中でキャンセルされた場合は、既に破棄した演出に新しい受信VFXや確定音を足さない。
	if (CancellationGeneration != PreviousCancellation)
		return false;

	ConfirmCaptureAudio(Confirmed);

	for (ABoarBase* Boar : Confirmed)
	{
		const FVector* Before = CaptureLocations.Find(Boar);
		if (Before && IsValid(Boar) && Boar->IsCaptured()
			&& !Boar->GetActorLocation().Equals(*Before, CapturePresentation::HousedMoveTolerance))
		{
			StartCageReception(Boar->GetActorLocation());
		}
	}

	return true;
}

// Cage受信エフェクトを進め、終わったものを破棄する。全演出が終わったら収容数を再通知する。
void UCapturePresentationComponent::UpdateReceptions(float RealDelta, ABoarGameMode* Mode)
{
	const bool bHadReceptions = !Receptions.IsEmpty();

	for (int32 I = Receptions.Num() - 1; I >= 0; --I)
	{
		FCaptureReception& R = Receptions[I];
		R.Age += RealDelta;

		if (IsValid(R.VFX))
		{
			R.VFX->SetDesiredAge(R.Age);

			// 広がりながら薄くなる。
			const FCaptureRingSample Ring = FCaptureVisual::SampleReception(R.Age, CageReceptionDuration);
			R.VFX->SetVariableLinearColor(TEXT("User.Color"),
				FLinearColor(ReceptionColor.R, ReceptionColor.G, ReceptionColor.B, Ring.Alpha));
			R.VFX->SetWorldScale3D(FVector(VFXScale * Ring.ScaleMultiplier));
		}

		if (R.Age >= CageReceptionDuration || !IsValid(R.VFX))
		{
			if (IsValid(R.VFX))
			{
				R.VFX->DestroyComponent();
			}

			Receptions.RemoveAt(I);
		}
	}

	if (bHadReceptions && Receptions.IsEmpty() && Targets.IsEmpty() && Mode)
	{
		Mode->RefreshHousedBoarCount();
	}
}
