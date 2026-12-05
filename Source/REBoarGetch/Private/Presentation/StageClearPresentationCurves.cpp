#include "Presentation/StageClearPresentationCurves.h"

#include "Curves/CurveFloat.h"

namespace StageClearPresentationCurves
{
	/** 基本の左右の向きで塞がっていたとき、さらに外側へ振る角度（度）。 */
	constexpr float CameraFallbackYawStep = 45.f;

	/** 現在のカメラから開始位置までが通る向きを優先するための加点と、より良いとみなす最小の差。 */
	constexpr float ClearBlendPathBonus = .5f;
	constexpr float BetterScoreMargin = .05f;

	/** 壁の手前で止めるとき、当たった位置からさらに手前に戻す距離（cm）。 */
	constexpr float RetreatWallMargin = 20.f;

	/** 勝利Montageを止める位置: 終端からBlend Out＋この秒数手前（最低でもこの秒数手前）。 */
	constexpr float MontageHoldMargin = .05f;

	/** 代替ジャンプの滞空時間（秒）。 */
	constexpr float FallbackJumpDuration = .55f;

	/** 発光の開始時の明るさと、分解の最後に1を少し超えて完全に消すためのDissolveProgressの終点。 */
	constexpr float GlowStartAmount = .1f;
	constexpr float DissolveProgressEnd = 1.02f;

	/** 分解開始時にDataMaterialの発光へ足す量（終了時には0）。 */
	constexpr float DissolveGlowExtra = .5f;
}

TStaticArray<float, FStageClearPresentationCurves::CameraCandidateCount> FStageClearPresentationCurves::GetCameraYawCandidates(
	float YawOffset)
{
	using namespace StageClearPresentationCurves;

	TStaticArray<float, CameraCandidateCount> Candidates;
	Candidates[0] = YawOffset;
	Candidates[1] = -YawOffset;
	Candidates[2] = YawOffset + CameraFallbackYawStep;
	Candidates[3] = -YawOffset - CameraFallbackYawStep;
	Candidates[4] = 0.f;
	return Candidates;
}

float FStageClearPresentationCurves::ScoreCameraCandidate(float ClearFraction, bool bBlendPathBlocked)
{
	return ClearFraction + (bBlendPathBlocked ? 0.f : StageClearPresentationCurves::ClearBlendPathBonus);
}

bool FStageClearPresentationCurves::IsBetterCameraScore(float Score, float BestScore)
{
	return Score > BestScore + StageClearPresentationCurves::BetterScoreMargin;
}

float FStageClearPresentationCurves::GetRetreatScale(float Distance, float Height, float RetreatDistance, float RetreatHeight,
	float ClearFraction)
{
	const float Full = FVector(Distance + RetreatDistance, 0, Height + RetreatHeight).Size();
	const float Near = FVector(Distance, 0, Height).Size();
	const float Allowed = FMath::Max(Near, Full * ClearFraction - StageClearPresentationCurves::RetreatWallMargin);
	return Full > Near ? FMath::Clamp((Allowed - Near) / (Full - Near), 0.f, 1.f) : 1.f;
}

FVector FStageClearPresentationCurves::GetCameraLocation(const FStageClearCameraLayout& Layout, float Retreat)
{
	return Layout.FocusPoint
		+ Layout.Direction * (Layout.Distance + Layout.RetreatDistance * Retreat)
		+ FVector(0, 0, Layout.Height + Layout.RetreatHeight * Retreat);
}

float FStageClearPresentationCurves::EvaluateRetreat(float T, const UCurveFloat* Curve, float EaseExponent)
{
	T = FMath::Clamp(T, 0.f, 1.f);

	if (Curve)
		return FMath::Clamp(Curve->GetFloatValue(T), 0.f, 1.f);

	return FMath::InterpEaseInOut(0.f, 1.f, T, EaseExponent);
}

float FStageClearPresentationCurves::GetGlowAmount(float Age, float Ramp)
{
	return FMath::Lerp(StageClearPresentationCurves::GlowStartAmount, 1.f, FMath::SmoothStep(0.f, Ramp, Age));
}

FStageClearDissolveSample FStageClearPresentationCurves::SampleDissolve(float Age, float Duration)
{
	using namespace StageClearPresentationCurves;

	const float P = FMath::Clamp(Age / Duration, 0.f, 1.f);

	FStageClearDissolveSample Sample;
	Sample.Progress = FMath::Lerp(0.f, DissolveProgressEnd, P);
	Sample.GlowAmount = 1.f + DissolveGlowExtra * (1.f - P);
	return Sample;
}

float FStageClearPresentationCurves::GetParticleFadeStart(float RetreatDuration, float FadeDuration)
{
	return RetreatDuration - FadeDuration;
}

float FStageClearPresentationCurves::GetParticleAlpha(float RetreatAge, float RetreatDuration, float FadeDuration)
{
	const float FadeStart = GetParticleFadeStart(RetreatDuration, FadeDuration);
	return 1.f - FMath::Clamp((RetreatAge - FadeStart) / FadeDuration, 0.f, 1.f);
}

float FStageClearPresentationCurves::GetMontageHoldPosition(float PlayLength, float BlendOutTime)
{
	using namespace StageClearPresentationCurves;
	return PlayLength - FMath::Max(MontageHoldMargin, BlendOutTime + MontageHoldMargin);
}

float FStageClearPresentationCurves::GetFallbackJumpHeight(float Age, float Delay, float Height)
{
	const float JumpProgress = FMath::Clamp((Age - Delay) / StageClearPresentationCurves::FallbackJumpDuration, 0.f, 1.f);
	return Height * FMath::Sin(PI * JumpProgress);
}
