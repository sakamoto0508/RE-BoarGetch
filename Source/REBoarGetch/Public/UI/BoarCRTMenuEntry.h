#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarCRTMenuEntry.generated.h"

class UBoarCRTImage;
class UImage;
class UTextBlock;
class UTexture2D;

/**
 * CRT端末風メニューの1項目の見た目（枠・選択マーカー・ラベル色・選択時の光の走査）。
 * ボタン本体はNamed Slot（ActionContent）へ置き、親画面のWidget Treeに属したままにします（親のC++が名前でボタンを探せるように）。
 * フォーカスが項目内に入った・出たときだけ表示を切り替え、操作や画面遷移は親画面が担当します。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarCRTMenuEntry : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 選択表示を切り替えます。フォーカスの出入りで自動的に呼ばれます。
	 * @param bPlayFocusEffect trueなら、選択になった瞬間に光の走査を再生します（連続入力でも重ねず、最新の項目だけ光ります）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT Menu")
	void SetSelected(bool bInSelected, bool bPlayFocusEffect = true);

	/** 選択表示中か。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|CRT Menu")
	bool IsSelected() const { return bSelected; }

	/**
	 * 操作できない項目（未解放など）として表示します。ラベルを暗くし、Lockのマーカーを出します。
	 * 決定できるかどうかの判定は親画面が持ち、ここでは見た目だけを切り替えます。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT Menu")
	void SetAvailable(bool bInAvailable);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;

	/** 枠のImage名。選択状態でTextureを差し替えます。 */
	UPROPERTY(EditDefaultsOnly, Category = "CRT Menu|Widget References")
	FName FrameWidgetName = TEXT("Frame");

	/** 選択時に光の走査を出す発光用UBoarCRTImageの名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "CRT Menu|Widget References")
	FName FocusGlowWidgetName = TEXT("FocusGlow");

	/** 選択中だけ表示するマーカー（▶など）のWidget名。色以外でも選択を区別するために使います。 */
	UPROPERTY(EditDefaultsOnly, Category = "CRT Menu|Widget References")
	FName MarkerWidgetName = TEXT("SelectMarker");

	/** ボタンとラベルを入れるNamed Slotの名前。最初に見つかったTextBlockをラベルとして色を切り替えます。 */
	UPROPERTY(EditDefaultsOnly, Category = "CRT Menu|Widget References")
	FName ContentSlotName = TEXT("ActionContent");

	/** 非選択時の枠Texture。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	TObjectPtr<UTexture2D> NormalFrameTexture;

	/** 選択時の枠Texture（アンバーの太枠と発光）。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	TObjectPtr<UTexture2D> SelectedFrameTexture;

	/** 非選択時のラベル色。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	FLinearColor NormalLabelColor = FLinearColor(0.66f, 0.86f, 0.96f, 1.f);

	/** 選択時のラベル色。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	FLinearColor SelectedLabelColor = FLinearColor(1.f, 0.96f, 0.84f, 1.f);

	/** 非選択時のラベルの不透明度（0～1）。選択項目との明暗差を作ります。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NormalLabelOpacity = 0.82f;

	/** 操作できない項目のラベルの不透明度（0～1）。読める明るさは残します。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnavailableLabelOpacity = 0.55f;

	/** 中に入れたスライダーのつまみの色（非選択時）。項目の中にUSliderがあるときだけ使います。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	FLinearColor NormalAccentColor = FLinearColor(0.35f, 0.88f, 1.f, 1.f);

	/** 中に入れたスライダーのつまみの色（選択時）。 */
	UPROPERTY(EditAnywhere, Category = "CRT Menu|Style")
	FLinearColor SelectedAccentColor = FLinearColor(1.f, 0.7f, 0.12f, 1.f);

	/** 操作できない項目だけに表示するWidget名（Lockのアイコンなど）。 */
	UPROPERTY(EditDefaultsOnly, Category = "CRT Menu|Widget References")
	FName LockMarkerWidgetName = TEXT("LockMarker");

private:
	/** 名前設定から部品を解決します。 */
	void ResolveWidgets();

	/** 現在の選択状態を部品へ反映します。 */
	void ApplyVisuals();

	/** 選択状態で差し替える枠。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> Frame;

	/** 選択時の光の走査。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarCRTImage> FocusGlow;

	/** 選択中だけ表示するマーカー。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> Marker;

	/** Named Slot内のラベル（親画面のWidget Treeに属するTextBlock）。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;

	/** 操作できない項目にだけ出すマーカー。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> LockMarker;

	/** Named Slot内のスライダー（任意）。選択に合わせてつまみの色を変えます。 */
	UPROPERTY(Transient)
	TObjectPtr<class USlider> AccentSlider;

	/** 選択表示中か。 */
	bool bSelected = false;

	/** 操作できる項目として表示するか。 */
	bool bAvailable = true;
};
