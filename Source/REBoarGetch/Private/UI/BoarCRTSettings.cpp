#include "UI/BoarCRTSettings.h"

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

	/** 0=新しい画面, 1=比較用の旧画面（LegacyScreenClassesに対応があるものだけ）。次に開いた画面から反映します。 */
	int32 GBoarUILegacyScreens = 0;

	FAutoConsoleVariableRef CVarBoarUILegacyScreens(
		TEXT("Boar.UI.LegacyScreens"),
		GBoarUILegacyScreens,
		TEXT("新旧UIの比較。0=新しい画面, 1=旧画面（Pause・Result・GameOverなど）。次に開いた画面から反映します。"),
		ECVF_Default);
}

UBoarCRTSettings::UBoarCRTSettings()
{
	// 既定値はHUDで比較した値。最終値はDefaultGame.iniとEditorで調整する。
	Focus.Duration = 0.35f;
	Focus.bUseRetainer = false;
	Focus.NoiseBoost = 0.25f;
	Focus.FlickerIntensity = 0.f;
	Focus.GlowIntensity = 1.f;

	Transition.Duration = 0.45f;
	Transition.bUseRetainer = true;
	Transition.RGBSplitIntensity = 3.f;
	Transition.GlitchIntensity = 14.f;
	Transition.GlitchAmount = 0.35f;
	Transition.NoiseBoost = 0.7f;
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

UClass* UBoarCRTSettings::ResolveScreenClassInternal(UClass* CurrentClass)
{
	if (GBoarUILegacyScreens == 0 || !CurrentClass)
		return CurrentClass;

	for (const FBoarLegacyScreenClass& Entry : GetDefault<UBoarCRTSettings>()->LegacyScreenClasses)
	{
		if (Entry.CurrentClass.ToSoftObjectPath() == FSoftObjectPath(CurrentClass))
		{
			if (UClass* Legacy = Entry.LegacyClass.LoadSynchronous())
				return Legacy;
		}
	}

	return CurrentClass;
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
