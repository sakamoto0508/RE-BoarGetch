#include "UI/CRT/BoarCRTSettings.h"

#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Blueprint/UserWidget.h"

namespace
{
	/** -1は設定値を使う。0以上はEBoarCRTLevelの値で上書きする。 */
	int32 GBoarUICRTLevelOverride = -1;

	FAutoConsoleVariableRef CVarBoarUICRTLevel(
		TEXT("Boar.UI.CRT"),
		GBoarUICRTLevelOverride,
		TEXT("UIのCRT表現の強さ。-1=Project Settingsの値, 0=OFF, 1=Weak, 2=Medium"),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*)
		{
			UBoarCRTSettings::OnLevelChanged().Broadcast();
		}),
		ECVF_Default);
}

UBoarCRTSettings::UBoarCRTSettings()
{
	// 既定値はHUDで比較した値。最終値はDefaultGame.iniとEditorで調整する。
	// 通常時の横ずれは乱れた行だけに掛け、文字全体は揺らさない。
	NormalNoise.RGBSplitIntensity = 3.f;
	NormalNoise.BaseSplitRatio = 0.f;
	NormalNoise.GlitchIntensity = 9.f;
	NormalNoise.GlitchAmount = 0.14f;
	NormalNoise.GlitchLineHeight = 9.f;

	Focus.Duration = 0.35f;
	Focus.bUseRetainer = false;
	Focus.NoiseBoost = 0.25f;
	Focus.FlickerIntensity = 0.f;
	Focus.GlowIntensity = 1.f;

	// 強い乱れを約0.1秒見せ、残りの約0.3秒で通常の質感へ落ち着かせる。
	Transition.Duration = 0.42f;
	Transition.HoldDuration = 0.1f;
	Transition.bUseRetainer = true;
	Transition.RGBSplitIntensity = 6.f;
	Transition.GlitchIntensity = 30.f;
	Transition.GlitchAmount = 0.35f;
	Transition.NoiseBoost = 1.f;
	Transition.FlickerIntensity = 0.35f;
	Transition.GlowIntensity = 0.f;

	Warning.Duration = 0.4f;
	Warning.bUseRetainer = true;
	Warning.RGBSplitIntensity = 2.f;
	Warning.GlitchIntensity = 8.f;
	Warning.GlitchAmount = 0.25f;
	Warning.NoiseBoost = 0.5f;
	Warning.FlickerIntensity = 0.2f;
	Warning.GlowIntensity = 1.2f;
}

EBoarCRTLevel UBoarCRTSettings::GetEffectiveLevel()
{
	if (GBoarUICRTLevelOverride >= 0)
	{
		return static_cast<EBoarCRTLevel>(FMath::Clamp(GBoarUICRTLevelOverride, 0, static_cast<int32>(EBoarCRTLevel::Medium)));
	}

	return GetDefault<UBoarCRTSettings>()->DefaultLevel;
}

UMaterialInterface* UBoarCRTSettings::LoadOverlayMaterial(EBoarCRTLevel Level)
{
	const UBoarCRTSettings* Settings = GetDefault<UBoarCRTSettings>();
	switch (Level)
	{
	case EBoarCRTLevel::Weak:
		return Settings->WeakOverlayMaterial.LoadSynchronous();
	case EBoarCRTLevel::Medium:
		return Settings->MediumOverlayMaterial.LoadSynchronous();
	default:
		return nullptr;
	}
}

UMaterialInterface* UBoarCRTSettings::LoadSignalEffectMaterial()
{
	return GetDefault<UBoarCRTSettings>()->SignalEffectMaterial.LoadSynchronous();
}

float UBoarCRTSettings::GetSignalScale(EBoarCRTLevel Level) const
{
	switch (Level)
	{
	case EBoarCRTLevel::Weak:
		return WeakSignalScale;
	case EBoarCRTLevel::Medium:
		return MediumSignalScale;
	default:
		return 0.f;
	}
}

const FBoarCRTSignalPreset& UBoarCRTSettings::GetSignalPreset(EBoarCRTSignal Signal) const
{
	switch (Signal)
	{
	case EBoarCRTSignal::Transition:
		return Transition;
	case EBoarCRTSignal::Warning:
		return Warning;
	default:
		return Focus;
	}
}

FSimpleMulticastDelegate& UBoarCRTSettings::OnLevelChanged()
{
	static FSimpleMulticastDelegate Delegate;
	return Delegate;
}

#if WITH_EDITOR
void UBoarCRTSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	// Project Settingsで強さやMaterialを変えたとき、PIE中のUIへもすぐ反映する。
	OnLevelChanged().Broadcast();
}
#endif
