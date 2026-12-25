#include "UI/Facility/BoarGadgetPreviewImage.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"

bool UBoarGadgetPreviewImage::EnsureMaterialInstance()
{
	if (!PreviewMaterialInstance && PreviewMaterial)
	{
		PreviewMaterialInstance = UMaterialInstanceDynamic::Create(PreviewMaterial, this);
		SetBrushFromMaterial(PreviewMaterialInstance);
	}
	return PreviewMaterialInstance != nullptr;
}

bool UBoarGadgetPreviewImage::ShowNoSignal()
{
	// 次に映像を出すときに最初のコマから始まるよう、映していた物は忘れる。
	DisplayedTexture = nullptr;
	if (!EnsureMaterialInstance())
		return false;
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("NoSignal"), 1.f);
	return true;
}

bool UBoarGadgetPreviewImage::ShowPreview(const FBoarGadgetPreviewClip& Clip, UTexture2D* StillImage)
{
	const bool bPlayable = Clip.IsPlayable();
	UTexture2D* Texture = bPlayable ? Clip.Sheet.Get() : StillImage;
	if (!Texture || !PreviewMaterial)
	{
		DisplayedTexture = nullptr;
		return false;
	}
	if (Texture == DisplayedTexture)
		return true;

	if (!EnsureMaterialInstance())
		return false;
	DisplayedTexture = Texture;
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("NoSignal"), 0.f);

	// 紹介画像は「1コマだけの映像」として同じMaterialで描く。
	const int32 Columns = bPlayable ? Clip.Columns : 1;
	const int32 Rows = bPlayable ? Clip.Rows : 1;
	const float FrameWidth = static_cast<float>(Texture->GetSizeX()) / Columns;
	const float FrameHeight = static_cast<float>(Texture->GetSizeY()) / Rows;
	PreviewMaterialInstance->SetTextureParameterValue(TEXT("Sheet"), Texture);
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("Columns"), Columns);
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("Rows"), Rows);
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("FrameCount"), bPlayable ? Clip.FrameCount : 1);
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("FramesPerSecond"), bPlayable ? Clip.FramesPerSecond : 1.f);
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("FrameAspect"), FrameHeight > 0.f ? FrameWidth / FrameHeight : 1.f);
	// UI MaterialのTimeは起動からのアプリの時刻。映し始めの時刻を渡し、最初のコマから流す。
	PreviewMaterialInstance->SetScalarParameterValue(TEXT("StartTime"), static_cast<float>(FApp::GetCurrentTime() - GStartTime));
	return true;
}
