#include "Component/HealPickupPresentationComponent.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace HealPickupPresentation
{
	/** 縮小し切ったときのScaleの下限。0のTransformは向きが求まらず警告の元になるため、見えない大きさで止める。 */
	constexpr float MinVisibleScale = 0.001f;

	/** 発光の倍率がこれ以上変わったときだけマテリアルへ渡す（毎フレームの更新を避ける）。 */
	constexpr float GlowUpdateThreshold = 0.01f;

	/** NS_HealPickupRestore のUser Parameter名（ue_heal_restore_rings.py が作る）。 */
	const FName ScaleParameter(TEXT("User.Scale"));
	const FName RadiusParameter(TEXT("User.FrameHalfExtent"));
	const FName BaseHeightParameter(TEXT("User.BaseHeight"));
	const FName BodyHeightParameter(TEXT("User.FrameHeight"));
	const FName RingStartParameter(TEXT("User.RingStart"));
	const FName RingEndParameter(TEXT("User.RingEnd"));
	const FName RingCountParameter(TEXT("User.RingCount"));
	const FName RingStaggerParameter(TEXT("User.RingStagger"));
	const FName RingRiseParameter(TEXT("User.RingRise"));
	const FName RingNormalParameter(TEXT("User.RingNormal"));
	const FName RingAxisParameter(TEXT("User.RingAxis"));

	/** 取得したPawnを見ているカメラの、水平の向き（前）。分からなければ ZeroVector。 */
	FVector GetViewForward2D(const AActor* Target)
	{
		const APawn* Pawn = Cast<APawn>(Target);
		const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		const APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
		return Camera ? Camera->GetCameraRotation().Vector().GetSafeNormal2D() : FVector::ZeroVector;
	}
	const FName DurationParameter(TEXT("User.Duration"));
	const FName RingColorParameter(TEXT("User.RingColor"));
	const FName SparkleCountParameter(TEXT("User.SparkleCount"));
	const FName SparkleColorParameter(TEXT("User.SparkleColor"));
}

UHealPickupPresentationComponent::UHealPickupPresentationComponent()
{
	// 出現・待機・吸い込みの間だけ動かす。所有Actorが消えればTickも終わる。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetCanEverAffectNavigation(false);
}

void UHealPickupPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseRelativeTransform = GetRelativeTransform();

	// 複数出ても揃って回らないよう、回転の初期角だけばらす（見た目だけの乱数）。
	// 上下・発光の位相は0から始め、出現の終点と浮遊の始点を一致させる。
	IdleState.SpinDegrees = FMath::FRandRange(0.f, 360.f);

	// 子Meshの発光スロットだけを動的マテリアルにする。他のスロットはMIのまま共有し、描画のまとめを崩さない。
	TArray<USceneComponent*> Children;
	GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children)
	{
		UMeshComponent* Mesh = Cast<UMeshComponent>(Child);
		const int32 SlotIndex = Mesh ? Mesh->GetMaterialIndex(GlowSlotName) : INDEX_NONE;
		if (SlotIndex == INDEX_NONE)
			continue;

		if (UMaterialInstanceDynamic* Material = Mesh->CreateAndSetMaterialInstanceDynamic(SlotIndex))
		{
			GlowMaterials.Add(Material);
			BaseGlowValues.Add(Material->K2_GetScalarParameterValue(GlowParameterName) * GlowIntensityScale);
		}
	}

	if (AppearSound)
	{
		const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
		{
			Audio->PlaySoundEffectAtLocation(this, AppearSound, GetComponentLocation());
		}
	}

	Phase = EPhase::Appear;
	PhaseElapsed = 0.f;
	const FHealPickupAppearPose Pose = FHealPickupMotion::EvaluateAppear(0.f, AppearMotion);
	ApplyRelativePose(Pose.Offset, Pose.Scale, 1.f);
}

void UHealPickupPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Stage終了・Level遷移で吸い込みの途中に消える時は、回復VFXを新しく出さない（回復自体は取得時に確定済み）。
	Phase = EPhase::Finished;
	bPlayingCollect = false;
	GlowMaterials.Reset();
	BaseGlowValues.Reset();
	Super::EndPlay(EndPlayReason);
}

void UHealPickupPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                     FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PhaseElapsed += DeltaTime;

	switch (Phase)
	{
	case EPhase::Appear:
	{
		// 出現中は回転だけ進め、上下は出現の弧に任せる。
		IdleState.SpinDegrees = FHealPickupMotion::Advance(IdleState, DeltaTime, IdleMotion).SpinDegrees;
		const FHealPickupAppearPose Pose = FHealPickupMotion::EvaluateAppear(PhaseElapsed, AppearMotion);
		if (!Pose.bFinished)
		{
			ApplyRelativePose(Pose.Offset, Pose.Scale, 1.f);
			break;
		}
		Phase = EPhase::Idle;
		PhaseElapsed = 0.f;
		ApplyRelativePose(0.f, 1.f, 1.f);
		break;
	}
	case EPhase::Idle:
		IdleState = FHealPickupMotion::Advance(IdleState, DeltaTime, IdleMotion);
		ApplyRelativePose(FHealPickupMotion::GetBobOffset(IdleState, IdleMotion), 1.f,
		                  FHealPickupMotion::GetGlowScale(IdleState, IdleMotion));
		break;
	case EPhase::Collect:
	{
		const FHealPickupCollectPose Pose = FHealPickupMotion::EvaluateCollect(PhaseElapsed, CollectMotion);
		if (Pose.bFinished)
		{
			FinishCollect();
			break;
		}
		// 取得したプレイヤーは動き続けるので、吸い込み先は毎フレーム取り直す（操作は止めない）。
		IdleState = FHealPickupMotion::Advance(IdleState, DeltaTime, IdleMotion);
		SetWorldLocation(FMath::Lerp(CollectStartLocation, GetCollectTargetLocation(), Pose.Travel));
		const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(IdleState.SpinDegrees));
		SetRelativeRotation(Spin * BaseRelativeTransform.GetRotation());
		SetRelativeScale3D(BaseRelativeTransform.GetScale3D()
			* FMath::Max(CollectStartScale * Pose.Scale, HealPickupPresentation::MinVisibleScale));
		ApplyGlow(Pose.GlowScale);
		break;
	}
	case EPhase::Finished:
		SetComponentTickEnabled(false);
		break;
	}
}

bool UHealPickupPresentationComponent::BeginCollect(AActor* Target)
{
	if (Phase == EPhase::Collect || Phase == EPhase::Finished)
		return Phase == EPhase::Collect;

	CollectTarget = Target;
	LastCollectTargetLocation = GetComponentLocation();
	LastRestoreLocation = GetComponentLocation();
	GetCollectTargetLocation();

	// Tickが動かない状況（Componentの登録解除中など）では吸い込みを進められないため、回復VFXだけ出して破棄は呼び出し側に任せる。
	if (!IsRegistered() || !PrimaryComponentTick.IsTickFunctionRegistered())
	{
		Phase = EPhase::Finished;
		SpawnRestoreEffect();
		return false;
	}

	// 出現の途中で取られても、その時の位置・大きさから吸い込みを始めて見た目を跳ねさせない。
	CollectStartLocation = GetComponentLocation();
	CollectStartScale = GetRelativeScale3D().X / FMath::Max(BaseRelativeTransform.GetScale3D().X, UE_KINDA_SMALL_NUMBER);
	Phase = EPhase::Collect;
	PhaseElapsed = 0.f;
	bPlayingCollect = true;
	SetComponentTickEnabled(true);
	return true;
}

void UHealPickupPresentationComponent::ApplyRelativePose(float Offset, float Scale, float GlowScale)
{
	const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(IdleState.SpinDegrees));
	FTransform Pose = BaseRelativeTransform;
	Pose.SetRotation(Spin * BaseRelativeTransform.GetRotation());
	Pose.AddToTranslation(FVector(0.f, 0.f, Offset));
	Pose.SetScale3D(BaseRelativeTransform.GetScale3D() * FMath::Max(Scale, HealPickupPresentation::MinVisibleScale));
	SetRelativeTransform(Pose);
	ApplyGlow(GlowScale);
}

void UHealPickupPresentationComponent::ApplyGlow(float GlowScale)
{
	if (FMath::Abs(GlowScale - AppliedGlowScale) < HealPickupPresentation::GlowUpdateThreshold)
		return;

	AppliedGlowScale = GlowScale;
	for (int32 Index = 0; Index < GlowMaterials.Num(); ++Index)
	{
		if (UMaterialInstanceDynamic* Material = GlowMaterials[Index].Get())
		{
			Material->SetScalarParameterValue(GlowParameterName, BaseGlowValues[Index] * GlowScale);
		}
	}
}

