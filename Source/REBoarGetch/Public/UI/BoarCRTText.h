#pragma once

#include "CoreMinimal.h"
#include "Components/TextBlock.h"
#include "BoarCRTText.generated.h"

/**
 * 文字の形（フチを含む）の中だけに、CRT共通の走査線・微細ノイズを重ねるためのText Block。
 * 背景にPanelが無い文字（タイトルのPRESS STARTなど）で、同じ文字・フォントのText Blockの真上に置いて使います。
 * MaterialはUBoarCRTSettingsの常時Overlayをそのまま使い、強さの切り替えに追従します。OFFでは描画しません。
 * Panelや画像の形に重ねるときは、UBoarCRTImageのMaskTextureを使います。
 */
UCLASS(meta = (DisplayName = "Boar CRT Text"))
class REBOARGETCH_API UBoarCRTText : public UTextBlock
{
	GENERATED_BODY()

public:
	UBoarCRTText(const FObjectInitializer& ObjectInitializer);

	/** この部品だけOverlayを弱める倍率（0～1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IntensityScale = 1.f;

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void BeginDestroy() override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

private:
	/** 現在のCRTの強さのOverlay Materialを、文字とフチへ設定します。 */
	void ApplyCRTMaterial();

	/** OnLevelChangedの購読を解除します。 */
	void UnbindLevelChanged();

	/** OnLevelChangedの購読ハンドル。Widgetの寿命に合わせて解除します。 */
	FDelegateHandle LevelChangedHandle;
};
