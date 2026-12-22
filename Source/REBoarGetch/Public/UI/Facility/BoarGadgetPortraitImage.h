#pragma once

#include "CoreMinimal.h"
#include "Components/Image.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "BoarGadgetPortraitImage.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;

/**
 * ガジェット紹介画像（背景透過のカラー画像）を、解放状態に合わせてシルエット・ホログラム・カラーで描くImageです。
 * 見え方は共通のUI Material（M_UI_GadgetPortrait）が1枚の画像から作り、このImageは自分専用のDynamic Material Instanceへ
 * 画像と混ぜ具合を渡すだけです。解放状態の判定は持たず、渡された状態を映します。値は状態が変わったときだけ書き、毎フレームは書きません。
 * 画像が無いときはPlaceholderTextureを描き、それも無ければ非表示にします（操作は止めません）。
 */
UCLASS(meta = (DisplayName = "Boar Gadget Portrait Image"))
class REBOARGETCH_API UBoarGadgetPortraitImage : public UImage
{
	GENERATED_BODY()

public:
	/** 画像と解放状態を表示します。Textureがnullなら共通のPlaceholderTextureを使います。 */
	void SetPortrait(UTexture2D* Texture, EBoarGadgetUnlockState State);

	/**
	 * 混ぜ具合を直接指定します（解放演出用）。Hologram：0＝シルエット→1＝ホログラム、Color：0→1＝カラー、
	 * ColorReveal：カラーにする範囲（上から、0～1）、FormProgress：描く範囲（下から、0～1）。通常の表示はSetPortraitを使います。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Gadget Portrait")
	void SetPortraitBlend(float Hologram, float Color, float ColorReveal = 1.f, float FormProgress = 1.f);

	/**
	 * このImage専用のDynamic Material Instance（PortraitMaterialが無ければnullptr）。解放演出が色・走査線などの値を上書きするときに使います。
	 * 他の画像の見え方には影響しません。
	 */
	UMaterialInstanceDynamic* GetPortraitMaterial();

	/** 表示中の画像（Placeholderを含む）。 */
	UTexture2D* GetDisplayedTexture() const { return DisplayedTexture; }

	/** 3つの見え方を描く共通のUI Material（Material Instance）。このImageごとにDynamic Material Instanceを作って使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gadget Portrait")
	TObjectPtr<UMaterialInterface> PortraitMaterial;

	/** 紹介画像も表示アイコンも無いときに描く共通の画像です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gadget Portrait")
	TObjectPtr<UTexture2D> PlaceholderTexture;

	/** Materialの画像のTexture Parameter名です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gadget Portrait")
	FName TextureParameterName = TEXT("Portrait");

private:

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PortraitMaterialInstance;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DisplayedTexture;
};
