#include "UI/Facility/BoarGadgetPortraitImage.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

UMaterialInstanceDynamic* UBoarGadgetPortraitImage::GetPortraitMaterial()
{
	// 画像ごとに別のInstanceを持ち、他の画像（一覧・別画面）の見え方を変えない。
	if (!PortraitMaterialInstance && PortraitMaterial)
	{
		PortraitMaterialInstance = UMaterialInstanceDynamic::Create(PortraitMaterial, this);
		SetBrushFromMaterial(PortraitMaterialInstance);
	}
	return PortraitMaterialInstance;
}

void UBoarGadgetPortraitImage::SetPortrait(UTexture2D* Texture, EBoarGadgetUnlockState State)
{
	DisplayedTexture = Texture ? Texture : PlaceholderTexture.Get();
	if (!DisplayedTexture)
	{
		SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	UMaterialInstanceDynamic* Material = GetPortraitMaterial();
	if (!Material)
	{
		// Materialが無い構成でも画像は出す（状態の違いは状態ラベルとLockの印で伝わる）。
		SetBrushFromTexture(DisplayedTexture);
		return;
	}

	Material->SetTextureParameterValue(TextureParameterName, DisplayedTexture);
	switch (State)
	{
	case EBoarGadgetUnlockState::Locked:
		SetPortraitBlend(0.f, 0.f);
		break;
	case EBoarGadgetUnlockState::Unlockable:
		SetPortraitBlend(1.f, 0.f);
		break;
	default:
		SetPortraitBlend(1.f, 1.f);
		break;
	}
}

void UBoarGadgetPortraitImage::SetPortraitBlend(float Hologram, float Color, float ColorReveal, float FormProgress)
{
	if (UMaterialInstanceDynamic* Material = GetPortraitMaterial())
	{
		Material->SetScalarParameterValue(TEXT("HologramAmount"), FMath::Clamp(Hologram, 0.f, 1.f));
		Material->SetScalarParameterValue(TEXT("ColorAmount"), FMath::Clamp(Color, 0.f, 1.f));
		Material->SetScalarParameterValue(TEXT("ColorReveal"), FMath::Clamp(ColorReveal, 0.f, 1.f));
		Material->SetScalarParameterValue(TEXT("FormProgress"), FMath::Clamp(FormProgress, 0.f, 1.f));
	}
}
