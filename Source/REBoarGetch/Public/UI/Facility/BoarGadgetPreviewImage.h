#pragma once

#include "CoreMinimal.h"
#include "Components/Image.h"
#include "Gadget/GadgetPreviewClip.h"
#include "BoarGadgetPreviewImage.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;

/**
 * ガジェットの実演（FBoarGadgetPreviewClip）をループ再生するImageです。
 * コマ送りはUI Material（M_UI_GadgetPreview）が時間から求めるため、このImageは対象が変わったときに値を渡すだけで、毎フレームの更新はしません。
 * 映像が無いガジェットでは紹介画像を縦横比を保って中央へ出し、どちらも無ければ何も出しません。
 */
UCLASS(meta = (DisplayName = "Boar Gadget Preview Image"))
class REBOARGETCH_API UBoarGadgetPreviewImage : public UImage
{
	GENERATED_BODY()

public:
	/** 映像（無ければStillImage）を最初のコマから映します。映している物と同じなら続きから流します。映す物が無ければfalse。 */
	bool ShowPreview(const FBoarGadgetPreviewClip& Clip, UTexture2D* StillImage);

	/** 映像の代わりに砂嵐を映します（未解放のガジェット用。画像は使いません）。Materialが無ければfalse。 */
	bool ShowNoSignal();

	/** 映している画像（映像のコマの一覧、または紹介画像）。砂嵐の間はnullptr。 */
	UTexture2D* GetDisplayedTexture() const { return DisplayedTexture; }

	/** コマ送りをするUI Material（Material Instance）。このImageごとにDynamic Material Instanceを作って使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gadget Preview")
	TObjectPtr<UMaterialInterface> PreviewMaterial;

private:
	/** Dynamic Material Instanceを初回だけ作ります。Materialが無ければfalse。 */
	bool EnsureMaterialInstance();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PreviewMaterialInstance;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DisplayedTexture;
};
