#include "UI/CRT/BoarCRTFeedbackLibrary.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "UI/CRT/BoarCRTImage.h"
#include "UI/CRT/BoarCRTScreen.h"
#include "REBoarGetch.h"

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

void UBoarCRTFeedbackLibrary::WarnUnknownTags(const UObject* Owner, const TArray<FName>& Tags)
{
	for (const FName Tag : Tags)
	{
		if (!CRTFeedbackTags::IsKnown(Tag))
		{
			UE_LOG(LogREBoarGetch, Warning, TEXT("[CRT] %s: FeedbackTags の \"%s\" はどの画面からも送られないタグです（打ち間違いの可能性があります）。"),
				*GetPathNameSafe(Owner), *Tag.ToString());
		}
	}
}

void UBoarCRTFeedbackLibrary::StopCRTFeedback(UUserWidget* Widget)
{
	if (!Widget || !Widget->WidgetTree)
		return;

	// WidgetTreeの走査は中のUser Widget自身のツリーへは入らないので、行・カードの演出は再帰して止める。
	Widget->WidgetTree->ForEachWidget([](UWidget* Child)
	{
		if (UUserWidget* Nested = Cast<UUserWidget>(Child))
		{
			StopCRTFeedback(Nested);
		}
		else if (UBoarCRTScreen* Screen = Cast<UBoarCRTScreen>(Child))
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
