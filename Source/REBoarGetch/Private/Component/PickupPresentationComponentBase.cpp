#include "Component/PickupPresentationComponentBase.h"

UPickupPresentationComponentBase::UPickupPresentationComponentBase()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetCanEverAffectNavigation(false);
}

void UPickupPresentationComponentBase::BeginPlay()
{
	Super::BeginPlay();
	BaseRelativeTransform = GetRelativeTransform();
	Phase = EPhase::Idle;
}

void UPickupPresentationComponentBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopPlayback();
	Super::EndPlay(EndPlayReason);
}

bool UPickupPresentationComponentBase::StartCollectPlayback()
{
	if (Phase == EPhase::Collect || Phase == EPhase::Finished ||
		!IsRegistered() || !PrimaryComponentTick.IsTickFunctionRegistered())
		return false;

	Phase = EPhase::Collect;
	SetComponentTickEnabled(true);
	return true;
}

void UPickupPresentationComponentBase::StopPlayback()
{
	Phase = EPhase::Finished;
	SetComponentTickEnabled(false);
}

void UPickupPresentationComponentBase::ApplyVisualPose(float SpinDegrees, float Offset, float Scale)
{
	const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(SpinDegrees));
	FTransform Pose = BaseRelativeTransform;
	Pose.SetRotation(Spin * BaseRelativeTransform.GetRotation());
	Pose.AddToTranslation(FVector(0.f, 0.f, Offset));
	Pose.SetScale3D(BaseRelativeTransform.GetScale3D() * FMath::Max(Scale, MinVisibleScale));
	SetRelativeTransform(Pose);
}

bool UPickupPresentationComponentBase::UpdateGlowValue(float Value, float& AppliedValue)
{
	constexpr float GlowUpdateThreshold = 0.01f;
	if (FMath::Abs(Value - AppliedValue) < GlowUpdateThreshold)
		return false;

	AppliedValue = Value;
	return true;
}
