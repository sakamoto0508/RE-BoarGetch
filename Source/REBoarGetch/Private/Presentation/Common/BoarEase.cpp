#include "Presentation/Common/BoarEase.h"

// 式はDOTweenのEaseManagerと同じ（Robert PennerのEasing式。Elasticの既定周期・BackのInOutの係数もDOTweenに合わせる）。
namespace BoarEaseDetail
{
	constexpr float HalfPi = UE_HALF_PI;
	constexpr float TwoPi = UE_TWO_PI;
	/** InOutBack で Overshoot に掛ける係数。 */
	constexpr float InOutBackScale = 1.525f;
	/** Elasticの既定の周期（InOutは1.5倍）。 */
	constexpr float ElasticPeriod = .3f;
	constexpr float InOutElasticPeriodScale = 1.5f;

	float OutBounce(float T)
	{
		constexpr float N = 7.5625f;
		constexpr float D = 2.75f;
		if (T < 1.f / D)
			return N * T * T;
		if (T < 2.f / D)
		{
			T -= 1.5f / D;
			return N * T * T + .75f;
		}
		if (T < 2.5f / D)
		{
			T -= 2.25f / D;
			return N * T * T + .9375f;
		}
		T -= 2.625f / D;
		return N * T * T + .984375f;
	}

	float InBounce(float T)
	{
		return 1.f - OutBounce(1.f - T);
	}

	/** Elasticの位相のずれ（振幅が1未満なら振幅1として周期の1/4）。 */
	float ElasticShift(float& Amplitude, float Period)
	{
		if (Amplitude < 1.f)
		{
			Amplitude = 1.f;
			return Period / 4.f;
		}
		return Period / TwoPi * FMath::Asin(1.f / Amplitude);
	}
}

