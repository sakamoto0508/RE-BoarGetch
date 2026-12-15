#include "Presentation/StageFlow/StageClearPresentationCurves.h"

#include "Curves/CurveFloat.h"

namespace StageClearPresentationCurves
{
	/** 基本の左右の向きで塞がっていたとき、さらに外側へ振る角度（度）。 */
	constexpr float CameraFallbackYawStep = 45.f;

	/** 現在のカメラから開始位置までが通る向きを優先するための加点と、より良いとみなす最小の差。 */
	constexpr float ClearBlendPathBonus = .5f;
	constexpr float BetterScoreMargin = .05f;
	/** 開始位置より手前で塞がれる向きの減点（通る割合＋加点の最大1.5より大きくし、必ず他の向きを優先させる）。 */
	constexpr float StartBlockedPenalty = 2.f;

	/** 壁の手前で止めるとき、当たった位置からさらに手前に戻す距離（cm）。 */
	constexpr float RetreatWallMargin = 20.f;

	/** 勝利Montageを止める位置: 終端からBlend Out＋この秒数手前（最低でもこの秒数手前）。 */
	constexpr float MontageHoldMargin = .05f;

	/** 報酬コインが出現時に広がるEase Outの指数（出だしで素早く広がり、等倍の手前でゆっくり止まる）。 */
	constexpr float RewardCoinAppearEaseExponent = 2.f;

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
	// 正面側が全て塞がれる（檻や壁を向いて立っている）ときのため、真横寄りも試す。
	Candidates[5] = YawOffset + 2.f * CameraFallbackYawStep;
	Candidates[6] = -YawOffset - 2.f * CameraFallbackYawStep;
	return Candidates;
}

float FStageClearPresentationCurves::ScoreCameraCandidate(float ClearFraction, bool bBlendPathBlocked, float StartFraction)
{
	using namespace StageClearPresentationCurves;

	const float Penalty = ClearFraction < StartFraction ? StartBlockedPenalty : 0.f;
	return ClearFraction + (bBlendPathBlocked ? 0.f : ClearBlendPathBonus) - Penalty;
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

FVector FStageClearPresentationCurves::GetApproachLocation(const FStageClearCameraApproach& Approach, float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);

	const FVector2D Start(Approach.StartOffset);
	const FVector2D End(Approach.EndOffset);
	const float StartDistance = Start.Size();
	const float EndDistance = End.Size();

	// 真上・真下から始まる等で水平の向きが決まらない場合は、終了側の向きのまま距離だけ変える。
	const float EndYaw = FMath::RadiansToDegrees(FMath::Atan2(End.Y, End.X));
	const float StartYaw = StartDistance > KINDA_SMALL_NUMBER ? FMath::RadiansToDegrees(FMath::Atan2(Start.Y, Start.X)) : EndYaw;
	const float Yaw = StartYaw + FMath::FindDeltaAngleDegrees(StartYaw, EndYaw) * Alpha;

	const FVector Horizontal = FRotator(0.f, Yaw, 0.f).Vector() * FMath::Lerp(StartDistance, EndDistance, Alpha);
	const float Height = FMath::Lerp(Approach.StartOffset.Z, Approach.EndOffset.Z, Alpha);
	return Approach.FocusPoint + FVector(Horizontal.X, Horizontal.Y, Height);
}

float FStageClearPresentationCurves::GetBoxBlockFraction(TArrayView<const FBox> Boxes, const FVector& Start, const FVector& End)
{
	float Fraction = 1.f;
	for (const FBox& Box : Boxes)
	{
		// 内側から始まる箱は「カメラを外へ出す」向きを選べないため、遮蔽の判定から外す。
		if (!Box.IsValid || Box.IsInside(Start))
			continue;

		FVector HitLocation, HitNormal;
		float HitTime = 1.f;
		if (FMath::LineExtentBoxIntersection(Box, Start, End, FVector::ZeroVector, HitLocation, HitNormal, HitTime))
		{
			Fraction = FMath::Min(Fraction, HitTime);
		}
	}

	return Fraction;
}

float FStageClearPresentationCurves::EvaluateApproach(float T, float EaseExponent)
{
	return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(T, 0.f, 1.f), EaseExponent);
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

FVector FStageClearPresentationCurves::GetRewardCoinStart(const FVector& Target, const FVector& ToCamera, const FVector& Offset,
                                                          FVector& OutSwayAxis)
{
	FVector Back = ToCamera.GetSafeNormal2D();
	if (Back.IsNearlyZero())
		Back = FVector::ForwardVector;

	// カメラの視線（Backの逆）に対する画面の右。UEの左手系では Up × 視線 が右になる。
	OutSwayAxis = FVector::CrossProduct(FVector::UpVector, -Back);
	return Target + Back * Offset.X + OutSwayAxis * Offset.Y + FVector::UpVector * Offset.Z;
}

float FStageClearPresentationCurves::EvaluateRewardCoinDrop(float T, const UCurveFloat* Curve, float EaseExponent)
{
	T = FMath::Clamp(T, 0.f, 1.f);

	if (Curve)
		return FMath::Clamp(Curve->GetFloatValue(T), 0.f, 1.f);

	return FMath::InterpEaseIn(0.f, 1.f, T, FMath::Max(1.f, EaseExponent));
}

FVector FStageClearPresentationCurves::GetRewardCoinLocation(const FVector& Start, const FVector& Target, const FVector& SwayAxis,
                                                             float T, float Progress, float SwayAmplitude)
{
	T = FMath::Clamp(T, 0.f, 1.f);
	return FMath::Lerp(Start, Target, FMath::Clamp(Progress, 0.f, 1.f)) + SwayAxis * (SwayAmplitude * FMath::Sin(PI * T));
}

float FStageClearPresentationCurves::GetRewardCoinAppearScale(float Age, float Duration)
{
	if (Duration <= 0.f)
		return 1.f;

	return FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Age / Duration, 0.f, 1.f),
		StageClearPresentationCurves::RewardCoinAppearEaseExponent);
}
