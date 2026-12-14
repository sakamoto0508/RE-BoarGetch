#include "UI/Gameplay/BoarStageIntroductionTitleWidget.h"

#include "Components/TextBlock.h"
#include "Presentation/Common/BoarPresentationTiming.h"

void UBoarStageIntroductionTitleWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// ShowTitleまでの間に文字が既定値のまま見えないよう、透明から始める。
	SetRenderOpacity(0.f);
}

void UBoarStageIntroductionTitleWidget::ShowTitle(const FText& StageName, int32 TargetCaptureCount)
{
	if (StageNameText)
		StageNameText->SetText(StageName);

	if (TargetText)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Count"), FText::AsNumber(FMath::Max(0, TargetCaptureCount)));
		TargetText->SetText(FText::Format(TargetFormat, Args));
	}

	ShowAge = 0.f;
	HideDuration = -1.f;
	SetRenderOpacity(FadeInTime > 0.f ? 0.f : 1.f);
}

void UBoarStageIntroductionTitleWidget::HideTitle(float Duration)
{
	if (HideDuration >= 0.f)
		return;

	HideDuration = FMath::Max(0.f, Duration);
	HideAge = 0.f;

	if (HideDuration <= 0.f)
		RemoveFromParent();
}

void UBoarStageIntroductionTitleWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// ロード直後の長いフレームでフェードが一瞬で終わらないよう、1フレームの進みを打ち切る。
	const float Dt = FMath::Min(InDeltaTime, BoarPresentationTiming::MaxFrameDeltaTime);

	if (HideDuration > 0.f)
	{
		HideAge += Dt;
		const float FadeOut = FMath::Clamp(1.f - HideAge / HideDuration, 0.f, 1.f);
		SetRenderOpacity(FMath::Min(GetRenderOpacity(), FadeOut));

		if (HideAge >= HideDuration)
			RemoveFromParent();
		return;
	}

	if (ShowAge >= 0.f && FadeInTime > 0.f && ShowAge < FadeInTime)
	{
		ShowAge += Dt;
		SetRenderOpacity(FMath::Clamp(ShowAge / FadeInTime, 0.f, 1.f));
	}
}
