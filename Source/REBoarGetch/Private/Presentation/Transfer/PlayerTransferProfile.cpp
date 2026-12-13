#include "Presentation/Transfer/PlayerTransferProfile.h"

#include "NiagaraComponent.h"

FBoarPlayerTransferDeparture FBoarPlayerTransferDeparture::FitTo(float Window) const
{
	FBoarPlayerTransferDeparture Fitted = *this;
	const float Target = FMath::Max(0.f, Window);
	const float Total = GetTotalDuration();

	if (Total <= KINDA_SMALL_NUMBER)
	{
		Fitted.SquashDelay = Target;
		return Fitted;
	}

	if (Total > Target)
	{
		// 長すぎる：区間の比率を保ったまま縮める。
		const float Scale = Target / Total;
		Fitted.ScanDuration *= Scale;
		Fitted.SquashDelay *= Scale;
		Fitted.Squash.Duration *= Scale;
		Fitted.Compress.Duration *= Scale;
	}
	else
	{
		// 短い：輪郭が完成した姿で少し待ってから一気に潰れる。
		Fitted.SquashDelay += Target - Total;
	}

	return Fitted;
}

void UBoarPlayerTransferProfile::ApplyColors(UNiagaraComponent& VFX) const
{
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::Color, Color);
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::CoreColor, CoreColor);
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::DeepColor, DeepColor);
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::SkyColor, SkyColor);
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::GreenColor, GreenColor);
	VFX.SetVariableLinearColor(BoarPlayerTransferParam::LightGreenColor, LightGreenColor);
}
