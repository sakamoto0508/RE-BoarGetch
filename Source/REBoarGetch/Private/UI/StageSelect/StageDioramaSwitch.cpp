#include "UI/StageSelect/StageDioramaSwitch.h"

void FStageDioramaSwitch::BeginFadeOut()
{
	// 入れ替え前の連打は同じフェードアウトを続ける。入れ替えは見えなくなった時点の選択で1回だけ行う。
	Phase = EPhase::FadeOut;
}

void FStageDioramaSwitch::Reset()
{
	Phase = EPhase::Idle;
	Visibility = 1.f;
}

EStageDioramaSwitchEvent FStageDioramaSwitch::Advance(float DeltaSeconds, float FadeOutSeconds, float FadeInSeconds)
{
	const float Step = FMath::Max(DeltaSeconds, 0.f);
	switch (Phase)
	{
	case EPhase::FadeOut:
		Visibility = FadeOutSeconds > 0.f ? FMath::Max(Visibility - Step / FadeOutSeconds, 0.f) : 0.f;
		if (Visibility > 0.f)
			return EStageDioramaSwitchEvent::None;

		// 余った時間はフェードインへ繰り越さない。入れ替え直後の1フレームを必ず非表示で描き、新旧が重ならないようにする。
		Phase = EPhase::FadeIn;
		return EStageDioramaSwitchEvent::Swap;

	case EPhase::FadeIn:
		Visibility = FadeInSeconds > 0.f ? FMath::Min(Visibility + Step / FadeInSeconds, 1.f) : 1.f;
		if (Visibility < 1.f)
			return EStageDioramaSwitchEvent::None;

		Phase = EPhase::Idle;
		return EStageDioramaSwitchEvent::Finished;

	default:
		return EStageDioramaSwitchEvent::None;
	}
}
