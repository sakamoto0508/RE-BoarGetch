#include "Component/SpecialCoinPresentationComponent.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Stage/SpecialCoin.h"

namespace SpecialCoinPresentation
{
	/** 縮小し切ったときのScaleの下限。0のTransformは向きが求まらず警告の元になるため、見えない大きさで止める。 */
	constexpr float MinVisibleScale = 0.001f;

	/** 発光の強さがこれ以上変わったときだけ子のMeshへ渡す（毎フレームのRender State更新を避ける）。 */
	constexpr float GlowUpdateThreshold = 0.01f;

	/** 星の色を受け取るNiagaraのUser Parameter名（コインの各Systemで共通）。 */
	const FName ColorParameter(TEXT("User.Color"));

	/** カメラへの向き（World、水平の単位ベクトル）を受け取るUser Parameter名。星をカメラから見た並びに置くために使う。 */
	const FName ToCameraParameter(TEXT("User.ToCamera"));

	/** ふちの星の半径・手前へ浮かせる距離（等倍でのcm）を受け取るUser Parameter名。 */
	const FName RimRadiusParameter(TEXT("User.RimRadius"));
	const FName SurfaceOffsetParameter(TEXT("User.SurfaceOffset"));

	/** Locationから見たカメラの向き（水平の単位ベクトル）を返す。カメラが無い・真上にある場合はfalse。 */
	bool FindDirectionToCamera(const UObject* WorldContext, const FVector& Location, FVector& OutDirection)
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(WorldContext, 0);
		if (Camera == nullptr)
			return false;

		OutDirection = (Camera->GetCameraLocation() - Location).GetSafeNormal2D();
		return !OutDirection.IsZero();
	}
}

USpecialCoinPresentationComponent::USpecialCoinPresentationComponent()
{
	// 待機・取得演出のある間だけTickする。保存済みで出現しないコインはTickを始めない。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetCanEverAffectNavigation(false);
}

void USpecialCoinPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseRelativeTransform = GetRelativeTransform();

	// 同じ周期のコインが揃って動かないよう、初期の位相をばらす（見た目だけの乱数）。
	IdleState.SpinDegrees = FMath::FRandRange(0.f, 360.f);
	IdleState.BobPhase = FMath::FRand();

	ASpecialCoin* Coin = Cast<ASpecialCoin>(GetOwner());
	OwnerCoin = Coin;
	if (Coin == nullptr || Coin->IsCollected())
	{
		// 保存済みのコインはASpecialCoin::BeginPlayで非表示になっている。演出を始めない。
		return;
	}

	CollectRequestedHandle = Coin->OnCollectPresentationRequested().AddUObject(
		this, &USpecialCoinPresentationComponent::HandleCollectRequested);
	ApplyPose(0.f, 1.f, 0.f);
	SetComponentTickEnabled(true);
	ResetShine();
	StartSparkle();
}

void USpecialCoinPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroy・Retry・Level遷移で星・購読を残さない。所有コインが先にEndPlayしていても弱参照で安全に外す。
	if (SparkleComponent)
	{
		SparkleComponent->DestroyComponent();
		SparkleComponent = nullptr;
	}
	if (ASpecialCoin* Coin = OwnerCoin.Get())
	{
		Coin->OnCollectPresentationRequested().Remove(CollectRequestedHandle);
	}
	CollectRequestedHandle.Reset();
	OwnerCoin.Reset();
	Super::EndPlay(EndPlayReason);
}

void USpecialCoinPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                      FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bCollectFinished)
	{
		SetComponentTickEnabled(false);
		return;
	}

	if (!bPlayingCollect)
	{
		IdleState = FSpecialCoinMotion::Advance(IdleState, DeltaTime, IdleMotion);
		ApplyPose(FSpecialCoinMotion::GetBobOffset(IdleState, IdleMotion), 1.f, 0.f);
		UpdateShine(DeltaTime);
		return;
	}

	CollectElapsed += DeltaTime;
	IdleState = FSpecialCoinMotion::Advance(IdleState, DeltaTime, IdleMotion, CollectTimeline.SpinSpeedMultiplier);
	const FSpecialCoinCollectPose Pose = FSpecialCoinMotion::EvaluateCollect(CollectElapsed, CollectTimeline);

	// 星は拡大の頂点で1回だけ。Duration直前にPauseされても、再開後の最初のTickで取りこぼさない。
	if (!bCollectBurstSpawned && CollectElapsed >= CollectTimeline.PopEndTime)
	{
		bCollectBurstSpawned = true;
		if (CollectEffect)
		{
			if (UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				this, CollectEffect, GetComponentLocation(), FRotator::ZeroRotator, FVector::OneVector, true, true,
				ENCPoolMethod::AutoRelease))
			{
				Burst->SetVariableLinearColor(SpecialCoinPresentation::ColorParameter, CollectStarColor);
			}
		}
	}

	if (Pose.bFinished)
	{
		FinishCollect();
		return;
	}
	ApplyPose(CollectStartBob + Pose.Rise, Pose.Scale, Pose.Glow);
}

void USpecialCoinPresentationComponent::HandleCollectRequested()
{
	if (bPlayingCollect || bCollectFinished)
		return;

	bPlayingCollect = true;
	CollectElapsed = 0.f;
	CollectStartBob = FSpecialCoinMotion::GetBobOffset(IdleState, IdleMotion);
	// 取得の発光と重ならないよう、反射は途中でも消す。星は発生だけを止め、出ている粒は取得の星に混ざって消える。
	ResetShine();
	if (SparkleComponent)
	{
		SparkleComponent->Deactivate();
	}

	// SEは取得成立の瞬間に1回だけ。音量・Pause時の扱いはAudio Managerの方針に任せる。
	if (CollectSound)
	{
		const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
		{
			Audio->PlaySoundEffectAtLocation(this, CollectSound, GetComponentLocation());
		}
	}

	// Tickが動かない状況（Componentの登録解除中など）では演出を進められないため、見た目を残さないよう即座に終える。
	if (!IsRegistered() || !PrimaryComponentTick.IsTickFunctionRegistered())
	{
		FinishCollect();
		return;
	}
	SetComponentTickEnabled(true);
}

void USpecialCoinPresentationComponent::ApplyPose(float Rise, float Scale, float Glow)
{
	const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(IdleState.SpinDegrees));
	FTransform Pose = BaseRelativeTransform;
	Pose.SetRotation(Spin * BaseRelativeTransform.GetRotation());
	Pose.AddToTranslation(FVector(0.f, 0.f, Rise));
	Pose.SetScale3D(BaseRelativeTransform.GetScale3D() * FMath::Max(Scale, SpecialCoinPresentation::MinVisibleScale));
	SetRelativeTransform(Pose);
	ApplyGlow(Glow);
}

void USpecialCoinPresentationComponent::ApplyGlow(float Glow)
{
	if (FMath::Abs(Glow - AppliedGlow) < SpecialCoinPresentation::GlowUpdateThreshold)
		return;

	AppliedGlow = Glow;
	TArray<USceneComponent*> Children;
	GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children)
	{
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Child))
		{
			Primitive->SetCustomPrimitiveDataFloat(GlowPrimitiveDataIndex, Glow);
		}
	}
}

void USpecialCoinPresentationComponent::StartSparkle()
{
	if (!SparkleEffect || SparkleComponent)
		return;

	SparkleComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		SparkleEffect, this, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
	if (SparkleComponent)
	{
		SparkleComponent->SetVariableLinearColor(SpecialCoinPresentation::ColorParameter, TwinkleColor);
	}
}

