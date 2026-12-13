#include "UI/CRT/BoarCRTText.h"

#include "Materials/MaterialInterface.h"
#include "UI/CRT/BoarCRTSettings.h"

#define LOCTEXT_NAMESPACE "BoarCRTText"

UBoarCRTText::UBoarCRTText(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 装飾なのでClick・Hover・Focusを一切受けない。
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBoarCRTText::SynchronizeProperties()
{
	Super::SynchronizeProperties();

	if (!LevelChangedHandle.IsValid())
		LevelChangedHandle = UBoarCRTSettings::OnLevelChanged().AddUObject(this, &UBoarCRTText::ApplyCRTMaterial);

	ApplyCRTMaterial();
}

void UBoarCRTText::ApplyCRTMaterial()
{
	UMaterialInterface* OverlayMaterial = UBoarCRTSettings::LoadOverlayMaterial(UBoarCRTSettings::GetEffectiveLevel());

	// 文字色はMaterialへ掛け算される。白にして走査線・ノイズの色を変えず、Alphaだけで強さを調整する。
	const FLinearColor Tint(1.f, 1.f, 1.f, IntensityScale);
	FSlateFontInfo FontInfo = GetFont();
	FontInfo.FontMaterial = OverlayMaterial;
	FontInfo.OutlineSettings.OutlineMaterial = OverlayMaterial;
	FontInfo.OutlineSettings.OutlineColor = Tint;
	// フチの描画から文字の内側を除く。除かないと、内側だけ走査線が二重に掛かる。
	FontInfo.OutlineSettings.bSeparateFillAlpha = true;
	SetFont(FontInfo);
	SetColorAndOpacity(FSlateColor(Tint));
	SetShadowColorAndOpacity(FLinearColor::Transparent);

	// Materialが無いまま描くと白い文字になるため、OFFでは描画しない。
	SetVisibility(OverlayMaterial ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UBoarCRTText::UnbindLevelChanged()
{
	if (LevelChangedHandle.IsValid())
	{
		UBoarCRTSettings::OnLevelChanged().Remove(LevelChangedHandle);
		LevelChangedHandle.Reset();
	}
}

void UBoarCRTText::ReleaseSlateResources(bool bReleaseChildren)
{
	UnbindLevelChanged();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UBoarCRTText::BeginDestroy()
{
	UnbindLevelChanged();
	Super::BeginDestroy();
}

#if WITH_EDITOR
const FText UBoarCRTText::GetPaletteCategory()
{
	return LOCTEXT("PaletteCategory", "REBoarGetch");
}
#endif

#undef LOCTEXT_NAMESPACE