FVector UHealPickupPresentationComponent::GetCollectTargetLocation()
{
	if (const AActor* Target = CollectTarget.Get())
	{
		LastCollectTargetLocation = Target->GetActorLocation() + FVector(0.f, 0.f, CollectTargetHeight);

		// 足元はCapsuleの底。Character以外は原点を足元とみなす。
		const ACharacter* Character = Cast<ACharacter>(Target);
		const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
		LastRestoreLocation = Target->GetActorLocation()
			- FVector(0.f, 0.f, Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.f);
		LastRestoreBodyHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() * 2.f : 0.f;
	}
	return LastCollectTargetLocation;
}

void UHealPickupPresentationComponent::SpawnRestoreEffect()
{
	if (bRestoreSpawned)
		return;

	bRestoreSpawned = true;
	if (!RestoreEffect)
		return;

	using namespace HealPickupPresentation;
	// 取得したActorのRootへ足元の高さで付けて出す（NiagaraはEngine.Owner.Positionを毎フレーム読むので、走っても足元に付いて行く）。
	// このActorの破棄後も残るよう、このActorへは付けない。取得したActorが無ければ、最後に分かった足元のWorld位置へ出す。
	// Poolは使わず、大きさ・本数を渡してから始める（取得1回につき1つで、寿命も1秒弱なので負担は小さい）。
	UNiagaraComponent* Effect = nullptr;
	const AActor* Target = CollectTarget.Get();
	if (USceneComponent* TargetRoot = Target ? Target->GetRootComponent() : nullptr)
	{
		Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(RestoreEffect, TargetRoot, NAME_None,
			TargetRoot->GetComponentTransform().InverseTransformPosition(LastRestoreLocation), FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset, true, false, ENCPoolMethod::None);
	}
	else
	{
		Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, RestoreEffect, LastRestoreLocation, FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::None);
	}
	if (Effect)
	{
		Effect->SetVariableFloat(ScaleParameter, 1.f);
		Effect->SetVariableFloat(RadiusParameter, RestoreRadius);
		Effect->SetVariableFloat(BaseHeightParameter, 0.f);
		Effect->SetVariableFloat(DurationParameter, RestoreDuration);
		Effect->SetVariableFloat(BodyHeightParameter, LastRestoreBodyHeight > 0.f ? LastRestoreBodyHeight : RestoreFallbackBodyHeight);
		Effect->SetVariableFloat(RingStartParameter, static_cast<float>(RestoreRingScaleRange.X));
		Effect->SetVariableFloat(RingEndParameter, static_cast<float>(RestoreRingScaleRange.Y));
		Effect->SetVariableInt(RingCountParameter, RestoreRingCount);
		Effect->SetVariableFloat(RingStaggerParameter, RestoreRingStagger);
		Effect->SetVariableFloat(RingRiseParameter, RestoreRingRise);

		// リングの面：上向きをカメラ側へ傾ける。幅の向きはカメラの右（面に垂直）。カメラが分からなければ水平のまま。
		const FVector ViewForward = GetViewForward2D(CollectTarget.Get());
		const FVector RingNormal = ViewForward.IsNearlyZero()
			? FVector::UpVector : (FVector::UpVector - ViewForward * RestoreRingTiltTowardCamera).GetSafeNormal();
		const FVector RingAxis = ViewForward.IsNearlyZero()
			? FVector::ForwardVector : FVector::CrossProduct(FVector::UpVector, ViewForward).GetSafeNormal();
		Effect->SetVariableVec3(RingNormalParameter, RingNormal);
		Effect->SetVariableVec3(RingAxisParameter, RingAxis);
		Effect->SetVariableLinearColor(RingColorParameter, RestoreRingColor);
		Effect->SetVariableInt(SparkleCountParameter, RestoreSparkleCount);
		Effect->SetVariableLinearColor(SparkleColorParameter, RestoreSparkleColor);
		// 大きさ・本数をそろえてから始める（Burstは最初の更新で出るため）。
		Effect->Activate(true);
	}
}

void UHealPickupPresentationComponent::FinishCollect()
{
	if (Phase == EPhase::Finished)
		return;

	Phase = EPhase::Finished;
	bPlayingCollect = false;
	GetCollectTargetLocation();
	SpawnRestoreEffect();
	SetComponentTickEnabled(false);
	if (AActor* Owner = GetOwner())
	{
		Owner->Destroy();
	}
}
