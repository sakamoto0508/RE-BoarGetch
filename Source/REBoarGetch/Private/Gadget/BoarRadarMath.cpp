#include "Gadget/BoarRadarMath.h"

float FBoarRadarMath::ComputeDistanceFactor(float Distance, float Range)
{
	// 探知距離が0以下・非数の設定や、不正な距離では探知しない（0除算もここで防ぐ）。
	if (!(Range > 0.0f) || !FMath::IsFinite(Range) || !FMath::IsFinite(Distance) || Distance < 0.0f)
		return 0.0f;

	return FMath::Clamp(1.0f - Distance / Range, 0.0f, 1.0f);
}

float FBoarRadarMath::ComputeNeutralDirectionFactor(const FBoarRadarSignalSettings& Settings)
{
	// 真横（内積0）と同じ値にして、真上付近から水平へ動いたときも係数が連続するようにする。
	const float MinFactor = FMath::Clamp(Settings.MinDirectionFactor, 0.0f, 1.0f);
	return FMath::Lerp(MinFactor, 1.0f, 0.5f);
}

float FBoarRadarMath::ComputeDirectionFactor(const FVector& Forward, const FVector& ToTarget, const FBoarRadarSignalSettings& Settings)
{
	const float Neutral = ComputeNeutralDirectionFactor(Settings);
	if (Forward.ContainsNaN() || ToTarget.ContainsNaN())
		return Neutral;

	// 上下の差は距離係数側で扱い、向きは水平XY面だけで比べる（上下階にいるだけで係数を下げない）。
	const FVector ForwardXY(Forward.X, Forward.Y, 0.0);
	const FVector ToTargetXY(ToTarget.X, ToTarget.Y, 0.0);
	const double HorizontalDistance = ToTargetXY.Size();
	const float NeutralRadius = FMath::Max(Settings.NeutralHorizontalRadius, 0.0f);

	// 正面が決められない（ゼロベクトル）か、対象が真上・真下にいて水平の向きが定義できないときは中立値を使う。
	if (ForwardXY.SizeSquared() < UE_KINDA_SMALL_NUMBER || HorizontalDistance < UE_KINDA_SMALL_NUMBER || HorizontalDistance <= NeutralRadius)
		return Neutral;

	const float MinFactor = FMath::Clamp(Settings.MinDirectionFactor, 0.0f, 1.0f);
	const double Dot = FMath::Clamp(FVector::DotProduct(ForwardXY.GetSafeNormal(), ToTargetXY / HorizontalDistance), -1.0, 1.0);
	const float Directional = FMath::Lerp(MinFactor, 1.0f, static_cast<float>((Dot + 1.0) * 0.5));

	// 中立値を使う範囲の外側は、水平距離に応じて中立値から向きによる値へ補間し、反応の急変を避ける。
	const float FullRadius = Settings.FullDirectionHorizontalRadius;
	if (FullRadius > NeutralRadius && HorizontalDistance < FullRadius)
	{
		const float Alpha = static_cast<float>((HorizontalDistance - NeutralRadius) / (FullRadius - NeutralRadius));
		return FMath::Lerp(Neutral, Directional, FMath::Clamp(Alpha, 0.0f, 1.0f));
	}

	return Directional;
}

FBoarRadarSignal FBoarRadarMath::ComputeSignal(
	const FVector& Origin, const FVector& Forward, const FVector& Target, const FBoarRadarSignalSettings& Settings)
{
	FBoarRadarSignal Signal;
	const FVector ToTarget = Target - Origin;
	if (ToTarget.ContainsNaN())
		return Signal;

	// 遮蔽物は考慮せず、XYZを含む3D直線距離だけで減衰させる。
	Signal.Distance = static_cast<float>(ToTarget.Size());
	Signal.DistanceFactor = ComputeDistanceFactor(Signal.Distance, Settings.MaxDetectionRange);
	Signal.DirectionFactor = ComputeDirectionFactor(Forward, ToTarget, Settings);
	Signal.Strength = FMath::Clamp(Signal.DistanceFactor * Signal.DirectionFactor, 0.0f, 1.0f);
	return Signal;
}

const AActor* FBoarRadarTargetSelector::Update(
	TConstArrayView<FBoarRadarCandidate> Candidates, float DeltaSeconds, const FBoarRadarTargetSwitchSettings& Settings)
{
	const float Step = FMath::IsFinite(DeltaSeconds) ? FMath::Max(DeltaSeconds, 0.0f) : 0.0f;
	const FBoarRadarCandidate* Best = nullptr;
	const FBoarRadarCandidate* Current = nullptr;

	for (const FBoarRadarCandidate& Candidate : Candidates)
	{
		// 破棄済み・反応なし（範囲外）の候補は選ばない。
		if (!Candidate.Actor.IsValid() || !(Candidate.Signal.Strength > 0.0f))
			continue;
		if (Candidate.Actor == Target)
			Current = &Candidate;
		// 最寄りではなく最も強く反応する個体を選ぶ。同じ強度なら先に見つかった方を保つ。
		if (!Best || Candidate.Signal.Strength > Best->Signal.Strength)
			Best = &Candidate;
	}

	if (!Best)
	{
		Reset();
		return nullptr;
	}

	// 現在の対象が収容・破棄・範囲外で候補から消えたら、切替待ちをせずに選び直す。
	if (!Current)
	{
		SelectTarget(Best);
		return GetTarget();
	}

	TargetHeldTime += Step;
	Signal = Current->Signal;

	// 現在の対象が最も強い、または差が小さいなら維持し、切替待ちも取り消す。
	if (Best == Current || Best->Signal.Strength - Current->Signal.Strength < Settings.SwitchThreshold)
	{
		Challenger.Reset();
		ChallengerTime = 0.0f;
		return GetTarget();
	}

	// 十分に強い候補が続けて優勢な時間を測る。候補が入れ替わったら測り直す。
	if (Challenger != Best->Actor)
	{
		Challenger = Best->Actor;
		ChallengerTime = 0.0f;
	}
	else
	{
		ChallengerTime += Step;
	}

	if (ChallengerTime >= Settings.SwitchDelay && TargetHeldTime >= Settings.MinTargetHoldTime)
		SelectTarget(Best);

	return GetTarget();
}

void FBoarRadarTargetSelector::Reset()
{
	SelectTarget(nullptr);
}

void FBoarRadarTargetSelector::SelectTarget(const FBoarRadarCandidate* Candidate)
{
	Target = Candidate ? Candidate->Actor : nullptr;
	Signal = Candidate ? Candidate->Signal : FBoarRadarSignal();
	TargetHeldTime = 0.0f;
	Challenger.Reset();
	ChallengerTime = 0.0f;
}
