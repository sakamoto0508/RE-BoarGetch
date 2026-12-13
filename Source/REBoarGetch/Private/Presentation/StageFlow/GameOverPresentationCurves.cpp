#include "Presentation/StageFlow/GameOverPresentationCurves.h"

#include "Curves/CurveFloat.h"

namespace GameOverPresentationCurves
{
	/** 発光の減衰カーブの指数。 */
	constexpr float GlowDecayExponent = 1.6f;

	/** 減衰の後半（この割合以降）で明滅させる。Sinの角速度とその閾値、明滅中の明るさの倍率。 */
	constexpr float GlowFlickerStartRatio = .35f;
	constexpr float GlowFlickerSpeed = 47.f;
	constexpr float GlowFlickerThreshold = -.25f;
	constexpr float GlowFlickerDim = .3f;

	/** カメラ側にいるとみなすBoarの向きの内積と、横へ逃がすときにカメラから離す割合。 */
	constexpr float CameraSideDot = .3f;
	constexpr float CameraSideAwayRatio = .3f;

	/** カメラの持ち上げとBoarの跳ね返りのEase Outの強さ。 */
	constexpr float CameraRiseEaseExponent = 2.f;
	constexpr float KnockbackEaseExponent = 2.f;
}

bool FGameOverPresentationCurves::IsGadgetGlowFinished(float Age, float Decay)
{
	return Age > GlowRiseTime + Decay;
}

float FGameOverPresentationCurves::GetGadgetGlowAmount(float Age, float Decay)
{
	using namespace GameOverPresentationCurves;

	// 短く立ち上がってから、指数カーブで減衰する。
	float Amount = Age < GlowRiseTime
		? Age / GlowRiseTime
		: FMath::Pow(1.f - (Age - GlowRiseTime) / Decay, GlowDecayExponent);

	// 後半は電源が不安定になったように短く明滅させる。
	const bool bFlickerPhase = Age > GlowRiseTime + Decay * GlowFlickerStartRatio;
	if (bFlickerPhase && FMath::Sin(Age * GlowFlickerSpeed) < GlowFlickerThreshold)
	{
		Amount *= GlowFlickerDim;
	}

	return FMath::Clamp(Amount, 0.f, 1.f);
}

float FGameOverPresentationCurves::GetHUDOpacity(float Age, float Duration)
{
	return 1.f - FMath::Clamp(Age / Duration, 0.f, 1.f);
}

float FGameOverPresentationCurves::GetFlashAlpha(float Peak, float Age, float Duration)
{
	return Peak * FMath::Square(1.f - FMath::Clamp(Age / Duration, 0.f, 1.f));
}

float FGameOverPresentationCurves::GetWarningAlpha(float Age, float FadeIn)
{
	return FMath::SmoothStep(0.f, 1.f, Age / FadeIn);
}

float FGameOverPresentationCurves::GetNoiseAmount(float Intensity, float Age, float Duration)
{
	return Age <= Duration ? Intensity * (1.f - Age / Duration) : 0.f;
}

float FGameOverPresentationCurves::GetDarkenWeight(float Age, float FadeIn)
{
	return FMath::SmoothStep(0.f, 1.f, Age / FadeIn);
}

FVector FGameOverPresentationCurves::GetKnockbackDirection(const FVector& PlayerLocation, const FVector& BoarLocation,
	const FVector& PlayerForward, const FVector& ToCamera)
{
	using namespace GameOverPresentationCurves;

	FVector Dir = (BoarLocation - PlayerLocation).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		Dir = -PlayerForward.GetSafeNormal2D();
	}

	if (!ToCamera.IsNearlyZero() && FVector::DotProduct(Dir, ToCamera) > CameraSideDot)
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, ToCamera);
		const float SideSign = FVector::DotProduct(Dir, Side) >= 0.f ? 1.f : -1.f;
		Dir = (Side * SideSign - ToCamera * CameraSideAwayRatio).GetSafeNormal2D();
	}

	return Dir;
}

FVector FGameOverPresentationCurves::GetKnockbackLocation(const FVector& Start, const FVector& Offset, float Hop, float Progress)
{
	const float T = FMath::Clamp(Progress, 0.f, 1.f);
	const float Move = FMath::InterpEaseOut(0.f, 1.f, T, GameOverPresentationCurves::KnockbackEaseExponent);

	// 水平に押し出しながら、Sinカーブで小さく跳ねる。
	return Start + Offset * Move + FVector(0, 0, Hop * FMath::Sin(PI * T));
}

FGameOverCameraSample FGameOverPresentationCurves::SampleCamera(float Age, float Duration, float RiseDuration,
	const UCurveFloat* Curve, float EaseExponent)
{
	const float T = FMath::Clamp(Age / Duration, 0.f, 1.f);

	FGameOverCameraSample Sample;
	Sample.Retreat = Curve
		? FMath::Clamp(Curve->GetFloatValue(T), 0.f, 1.f)
		: FMath::InterpEaseOut(0.f, 1.f, T, EaseExponent);
	Sample.Rise = FMath::InterpEaseOut(0.f, 1.f,
		FMath::Clamp(Age / RiseDuration, 0.f, 1.f), GameOverPresentationCurves::CameraRiseEaseExponent);
	return Sample;
}

FRotator FGameOverPresentationCurves::GetCameraRotation(const FRotator& Start, float EndPitch, float YawDrift,
	const FGameOverCameraSample& Sample)
{
	// 急回転を避け、Pitchは見下ろしへ（元が更に下向きならそのまま）、Yawはわずかに回り込むだけ。
	FRotator Rot = Start;
	Rot.Pitch = FMath::Lerp(Start.Pitch, FMath::Min(EndPitch, Start.Pitch), Sample.Rise);
	Rot.Yaw = Start.Yaw + YawDrift * Sample.Retreat;
	return Rot;
}