void USpecialCoinPresentationComponent::UpdateShine(float DeltaTime)
{
	FVector ToCamera;
	if (!SpecialCoinPresentation::FindDirectionToCamera(this, GetComponentLocation(), ToCamera))
		return;

	if (SparkleComponent)
	{
		SparkleComponent->SetVariableVec3(SpecialCoinPresentation::ToCameraParameter, ToCamera);
	}

	const FVector Face = GetForwardVector();
	const float DegreesUntilFacing = FSpecialCoinMotion::GetDegreesUntilFacing(
		Face.Rotation().Yaw, ToCamera.Rotation().Yaw, IdleMotion.SpinDegreesPerSecond);
	const bool bReachedStart = FSpecialCoinMotion::ShouldStartShine(
		PreviousDegreesUntilFacing, DegreesUntilFacing, IdleMotion.SpinDegreesPerSecond, ShineMotion);
	PreviousDegreesUntilFacing = DegreesUntilFacing;

	if (ShineElapsed < 0.f)
	{
		ShineCooldown -= DeltaTime;
		if (ShineCooldown > 0.f || !bReachedStart)
			return;
		ShineElapsed = 0.f;
	}
	else
	{
		ShineElapsed += DeltaTime;
	}

	const float Progress = ShineElapsed / FMath::Max(ShineMotion.SweepDuration, UE_KINDA_SMALL_NUMBER);
	// 終了の判定より先に出す。FlareRatioが1でも、1フレームで帯が抜け切っても取りこぼさない。
	if (!bShineFlareSpawned && Progress >= ShineMotion.FlareRatio)
	{
		bShineFlareSpawned = true;
		SpawnShineFlare(ToCamera);
	}
	if (Progress >= 1.f)
	{
		ResetShine();
		return;
	}

	// 帯はカメラから見て左下から右上へ走らせる。裏面が見えているときはMeshのY軸が左右逆になるので、向きを反転して渡す。
	ApplyShine(Progress, FVector::DotProduct(Face, ToCamera) > 0.f ? -1.f : 1.f);
}

void USpecialCoinPresentationComponent::SpawnShineFlare(const FVector& ToCamera)
{
	if (!TwinkleEffect)
		return;

	// 星の並びはNiagara側がカメラへの向きから決める。コインの中心に付けるので、浮遊には付いて行き、回転では流れない。
	if (UNiagaraComponent* Flare = UNiagaraFunctionLibrary::SpawnSystemAttached(
		TwinkleEffect, this, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, true,
		ENCPoolMethod::AutoRelease))
	{
		Flare->SetVariableLinearColor(SpecialCoinPresentation::ColorParameter, TwinkleColor);
		Flare->SetVariableVec3(SpecialCoinPresentation::ToCameraParameter, ToCamera);
		Flare->SetVariableFloat(SpecialCoinPresentation::RimRadiusParameter, TwinkleRadius);
		Flare->SetVariableFloat(SpecialCoinPresentation::SurfaceOffsetParameter, TwinkleSurfaceOffset);
	}
}

void USpecialCoinPresentationComponent::ResetShine()
{
	if (ShineElapsed >= 0.f)
	{
		ApplyShine(0.f, 0.f);
	}
	ShineElapsed = -1.f;
	bShineFlareSpawned = false;
	ShineCooldown = FMath::FRandRange(TwinkleIntervalMin, FMath::Max(TwinkleIntervalMin, TwinkleIntervalMax));
}

void USpecialCoinPresentationComponent::ApplyShine(float Position, float Side)
{
	TArray<USceneComponent*> Children;
	GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children)
	{
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Child))
		{
			Primitive->SetCustomPrimitiveDataVector2(ShinePrimitiveDataIndex, FVector2D(Position, Side));
		}
	}
}

void USpecialCoinPresentationComponent::FinishCollect()
{
	if (bCollectFinished)
		return;

	bCollectFinished = true;
	bPlayingCollect = false;
	if (AActor* Owner = GetOwner())
	{
		Owner->SetActorHiddenInGame(true);
	}
	SetComponentTickEnabled(false);
}
