#include "UI/CRT/BoarCRTMenuEntry.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/Slider.h"
#include "Engine/Texture2D.h"
#include "UI/CRT/BoarCRTImage.h"

void UBoarCRTMenuEntry::NativePreConstruct()
{
	Super::NativePreConstruct();
	// Designerでも非選択時の見た目を確認できるようにする。
	ResolveWidgets();
	ApplyVisuals();
}

void UBoarCRTMenuEntry::NativeConstruct()
{
	Super::NativeConstruct();
	ResolveWidgets();
	bSelected = HasFocusedDescendants();
	ApplyVisuals();
}

void UBoarCRTMenuEntry::ResolveWidgets()
{
	auto Find = [this](FName Name) { return WidgetTree && !Name.IsNone() ? WidgetTree->FindWidget(Name) : nullptr; };
	Frame = Cast<UImage>(Find(FrameWidgetName));
	FocusGlow = Cast<UBoarCRTImage>(Find(FocusGlowWidgetName));
	Marker = Find(MarkerWidgetName);
	LockMarker = Find(LockMarkerWidgetName);

	// ラベルはNamed Slotの中身（親画面が配置したもの）から探す。親のC++がボタンを名前で探せるよう、ボタンは親の木に置かれている。
	Label = nullptr;
	AccentSlider = nullptr;
	if (UWidget* Content = GetContentForSlot(ContentSlotName))
	{
		UWidgetTree::ForWidgetAndChildren(Content, [this](UWidget* Child)
		{
			if (!Label)
			{
				Label = Cast<UTextBlock>(Child);
			}

			if (!AccentSlider)
			{
				AccentSlider = Cast<USlider>(Child);
			}
		});
	}
}

void UBoarCRTMenuEntry::SetSelected(bool bInSelected, bool bPlayFocusEffect)
{
	const bool bBecameSelected = bInSelected && !bSelected;
	bSelected = bInSelected;
	ApplyVisuals();

	// 選択になった瞬間だけ光らせる。表示の切り替え自体は即時で、演出の終了を待たない。
	if (bBecameSelected && bPlayFocusEffect && FocusGlow)
	{
		FocusGlow->PlaySignalGlow(EBoarCRTSignal::Focus);
	}
	else if (!bInSelected && FocusGlow)
	{
		// 素早く選択を移したとき、前の項目に光が残って選択が二重に見えないようにする。
		FocusGlow->StopPulse();
	}
}

void UBoarCRTMenuEntry::SetAvailable(bool bInAvailable)
{
	bAvailable = bInAvailable;
	ApplyVisuals();
}

void UBoarCRTMenuEntry::ApplyVisuals()
{
	if (Frame)
	{
		if (UTexture2D* Texture = bSelected ? SelectedFrameTexture : NormalFrameTexture)
		{
			Frame->SetBrushResourceObject(Texture);
		}
	}

	if (Marker)
	{
		Marker->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	if (Label)
	{
		FLinearColor Color = bSelected ? SelectedLabelColor : NormalLabelColor;
		Color.A *= !bAvailable ? UnavailableLabelOpacity : bSelected ? 1.f : NormalLabelOpacity;
		Label->SetColorAndOpacity(FSlateColor(Color));
	}

	if (LockMarker)
	{
		LockMarker->SetVisibility(bAvailable ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (AccentSlider)
	{
		// 枠と同じく、選択中はつまみもアンバーにして、どの値を動かすのかを示す。
		AccentSlider->SetSliderHandleColor(bSelected ? SelectedAccentColor : NormalAccentColor);
	}
}

void UBoarCRTMenuEntry::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnAddedToFocusPath(InFocusEvent);
	SetSelected(true);
}

void UBoarCRTMenuEntry::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnRemovedFromFocusPath(InFocusEvent);
	SetSelected(false);
}
