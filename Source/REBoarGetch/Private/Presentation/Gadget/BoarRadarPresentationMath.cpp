#include "Presentation/Gadget/BoarRadarPresentationMath.h"

float FBoarRadarBeepScheduler::ComputeInterval(float Strength, float MinInterval, float MaxInterval)
{
	const float Shortest = FMath::Max(FMath::Min(MinInterval, MaxInterval), 0.01f);
	const float Longest = FMath::Max(FMath::Max(MinInterval, MaxInterval), Shortest);
	return FMath::Lerp(Longest, Shortest, FMath::Clamp(Strength, 0.0f, 1.0f));
}

bool FBoarRadarBeepScheduler::Update(float DeltaSeconds, float Strength, bool bHasTarget, float MinInterval, float MaxInterval)
{
	const float Delta = FMath::Max(DeltaSeconds, 0.0f);
	if (TimeSinceLastBeep < TNumericLimits<float>::Max())
		TimeSinceLastBeep += Delta;

	// 対象なし・強度0は無音。待ち時間も捨て、次に捉えたときに待たず鳴らす。
	if (!bHasTarget || Strength <= 0.0f)
	{
		bSounding = false;
		TimeUntilNextBeep = 0.0f;
		return false;
	}

	const float Interval = ComputeInterval(Strength, MinInterval, MaxInterval);
	if (!bSounding)
	{
		bSounding = true;
		// 一瞬見失って捉え直しただけなら、前回から最短間隔が経つまでは鳴らさない（探知の更新周期での連打を防ぐ）。
		const float Shortest = ComputeInterval(1.0f, MinInterval, MaxInterval);
		TimeUntilNextBeep = FMath::Max(Shortest - TimeSinceLastBeep, 0.0f);
	}
	else
	{
		// 強度が上がったら残り時間を新しい間隔まで縮める。下がったときは残り時間を延ばさず、そのまま待つ。
		TimeUntilNextBeep = FMath::Min(TimeUntilNextBeep, Interval) - Delta;
	}

	if (TimeUntilNextBeep > 0.0f)
		return false;

	// 長いフレームでも追いかけて複数回は鳴らさず、次の発音は今の間隔だけ先にする。
	TimeUntilNextBeep = Interval;
	TimeSinceLastBeep = 0.0f;
	return true;
}

void FBoarRadarBeepScheduler::Reset()
{
	TimeUntilNextBeep = 0.0f;
	TimeSinceLastBeep = TNumericLimits<float>::Max();
	bSounding = false;
}

FLinearColor FBoarRadarPresentationMath::EvaluateSignalColor(float Strength, const FLinearColor& NormalColor,
	const FLinearColor& WarmColor, const FLinearColor& StrongColor, float WarmStart, float WarmFull, float StrongFull)
{
	const float S = FMath::Clamp(Strength, 0.0f, 1.0f);
	const float Start = FMath::Clamp(WarmStart, 0.0f, 1.0f);
	const float Mid = FMath::Clamp(WarmFull, Start, 1.0f);
	const float Full = FMath::Clamp(StrongFull, Mid, 1.0f);

	if (S <= Start)
		return NormalColor;
	if (S < Mid)
		return FMath::Lerp(NormalColor, WarmColor, (S - Start) / (Mid - Start));
	if (S < Full)
		return FMath::Lerp(WarmColor, StrongColor, (S - Mid) / (Full - Mid));
	return StrongColor;
}

float FBoarRadarPresentationMath::SmoothSignal(float Current, float Target, float DeltaSeconds, float Speed)
{
	if (Speed <= 0.0f)
		return Target;
	return FMath::FInterpTo(Current, Target, FMath::Max(DeltaSeconds, 0.0f), Speed);
}

float FBoarRadarPresentationMath::AdvanceWavePhase(float Phase, float DeltaSeconds, float Strength,
	float IdleCyclesPerSecond, float StrongCyclesPerSecond)
{
	constexpr float Wrap = 20.0f * PI;
	const float Cycles = FMath::Lerp(IdleCyclesPerSecond, StrongCyclesPerSecond, FMath::Clamp(Strength, 0.0f, 1.0f));
	return FMath::Fmod(Phase + FMath::Max(DeltaSeconds, 0.0f) * Cycles * 2.0f * PI, Wrap);
}

float FBoarRadarPresentationMath::EvaluateWave(float U, float Phase, float Amplitude, float Cycles)
{
	const float X = FMath::Clamp(U, 0.0f, 1.0f);
	const float Envelope = FMath::Sin(X * PI);
	const float Main = FMath::Sin(X * 2.0f * PI * Cycles + Phase);
	const float Detail = FMath::Sin(X * 2.0f * PI * Cycles * 2.4f + 1.7f * Phase);
	return Amplitude * Envelope * (0.7f * Main + 0.3f * Detail);
}
