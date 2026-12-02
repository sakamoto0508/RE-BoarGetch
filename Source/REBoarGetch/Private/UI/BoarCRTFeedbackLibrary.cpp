#include "UI/BoarCRTFeedbackLibrary.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "UI/BoarCRTImage.h"
#include "UI/BoarCRTScreen.h"

int32 UBoarCRTFeedbackLibrary::PlayCRTFeedback(UUserWidget* Widget, FName Tag)
{
	if (!Widget || !Widget->WidgetTree || Tag.IsNone())
		return 0;

	int32 Count = 0;
	Widget->WidgetTree->ForEachWidget([Tag, &Count](UWidget* Child)
	{
		if (UBoarCRTScreen* Screen = Cast<UBoarCRTScreen>(Child); Screen && Screen->FeedbackTags.Contains(Tag))
		{
			Screen->PlaySignal(Screen->FeedbackSignal);
			++Count;
		}
		else if (UBoarCRTImage* Image = Cast<UBoarCRTImage>(Child); Image && Image->FeedbackTags.Contains(Tag))
		{
			Image->PlaySignalGlow(Image->FeedbackSignal);
			++Count;
		}
	});

	return Count;
}

void UBoarCRTFeedbackLibrary::StopCRTFeedback(UUserWidget* Widget)
{
	if (!Widget || !Widget->WidgetTree)
		return;

	Widget->WidgetTree->ForEachWidget([](UWidget* Child)
	{
		if (UBoarCRTScreen* Screen = Cast<UBoarCRTScreen>(Child))
		{
			Screen->CancelPendingSignal();
			Screen->StopSignal();
		}
		else if (UBoarCRTImage* Image = Cast<UBoarCRTImage>(Child); Image && !Image->bUseLevelOverlayMaterial)
		{
			Image->StopPulse();
		}
	});
}
