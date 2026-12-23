#include "UI/CRT/BoarCRTImage.h"

#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/CRT/BoarCRTSettings.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"

#define LOCTEXT_NAMESPACE "BoarCRTImage"

namespace BoarCRTImageParams
{
	const FName Mask(TEXT("Mask"));
	const FName EffectOpacity(TEXT("EffectOpacity"));
	const FName LineNoiseScale(TEXT("LineNoiseScale"));
	const FName RetainAnchor(TEXT("RetainAnchor"));
	/** Pulseの進行（0→1）。発光Materialが光の走査位置に使う。 */
	const FName PulseProgress(TEXT("PulseProgress"));
}

UBoarCRTImage::UBoarCRTImage()
{
	// 装飾なのでClick・Hover・Focusを一切受けない。下の部品やゲーム入力を遮らない。
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBoarCRTImage::SynchronizeProperties()
{
	Super::SynchronizeProperties();

	if (!LevelChangedHandle.IsValid())
	{
		LevelChangedHandle = UBoarCRTSettings::OnLevelChanged().AddUObject(this, &UBoarCRTImage::ApplyCRTMaterial);
		UBoarCRTFeedbackLibrary::WarnUnknownTags(this, FeedbackTags);
	}

	ApplyCRTMaterial();
}

void UBoarCRTImage::ApplyCRTMaterial()
{
	UMaterialInstanceDynamic* DynamicMaterial = nullptr;

	if (bUseLevelOverlayMaterial)
	{
		UMaterialInterface* OverlayMaterial = UBoarCRTSettings::LoadOverlayMaterial(UBoarCRTSettings::GetEffectiveLevel());
		if (!OverlayMaterial)
		{
			// OFFでは描画もしない（透明なOverlayを残すとDraw Callだけが増えるため）。
			SetBrushResourceObject(nullptr);
			if (GetVisibility() != ESlateVisibility::Collapsed)
			{
				bHiddenForCRTOff = true;
				SetVisibility(ESlateVisibility::Collapsed);
			}
			return;
		}

		// 同じMaterialから作ったDynamic Materialがあれば使い回す（再構築・強さ変更のたびに作り直さない）。
		DynamicMaterial = Cast<UMaterialInstanceDynamic>(GetBrush().GetResourceObject());
		if (!DynamicMaterial || DynamicMaterial->Parent != OverlayMaterial)
		{
			DynamicMaterial = UMaterialInstanceDynamic::Create(OverlayMaterial, this);
			SetBrushFromMaterial(DynamicMaterial);
		}

		if (bHiddenForCRTOff)
		{
			bHiddenForCRTOff = false;
			SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else if (GetVisibility() == ESlateVisibility::Visible)
		{
			// WBPでVisibleにされても、装飾が入力を奪わないようにする。
			SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	else
	{
		// 発光用途はWBPで指定したBrushのMaterialを使い、Pulseを書き込めるようにDynamic化だけ行う。
		DynamicMaterial = GetDynamicMaterial();

		if (GetVisibility() == ESlateVisibility::Visible)
		{
			// WBPでVisibleにされても、装飾が入力を奪わないようにする。
			SetVisibility(ESlateVisibility::HitTestInvisible);
		}

		UpdateIdleVisibility(PulseTickerHandle.IsValid());
	}

	if (!DynamicMaterial)
		return;

	if (MaskTexture)
	{
		DynamicMaterial->SetTextureParameterValue(BoarCRTImageParams::Mask, MaskTexture);
	}

	DynamicMaterial->SetScalarParameterValue(BoarCRTImageParams::EffectOpacity, IntensityScale);
	if (bUseLevelOverlayMaterial)
	{
		DynamicMaterial->SetScalarParameterValue(BoarCRTImageParams::LineNoiseScale, NormalNoiseScale);
	}

	// Materialを作り直したとき、再生中のPulseの値を引き継ぐ（作り直しで発光が途切れないように）。
	if (PulseTickerHandle.IsValid() && PulseDuration > 0.f)
	{
		TickPulse(0.f);
	}
	else
	{
		DynamicMaterial->SetScalarParameterValue(PulseParameterName, 0.f);
		DynamicMaterial->SetScalarParameterValue(BoarCRTImageParams::PulseProgress, 1.f);
	}
}

void UBoarCRTImage::SetRetainAnchor(const FVector2D& Origin, float ResolutionScale)
{
	if (!bUseLevelOverlayMaterial)
		return;

	if (UMaterialInstanceDynamic* DynamicMaterial = Cast<UMaterialInstanceDynamic>(GetBrush().GetResourceObject()))
	{
		DynamicMaterial->SetVectorParameterValue(BoarCRTImageParams::RetainAnchor, FLinearColor(Origin.X, Origin.Y, ResolutionScale, 0.f));
	}
}

float UBoarCRTImage::GetPulseValue() const
{
	if (PulseDuration <= 0.f)
		return 0.f;

	// 立ち上がりは即時。Holdの間は保ち、その後は二乗で素早く落として余韻を長く残さない。
	const float Settle = FMath::Clamp((PulseElapsed - PulseHold) / FMath::Max(PulseDuration - PulseHold, KINDA_SMALL_NUMBER), 0.f, 1.f);
	return PulseStrength * FMath::Square(1.f - Settle);
}

void UBoarCRTImage::PlayPulse(float Strength, float Duration, float HoldDuration)
{
	if (Strength <= 0.f || Duration <= 0.f)
		return;

	// 残りの値より弱いPulseで上書きしない。連打しても最大値を超えて重ならない。
	PulseStrength = FMath::Max(Strength, GetPulseValue());
	PulseDuration = Duration;
	PulseHold = FMath::Clamp(HoldDuration, 0.f, Duration);
	PulseElapsed = 0.f;
	SetScalar(PulseParameterName, PulseStrength);
	SetScalar(BoarCRTImageParams::PulseProgress, 0.f);
	UpdateIdleVisibility(true);

	if (!PulseTickerHandle.IsValid())
	{
		// 実時間で進めるCore Tickerを使い、Pause中のUIでも演出が止まらないようにする。再生中だけ登録する。
		PulseTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime) { return TickPulse(DeltaTime); }));
	}
}

void UBoarCRTImage::PlaySignalGlow(EBoarCRTSignal Signal)
{
	const UBoarCRTSettings* Settings = GetDefault<UBoarCRTSettings>();
	const FBoarCRTSignalPreset& Preset = Settings->GetSignalPreset(Signal);
	PlayPulse(Preset.GlowIntensity * Settings->GetSignalScale(UBoarCRTSettings::GetEffectiveLevel()), Preset.Duration * GlowDurationScale);
}

void UBoarCRTImage::StopPulse()
{
	if (PulseTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PulseTickerHandle);
		PulseTickerHandle.Reset();
	}

	PulseStrength = 0.f;
	PulseDuration = 0.f;
	PulseElapsed = 0.f;
	SetScalar(PulseParameterName, 0.f);
	SetScalar(BoarCRTImageParams::PulseProgress, 1.f);
	UpdateIdleVisibility(false);
}