float FBoarEase::Evaluate(EBoarEase Ease, float Alpha, float Overshoot, float Period)
{
	using namespace BoarEaseDetail;

	float T = FMath::Clamp(Alpha, 0.f, 1.f);

	switch (Ease)
	{
	case EBoarEase::Linear:
		return T;

	case EBoarEase::InSine:
		return 1.f - FMath::Cos(T * HalfPi);
	case EBoarEase::OutSine:
		return FMath::Sin(T * HalfPi);
	case EBoarEase::InOutSine:
		return -.5f * (FMath::Cos(UE_PI * T) - 1.f);

	case EBoarEase::InQuad:
		return T * T;
	case EBoarEase::OutQuad:
		return -T * (T - 2.f);
	case EBoarEase::InOutQuad:
		T *= 2.f;
		if (T < 1.f)
			return .5f * T * T;
		T -= 1.f;
		return -.5f * (T * (T - 2.f) - 1.f);

	case EBoarEase::InCubic:
		return T * T * T;
	case EBoarEase::OutCubic:
		T -= 1.f;
		return T * T * T + 1.f;
	case EBoarEase::InOutCubic:
		T *= 2.f;
		if (T < 1.f)
			return .5f * T * T * T;
		T -= 2.f;
		return .5f * (T * T * T + 2.f);

	case EBoarEase::InQuart:
		return T * T * T * T;
	case EBoarEase::OutQuart:
		T -= 1.f;
		return -(T * T * T * T - 1.f);
	case EBoarEase::InOutQuart:
		T *= 2.f;
		if (T < 1.f)
			return .5f * T * T * T * T;
		T -= 2.f;
		return -.5f * (T * T * T * T - 2.f);

	case EBoarEase::InQuint:
		return T * T * T * T * T;
	case EBoarEase::OutQuint:
		T -= 1.f;
		return T * T * T * T * T + 1.f;
	case EBoarEase::InOutQuint:
		T *= 2.f;
		if (T < 1.f)
			return .5f * T * T * T * T * T;
		T -= 2.f;
		return .5f * (T * T * T * T * T + 2.f);

	case EBoarEase::InExpo:
		return T <= 0.f ? 0.f : FMath::Pow(2.f, 10.f * (T - 1.f));
	case EBoarEase::OutExpo:
		return T >= 1.f ? 1.f : 1.f - FMath::Pow(2.f, -10.f * T);
	case EBoarEase::InOutExpo:
		if (T <= 0.f)
			return 0.f;
		if (T >= 1.f)
			return 1.f;
		T *= 2.f;
		if (T < 1.f)
			return .5f * FMath::Pow(2.f, 10.f * (T - 1.f));
		return .5f * (2.f - FMath::Pow(2.f, -10.f * (T - 1.f)));

	case EBoarEase::InCirc:
		return -(FMath::Sqrt(1.f - T * T) - 1.f);
	case EBoarEase::OutCirc:
		T -= 1.f;
		return FMath::Sqrt(1.f - T * T);
	case EBoarEase::InOutCirc:
		T *= 2.f;
		if (T < 1.f)
			return -.5f * (FMath::Sqrt(1.f - T * T) - 1.f);
		T -= 2.f;
		return .5f * (FMath::Sqrt(1.f - T * T) + 1.f);

	case EBoarEase::InElastic:
	case EBoarEase::OutElastic:
	{
		if (T <= 0.f)
			return 0.f;
		if (T >= 1.f)
			return 1.f;
		const float P = Period > 0.f ? Period : ElasticPeriod;
		float Amplitude = Overshoot;
		const float S = ElasticShift(Amplitude, P);
		if (Ease == EBoarEase::InElastic)
		{
			T -= 1.f;
			return -(Amplitude * FMath::Pow(2.f, 10.f * T) * FMath::Sin((T - S) * TwoPi / P));
		}
		return Amplitude * FMath::Pow(2.f, -10.f * T) * FMath::Sin((T - S) * TwoPi / P) + 1.f;
	}
	case EBoarEase::InOutElastic:
	{
		if (T <= 0.f)
			return 0.f;
		if (T >= 1.f)
			return 1.f;
		const float P = Period > 0.f ? Period : ElasticPeriod * InOutElasticPeriodScale;
		float Amplitude = Overshoot;
		const float S = ElasticShift(Amplitude, P);
		T = T * 2.f - 1.f;
		if (T < 0.f)
			return -.5f * (Amplitude * FMath::Pow(2.f, 10.f * T) * FMath::Sin((T - S) * TwoPi / P));
		return Amplitude * FMath::Pow(2.f, -10.f * T) * FMath::Sin((T - S) * TwoPi / P) * .5f + 1.f;
	}

	case EBoarEase::InBack:
		return T * T * ((Overshoot + 1.f) * T - Overshoot);
	case EBoarEase::OutBack:
		T -= 1.f;
		return T * T * ((Overshoot + 1.f) * T + Overshoot) + 1.f;
	case EBoarEase::InOutBack:
	{
		const float S = Overshoot * InOutBackScale;
		T *= 2.f;
		if (T < 1.f)
			return .5f * (T * T * ((S + 1.f) * T - S));
		T -= 2.f;
		return .5f * (T * T * ((S + 1.f) * T + S) + 2.f);
	}

	case EBoarEase::InBounce:
		return InBounce(T);
	case EBoarEase::OutBounce:
		return OutBounce(T);
	case EBoarEase::InOutBounce:
		return T < .5f ? InBounce(T * 2.f) * .5f : OutBounce(T * 2.f - 1.f) * .5f + .5f;
	}

	return T;
}

float FBoarTweenSettings::Evaluate(float Elapsed) const
{
	const float Alpha = Duration > 0.f ? Elapsed / Duration : 1.f;
	return FBoarEase::Evaluate(Ease, Alpha, Overshoot, Period);
}

float UBoarEaseLibrary::BoarEase(EBoarEase Ease, float Alpha, float Overshoot, float Period)
{
	return FBoarEase::Evaluate(Ease, Alpha, Overshoot, Period);
}
