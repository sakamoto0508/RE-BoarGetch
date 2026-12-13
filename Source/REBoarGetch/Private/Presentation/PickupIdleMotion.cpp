#include "Presentation/PickupIdleMotion.h"

float FPickupIdleMotion::AdvanceSpin(float Degrees, float DeltaTime, float DegreesPerSecond, float Multiplier)
{
	constexpr float FullTurnDegrees = 360.f;
	const float Angle = FMath::Fmod(Degrees + DegreesPerSecond * Multiplier * DeltaTime, FullTurnDegrees);
	const float Wrapped = Angle < 0.f ? Angle + FullTurnDegrees : Angle;
	// ごく小さな負の角度に一周を足すと丸めで360度になることがある。
	return Wrapped < FullTurnDegrees ? Wrapped : 0.f;
}

float FPickupIdleMotion::AdvancePhase(float Phase, float DeltaTime, float Period)
{
	// BPのClampを経由しない設定でも0除算を避ける。
	return FMath::Frac(Phase + DeltaTime / FMath::Max(Period, UE_KINDA_SMALL_NUMBER));
}

float FPickupIdleMotion::BobOffset(float Phase, float Amplitude)
{
	return Amplitude * FMath::Sin(UE_TWO_PI * Phase);
}