bool UBoarCRTImage::TickPulse(float DeltaTime)
{
	PulseElapsed += DeltaTime;
	const float Alpha = PulseDuration > 0.f ? FMath::Clamp(PulseElapsed / PulseDuration, 0.f, 1.f) : 1.f;

	SetScalar(PulseParameterName, GetPulseValue());
	SetScalar(BoarCRTImageParams::PulseProgress, Alpha);

	if (Alpha >= 1.f)
	{
		PulseStrength = 0.f;
		PulseDuration = 0.f;
		PulseElapsed = 0.f;
		PulseTickerHandle.Reset();
		UpdateIdleVisibility(false);
		return false;
	}

	return true;
}

void UBoarCRTImage::SetScalar(FName ParameterName, float Value)
{
	if (ParameterName.IsNone())
		return;

	if (UMaterialInstanceDynamic* DynamicMaterial = Cast<UMaterialInstanceDynamic>(GetBrush().GetResourceObject()))
	{
		DynamicMaterial->SetScalarParameterValue(ParameterName, Value);
	}
}

void UBoarCRTImage::UpdateIdleVisibility(bool bPulsing)
{
	if (bUseLevelOverlayMaterial || !bCollapseWhenIdle)
		return;

	SetVisibility(bPulsing ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UBoarCRTImage::UnbindLevelChanged()
{
	if (LevelChangedHandle.IsValid())
	{
		UBoarCRTSettings::OnLevelChanged().Remove(LevelChangedHandle);
		LevelChangedHandle.Reset();
	}
}

void UBoarCRTImage::ReleaseSlateResources(bool bReleaseChildren)
{
	// 画面を閉じた・作り直したときに、Pulseや購読を次の表示へ残さない。
	StopPulse();
	UnbindLevelChanged();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UBoarCRTImage::BeginDestroy()
{
	if (PulseTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PulseTickerHandle);
		PulseTickerHandle.Reset();
	}

	UnbindLevelChanged();
	Super::BeginDestroy();
}

#if WITH_EDITOR
const FText UBoarCRTImage::GetPaletteCategory()
{
	return LOCTEXT("PaletteCategory", "REBoarGetch");
}
#endif

#undef LOCTEXT_NAMESPACE
