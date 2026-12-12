#include "Presentation/CaptureCamera.h"

#include "Camera/CameraComponent.h"

namespace CaptureCamera
{
	/** 0除算を避けるための最小の長さ（秒）。 */
	constexpr float MinDuration = .01f;
}

FVector FCaptureCamera::GetFocusFromBounds(const FVector& Origin, const FVector& BoxExtent, float HeightRatio)
{
	return FVector(Origin.X, Origin.Y, Origin.Z - BoxExtent.Z + 2.f * BoxExtent.Z * HeightRatio);
}

FVector FCaptureCamera::GetGroupCenter(TConstArrayView<FVector> Points)
{
	if (Points.IsEmpty())
		return FVector::ZeroVector;

	FVector Sum = FVector::ZeroVector;
	for (const FVector& Point : Points)
	{
		Sum += Point;
	}

	return Sum / Points.Num();
}

float FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart StartMode, float StartAngleOffset,
	TOptional<float> ControlYaw, const FVector* PawnLocation, const FVector& Focus)
{
	float Yaw = StartAngleOffset;

	if (StartMode == EACFCameraSpiralStart::ControlRotation && ControlYaw.IsSet())
	{
		// カメラの真後ろ（Control RotationのYaw＋180度）から回り始める。
		Yaw += ControlYaw.GetValue() + 180.f;
	}
	else if (StartMode == EACFCameraSpiralStart::FollowTarget && ControlYaw.IsSet() && PawnLocation)
	{
		const FVector To = *PawnLocation - Focus;
		Yaw += FVector(To.X, To.Y, 0.0).IsNearlyZero() ? 0.f : static_cast<float>(To.Rotation().Yaw);
	}

	return Yaw;
}

int32 FCaptureCamera::GetProbeSampleCount(int32 ConfiguredSamples)
{
	return FMath::Max(MinOrbitProbeSamples, ConfiguredSamples);
}

float FCaptureCamera::GetProbeSampleTime(int32 Index, int32 SampleCount, float OrbitDuration)
{
	return OrbitDuration * (Index + .5f) / FMath::Max(1, SampleCount);
}

bool FCaptureCamera::IsProbeBlocked(bool bHit, float HitDistance, float CameraDistance, float MinClearanceRatio)
{
	return bHit && HitDistance < CameraDistance * MinClearanceRatio;
}

bool FCaptureCamera::IsOrbitFeasible(int32 BlockedCount, int32 SampleCount, float MaxBlockedFraction)
{
	return static_cast<float>(BlockedCount) / FMath::Max(1, SampleCount) <= MaxBlockedFraction;
}

float FCaptureCamera::GetPunchInFieldOfView(float OriginalFOV, float ZoomAmount, float Age, float Duration)
{
	const float Progress = FMath::Clamp(Age / FMath::Max(CaptureCamera::MinDuration, Duration), 0.f, 1.f);
	return FMath::Clamp(OriginalFOV - ZoomAmount * FMath::Sin(Progress * PI), MinFieldOfView, MaxFieldOfView);
}

void FCaptureOrbitMeasure::Reset()
{
	*this = FCaptureOrbitMeasure();
}

void FCaptureOrbitMeasure::AddCameraOffset(const FVector& Offset)
{
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X));

	if (bHasSample)
	{
		Degrees += FMath::Abs(FMath::FindDeltaAngleDegrees(PrevYaw, Yaw));
	}

	PrevYaw = Yaw;
	bHasSample = true;
	MinHeight = FMath::Min(MinHeight, static_cast<float>(Offset.Z));
	MaxHeight = FMath::Max(MaxHeight, static_cast<float>(Offset.Z));
}

void FCaptureCameraPunchIn::Begin(UCameraComponent* InCamera)
{
	Camera = InCamera;
	bOwnCamera = Camera.IsValid();
	if (bOwnCamera)
	{
		OriginalFOV = AppliedFOV = Camera->FieldOfView;
	}
}

void FCaptureCameraPunchIn::Update(float ZoomAmount, float RealAge, float Duration)
{
	UCameraComponent* ActiveCamera = Camera.Get();
	if (!ActiveCamera)
		return;

	ActiveCamera->SetFieldOfView(FCaptureCamera::GetPunchInFieldOfView(OriginalFOV, ZoomAmount, RealAge, Duration));
	AppliedFOV = ActiveCamera->FieldOfView;
	bOwnCamera = true;
}

void FCaptureCameraPunchIn::Restore()
{
	if (!bOwnCamera)
		return;

	bOwnCamera = false;

	// 自分が設定したFOVのまま残っている場合だけ元へ戻す。
	if (Camera.IsValid() && FMath::IsNearlyEqual(Camera->FieldOfView, AppliedFOV))
	{
		Camera->SetFieldOfView(OriginalFOV);
	}
}
