#include "UI/RetroUITypes.h"

TConstArrayView<FRetroUIParameterDescriptor> GetRetroUIParameterDescriptors()
{
	using P = FRetroUIParameters;
	static const FRetroUIParameterDescriptor Values[] = {
		{TEXT("Pixelation"), &P::Pixelation, 0, 1},
		{TEXT("PixelSize"), &P::PixelSize, 1, 16},
		{TEXT("ColorQuantization"), &P::ColorQuantization, 0, 1},
		{TEXT("ColorLevels"), &P::ColorLevels, 2, 256},
		{TEXT("DitheringStrength"), &P::DitheringStrength, 0, 1},
		{TEXT("ScanlineStrength"), &P::ScanlineStrength, 0, 1},
		{TEXT("ScanlineSpacing"), &P::ScanlineSpacing, 2, 16},
		{TEXT("PhosphorMask"), &P::PhosphorMask, 0, 1},
		{TEXT("ChromaticAberration"), &P::ChromaticAberration, 0, 4},
		{TEXT("ColorBleed"), &P::ColorBleed, 0, 4},
		{TEXT("Glow"), &P::Glow, 0, 1},
		{TEXT("Curvature"), &P::Curvature, 0, .1f},
		{TEXT("Vignette"), &P::Vignette, 0, 1},
		{TEXT("Noise"), &P::Noise, 0, .5f},
		{TEXT("Flicker"), &P::Flicker, 0, .1f},
		{TEXT("Monochrome"), &P::Monochrome, 0, 1},
		{TEXT("Saturation"), &P::Saturation, 0, 2},
		{TEXT("Brightness"), &P::Brightness, .5f, 2},
		{TEXT("Contrast"), &P::Contrast, .5f, 2},
	};
	return Values;
}

void FRetroUIParameters::Sanitize()
{
	for (const FRetroUIParameterDescriptor& D : GetRetroUIParameterDescriptors())
	{
		float& V = this->*(D.Member);
		V = FMath::IsFinite(V) ? FMath::Clamp(V, D.Min, D.Max) : D.Min;
	}
	if (!FMath::IsFinite(Tint.R) || !FMath::IsFinite(Tint.G) || !FMath::IsFinite(Tint.B)) Tint = FLinearColor::White;
	Tint = Tint.GetClamped();
	Tint.A = 1.f;
}

// 文字の読みやすさを優先し、走査線・ノイズ・ディザは控えめにしている。湾曲はどの標準プリセットでも使わない（クリック位置がずれるため）。
FRetroUIParameters MakeRetroUIPreset(ERetroUIPreset Preset)
{
	FRetroUIParameters P;
	switch (Preset)
	{
	case ERetroUIPreset::GreenTerminal:
		P.Monochrome = 1; P.Tint = FLinearColor(FColor(86, 255, 122));
		P.ScanlineStrength = .28f; P.Noise = .05f; P.Glow = .45f; P.Brightness = 1.15f; P.Contrast = 1.08f; P.Vignette = .1f;
		break;
	case ERetroUIPreset::AmberTerminal:
		P.Monochrome = 1; P.Tint = FLinearColor(FColor(255, 176, 48));
		P.ScanlineStrength = .28f; P.Noise = .06f; P.Glow = .3f; P.Brightness = 1.15f; P.Contrast = 1.08f; P.Vignette = .35f;
		break;
	case ERetroUIPreset::ColorCRT:
		P.PhosphorMask = .3f; P.ScanlineStrength = .25f; P.ChromaticAberration = .7f; P.ColorBleed = 1.f; P.Glow = .2f;
		P.Saturation = 1.1f; P.Brightness = 1.15f; P.Vignette = .15f;
		break;
	case ERetroUIPreset::RetroPixel:
		P.Pixelation = 1; P.PixelSize = 3; P.ColorQuantization = 1; P.ColorLevels = 6; P.DitheringStrength = .5f;
		break;
	default:
		break;
	}
	return P;
}
