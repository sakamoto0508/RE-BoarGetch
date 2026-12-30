#include "UI/Facility/BoarGadgetUnlockRevealWidget.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/BoarPlayerController.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIInput.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "UI/CRT/BoarCRTMenuEntry.h"
#include "UI/Facility/BoarGadgetPortraitImage.h"

#define LOCTEXT_NAMESPACE "BoarGadgetUnlockReveal"

namespace
{
	float RevealEaseOut(float U)
	{
		U = FMath::Clamp(U, 0.f, 1.f);
		return 1.f - FMath::Square(1.f - U);
	}

	float EaseInOut(float U)
	{
		return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(U, 0.f, 1.f));
	}

	/** Start からの経過を Duration で割った進行（0〜1）。 */
	float Progress(float Elapsed, float Start, float Duration)
	{
		return Duration <= KINDA_SMALL_NUMBER ? (Elapsed >= Start ? 1.f : 0.f) : FMath::Clamp((Elapsed - Start) / Duration, 0.f, 1.f);
	}

	void SetRevealShown(UWidget* Widget, bool bShown, bool bHitTest = false)
	{
		if (Widget)
			Widget->SetVisibility(!bShown ? ESlateVisibility::Collapsed
				: bHitTest ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
	}

	void SetOpacity(UWidget* Widget, float Opacity)
	{
		if (Widget)
			Widget->SetRenderOpacity(FMath::Clamp(Opacity, 0.f, 1.f));
	}

	void Tint(UImage* Image, const FLinearColor& Color, float Opacity = 1.f)
	{
		if (Image)
			Image->SetColorAndOpacity(FLinearColor(Color.R, Color.G, Color.B, Color.A * FMath::Clamp(Opacity, 0.f, 1.f)));
	}
}

UBoarGadgetUnlockRevealWidget::UBoarGadgetUnlockRevealWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
	AuthenticatingHeading = LOCTEXT("Authenticating", "ガジェットギア認証中");
	UnlockedHeading = LOCTEXT("UnlockedHeading", "GADGET UNLOCKED");
	UnlockedSubHeading = LOCTEXT("UnlockedSubHeading", "ガジェットギア解放");
	RoleFormat = LOCTEXT("RoleFormat", "{Role}ギア");
	UnlockNote = LOCTEXT("UnlockNote", "装備・試用が可能になりました。");
	ConfirmFormat = LOCTEXT("ConfirmFormat", "{Key}  確認");
	SkipFormat = LOCTEXT("SkipFormat", "{Key}  スキップ");
}

float UBoarGadgetUnlockRevealWidget::BuildStart() const { return OpeningDuration; }
float UBoarGadgetUnlockRevealWidget::MaterializeStart() const { return BuildStart() + HologramBuildDuration; }
float UBoarGadgetUnlockRevealWidget::SuccessStart() const { return MaterializeStart() + MaterializeDuration; }
float UBoarGadgetUnlockRevealWidget::IntroduceStart() const { return SuccessStart() + SuccessDuration; }
float UBoarGadgetUnlockRevealWidget::GetRevealDuration() const
{
	return IntroduceStart() + FMath::Max(PortraitMoveDuration, InfoRevealDuration);
}

void UBoarGadgetUnlockRevealWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!WidgetTree)
		return;

	auto Find = [this](const TCHAR* Name) { return WidgetTree->FindWidget(FName(Name)); };
	Backdrop = Find(TEXT("Backdrop"));
	Window = Find(TEXT("Window"));
	Heading = Cast<UTextBlock>(Find(TEXT("Text_Heading")));
	SubHeading = Cast<UTextBlock>(Find(TEXT("Text_SubHeading")));
	Projector = Cast<UImage>(Find(TEXT("Image_Projector")));
	ProjectorBeam = Cast<UImage>(Find(TEXT("Image_ProjectorBeam")));
	BuildProgress = Cast<UProgressBar>(Find(TEXT("Progress_Build")));
	Portrait = Cast<UBoarGadgetPortraitImage>(Find(TEXT("Image_Portrait")));
	SuccessRing = Cast<UImage>(Find(TEXT("Image_SuccessRing")));
	SparkPanel = Cast<UPanelWidget>(Find(TEXT("SparkPanel")));
	InfoPanel = Find(TEXT("InfoPanel"));
	NameText = Cast<UTextBlock>(Find(TEXT("Text_GadgetName")));
	RoleText = Cast<UTextBlock>(Find(TEXT("Text_GadgetRole")));
	DescriptionText = Cast<UTextBlock>(Find(TEXT("Text_GadgetDescription")));
	NoteText = Cast<UTextBlock>(Find(TEXT("Text_UnlockNote")));
	ConfirmButton = Cast<UButton>(Find(TEXT("Button_Confirm")));
	ConfirmFrame = Cast<UBoarCRTMenuEntry>(Find(TEXT("ConfirmEntry")));
	GuideText = Cast<UTextBlock>(Find(TEXT("Text_Guide")));

	if (ConfirmButton)
	{
		// キーは画面全体（PreviewKeyDown）で先に受ける。ボタンはマウスのクリックだけに使う。
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &UBoarGadgetUnlockRevealWidget::HandleConfirmClicked);
	}
	if (const auto* BoarPC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		bGamepadLabels = BoarPC->WasLastInputGamepad();

	// 背景は表示中ずっとマウスを受け止め、背後の画面を押させない。
	if (Backdrop)
		Backdrop->SetVisibility(ESlateVisibility::Visible);
	ApplyStaticContent();
	ApplyVisuals();
}

void UBoarGadgetUnlockRevealWidget::NativeDestruct()
{
	// 途中で外されても（画面の強制終了・Level遷移）形成のSEを残さない。解放状態は保存済みなので何もしない。
	StopBuildSound();
	if (ConfirmButton)
		ConfirmButton->OnClicked.RemoveDynamic(this, &UBoarGadgetUnlockRevealWidget::HandleConfirmClicked);
	Phase = EBoarUnlockRevealPhase::Idle;
	PendingConfirmKey = FKey();
	Super::NativeDestruct();
}

bool UBoarGadgetUnlockRevealWidget::StartReveal(const FBoarGadgetUnlockRevealData& Data)
{
	if (Phase != EBoarUnlockRevealPhase::Idle || bFinished)
		return false;

	GadgetId = Data.GadgetId;
	GadgetName = Data.Name;
	GadgetRole = Data.Role;
	GadgetDescription = Data.Description;
	PortraitTexture = Data.Portrait;
	Elapsed = 0.f;
	CloseElapsed = 0.f;
	bSuccessPlayed = false;
	PendingConfirmKey = FKey();

	ApplyStaticContent();
	EnterPhase(EBoarUnlockRevealPhase::Opening);
	ApplyVisuals();
	SetFocus();
	return true;
}

void UBoarGadgetUnlockRevealWidget::ApplyStaticContent()
{
	if (NameText)
		NameText->SetText(GadgetName);
	if (RoleText)
	{
		RoleText->SetText(GadgetRole.IsEmpty() ? FText::GetEmpty() : FText::FormatNamed(RoleFormat, TEXT("Role"), GadgetRole));
		RoleText->SetColorAndOpacity(FSlateColor(AccentColor));
	}
	if (DescriptionText)
		DescriptionText->SetText(GadgetDescription);
	if (NoteText)
		NoteText->SetText(UnlockNote);
	if (SubHeading)
		SubHeading->SetText(UnlockedSubHeading);
	if (BuildProgress)
		BuildProgress->SetFillColorAndOpacity(HologramColor);
	RefreshGuide();

	// 紹介画像：解放タブと同じ共通Material。色・幅・強さはこの画面の設定で上書きする（このImage専用のInstance）。
	if (Portrait)
	{
		Portrait->SetPortrait(PortraitTexture, EBoarGadgetUnlockState::Unlockable);
		if (UMaterialInstanceDynamic* Material = Portrait->GetPortraitMaterial())
		{
			Material->SetVectorParameterValue(TEXT("HologramColor"), HologramColor);
			Material->SetVectorParameterValue(TEXT("AccentColor"), AccentColor);
			Material->SetScalarParameterValue(TEXT("ScanBandWidth"), ScanBandWidth);
			Material->SetScalarParameterValue(TEXT("HologramGlow"), HologramGlow);
			Material->SetScalarParameterValue(TEXT("ScanGlow"), ScanGlow);
			// 形成中の輪郭はシアン（黄色は成功の瞬間だけ使う）。
			Material->SetScalarParameterValue(TEXT("AccentStrength"), 0.f);
		}
	}
}

void UBoarGadgetUnlockRevealWidget::ShowConfirm(bool bShown, bool bClickable)
{
	SetRevealShown(ConfirmFrame ? static_cast<UWidget*>(ConfirmFrame) : ConfirmButton.Get(), bShown, bClickable);
}

void UBoarGadgetUnlockRevealWidget::RefreshGuide()
{
	if (!GuideText)
		return;
	const FText Key = UBoarInputDisplayLibrary::GetKeyLabel(bGamepadLabels ? EKeys::Gamepad_FaceButton_Right : EKeys::Enter);
	const FText& Format = Phase < EBoarUnlockRevealPhase::AwaitConfirm ? SkipFormat : ConfirmFormat;
	GuideText->SetText(FText::FormatNamed(Format, TEXT("Key"), Key));
}

void UBoarGadgetUnlockRevealWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// UIの時間（実時間）で進める。World Pause・時間の遅延の影響を受けない。
	if (Phase == EBoarUnlockRevealPhase::Closing)
	{
		CloseElapsed += DeltaTime;
		ApplyVisuals();
		if (CloseElapsed >= CloseDuration)
			FinishClose();
		return;
	}
	if (Phase == EBoarUnlockRevealPhase::Idle)
		return;

	if (Phase != EBoarUnlockRevealPhase::AwaitConfirm)
	{
		Advance(Elapsed + DeltaTime);
		ApplyVisuals();
	}

	// 表示中は背後の画面へフォーカスを渡さない（マウスで背景を押した後なども戻す）。
	if (!HasAnyUserFocus() && !HasFocusedDescendants())
		SetFocus();
}

void UBoarGadgetUnlockRevealWidget::Advance(float NewElapsed)
{
	Elapsed = FMath::Min(NewElapsed, GetRevealDuration());
	const EBoarUnlockRevealPhase Target = Elapsed >= GetRevealDuration() ? EBoarUnlockRevealPhase::AwaitConfirm
		: Elapsed >= IntroduceStart() ? EBoarUnlockRevealPhase::Introduce
		: Elapsed >= SuccessStart() ? EBoarUnlockRevealPhase::Success
		: Elapsed >= MaterializeStart() ? EBoarUnlockRevealPhase::Materialize
		: Elapsed >= BuildStart() ? EBoarUnlockRevealPhase::HologramBuild
		: EBoarUnlockRevealPhase::Opening;

	// 1フレームで複数の段階をまたいでも、各段階の入口の処理（SE）は順に1回ずつ行う。
	while (Phase < Target)
		EnterPhase(static_cast<EBoarUnlockRevealPhase>(static_cast<uint8>(Phase) + 1));
}

void UBoarGadgetUnlockRevealWidget::EnterPhase(EBoarUnlockRevealPhase NewPhase)
{
	Phase = NewPhase;
	switch (NewPhase)
	{
	case EBoarUnlockRevealPhase::Opening:
		if (ConfirmFrame)
			ConfirmFrame->SetSelected(false, false);
		RefreshGuide();
		break;
	case EBoarUnlockRevealPhase::HologramBuild:
		if (!bSkipping && HologramBuildSound && !BuildSoundComponent)
			if (auto* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
				BuildSoundComponent = Audio->SpawnSoundEffect2D(this, HologramBuildSound, HologramBuildVolume, 1.f);
		break;
	case EBoarUnlockRevealPhase::Success:
		// カラーになった瞬間：形成の音を止め、成功の音と画面の発光を1回だけ。
		StopBuildSound();
		PlaySuccessOnce();
		break;
	case EBoarUnlockRevealPhase::AwaitConfirm:
		StopBuildSound();
		ShowConfirm(true, true);
		// 決定の対象はこのボタンだけなので、ラボの一覧で選んでいる項目と同じ見た目にする。
		if (ConfirmFrame)
			ConfirmFrame->SetSelected(true);
		RefreshGuide();
		break;
	default:
		break;
	}
}

void UBoarGadgetUnlockRevealWidget::PlaySuccessOnce()
{
	if (bSuccessPlayed)
		return;
	bSuccessPlayed = true;
	if (UnlockSuccessSound)
		if (auto* Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
			Audio->PlaySoundEffect2D(this, UnlockSuccessSound, UnlockSuccessVolume, 1.f);
	UBoarCRTFeedbackLibrary::PlayCRTFeedback(this, CRTFeedbackTags::Unlock);
}

void UBoarGadgetUnlockRevealWidget::StopBuildSound()
{
	if (BuildSoundComponent)
	{
		BuildSoundComponent->Stop();
		BuildSoundComponent = nullptr;
	}
}

void UBoarGadgetUnlockRevealWidget::SkipToConfirm()
{
	if (Phase == EBoarUnlockRevealPhase::Idle || Phase >= EBoarUnlockRevealPhase::AwaitConfirm)
		return;

	StopBuildSound();
	TGuardValue<bool> Skipping(bSkipping, true);
	Advance(GetRevealDuration());
	ApplyVisuals();
}

void UBoarGadgetUnlockRevealWidget::Confirm()
{
	if (Phase != EBoarUnlockRevealPhase::AwaitConfirm)
		return;

	Phase = EBoarUnlockRevealPhase::Closing;
	CloseElapsed = 0.f;
	PendingConfirmKey = FKey();
	ShowConfirm(true, false);
	if (CloseDuration <= 0.f)
		FinishClose();
}

void UBoarGadgetUnlockRevealWidget::FinishClose()
{
	if (bFinished)
		return;
	bFinished = true;
	StopBuildSound();
	Phase = EBoarUnlockRevealPhase::Idle;
	OnFinished.Broadcast();
}

void UBoarGadgetUnlockRevealWidget::HandleConfirmClicked()
{
	Confirm();
}

FReply UBoarGadgetUnlockRevealWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (Phase == EBoarUnlockRevealPhase::Idle)
		return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);

	const FKey Key = KeyEvent.GetKey();
	if (Key.IsGamepadKey() != bGamepadLabels)
	{
		bGamepadLabels = Key.IsGamepadKey();
		RefreshGuide();
	}

	// 表示中のキーはすべてここで止める（背後のタブ切替・装備・解放・戻るへ流さない）。押しっぱなしの繰り返しは使わない。
	if (KeyEvent.IsRepeat() || !(BoarUIInput::IsConfirm(Key) || BoarUIInput::IsBack(Key)))
		return FReply::Handled();

	if (Phase < EBoarUnlockRevealPhase::AwaitConfirm)
		SkipToConfirm(); // この押下は確認には使わない（離しても閉じない）。
	else if (Phase == EBoarUnlockRevealPhase::AwaitConfirm)
		PendingConfirmKey = Key; // 離したときに閉じる（離す入力を背後の画面へ残さない）。
	return FReply::Handled();
}

FReply UBoarGadgetUnlockRevealWidget::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (Phase == EBoarUnlockRevealPhase::Idle)
		return Super::NativeOnKeyUp(Geometry, KeyEvent);

	if (Phase == EBoarUnlockRevealPhase::AwaitConfirm && PendingConfirmKey.IsValid() && KeyEvent.GetKey() == PendingConfirmKey)
		Confirm();
	return FReply::Handled();
}

FReply UBoarGadgetUnlockRevealWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (Phase == EBoarUnlockRevealPhase::Idle)
		return Super::NativeOnMouseButtonDown(Geometry, MouseEvent);

	// 演出中のクリックはスキップ。確認はボタンで行う（背景のクリックでは閉じない）。
	if (Phase < EBoarUnlockRevealPhase::AwaitConfirm && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
		SkipToConfirm();
	return FReply::Handled();
}

FReply UBoarGadgetUnlockRevealWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (bGamepadLabels && !MouseEvent.GetCursorDelta().IsNearlyZero())
	{
		bGamepadLabels = false;
		RefreshGuide();
	}
	return Super::NativeOnMouseMove(Geometry, MouseEvent);
}

void UBoarGadgetUnlockRevealWidget::ApplyVisuals()
{
	const float E = Elapsed;
	const float Close = Phase == EBoarUnlockRevealPhase::Closing ? Progress(CloseElapsed, 0.f, CloseDuration) : 0.f;
	const float Open = RevealEaseOut(Progress(E, 0.f, OpeningDuration));
	const float Build = Progress(E, BuildStart(), HologramBuildDuration);
	const float Mat = Progress(E, MaterializeStart(), MaterializeDuration);
	const float Succ = Progress(E, SuccessStart(), SuccessDuration);
	const float Move = EaseInOut(Progress(E, IntroduceStart(), PortraitMoveDuration));
	const float Info = RevealEaseOut(Progress(E, IntroduceStart(), InfoRevealDuration));
	const bool bSucceeded = E >= SuccessStart();

	// 背景の暗転とウィンドウの出現（控えめな拡大とフェード）。
	if (Backdrop)
	{
		Backdrop->SetRenderOpacity(Open * BackdropOpacity * (1.f - Close));
		if (auto* BackdropImage = Cast<UImage>(Backdrop))
			BackdropImage->SetColorAndOpacity(FLinearColor(0.f, 0.005f, 0.015f, 1.f));
	}
	if (Window)
	{
		Window->SetRenderOpacity(Open * (1.f - Close));
		const float Scale = FMath::Lerp(OpeningScale, 1.f, Open) * FMath::Lerp(1.f, 0.97f, Close);
		Window->SetRenderScale(FVector2D(Scale, Scale));
	}

	// 見出し：認証中 → GADGET UNLOCKED（成功の瞬間に切り替え、色もアクセントへ）。
	if (Heading)
	{
		Heading->SetText(bSucceeded ? UnlockedHeading : AuthenticatingHeading);
		Heading->SetColorAndOpacity(FSlateColor(bSucceeded ? AccentColor : HeadingColor));
		// 認証中は控えめに明滅させる（長い点滅にしない）。
		const float Blink = bSucceeded ? 1.f : FMath::Lerp(0.65f, 1.f, 0.5f + 0.5f * FMath::Cos(E * 7.f));
		Heading->SetRenderOpacity(Blink);
	}
	if (SubHeading)
	{
		SetRevealShown(SubHeading, bSucceeded);
		SubHeading->SetRenderOpacity(RevealEaseOut(Progress(E, SuccessStart(), SuccessDuration * 0.6f)));
	}

	// 投影台と光の柱：形成の開始で点き、実体化が終わると消える。
	const float ProjectorOn = RevealEaseOut(Progress(E, BuildStart() - 0.15f, 0.25f)) * (1.f - RevealEaseOut(Progress(E, SuccessStart(), SuccessDuration)));
	const float Pulse = 0.85f + 0.15f * FMath::Sin(E * 9.f);
	SetRevealShown(Projector, ProjectorOn > 0.f);
	Tint(Projector, HologramColor, ProjectorOn * Pulse);
	const float BeamOn = RevealEaseOut(Progress(E, BuildStart(), 0.2f)) * (1.f - RevealEaseOut(Progress(E, MaterializeStart(), MaterializeDuration)));
	SetRevealShown(ProjectorBeam, BeamOn > 0.f);
	Tint(ProjectorBeam, HologramColor, BeamOn * 0.55f);

	// 形成の進捗バー（形成中だけ）。
	if (BuildProgress)
	{
		const bool bShowBar = E >= BuildStart() && E < SuccessStart();
		SetRevealShown(BuildProgress, bShowBar);
		BuildProgress->SetPercent(Build);
		BuildProgress->SetRenderOpacity(1.f - Mat);
	}

	// 紹介画像：下から形成 → 上からカラーへ → 成功の瞬間だけ輪郭を黄色く → 紹介の位置と大きさへ。
	if (Portrait)
	{
		Portrait->SetPortraitBlend(1.f, E >= MaterializeStart() ? 1.f : 0.f, Mat, Build);
		if (UMaterialInstanceDynamic* Material = Portrait->GetPortraitMaterial())
			Material->SetScalarParameterValue(TEXT("SuccessGlow"), SuccessGlow * FMath::Sin(PI * Succ));
		Portrait->SetRenderTranslation(PortraitIntroOffset * Move);
		const float Scale = FMath::Lerp(1.f, PortraitIntroScale, Move);
		Portrait->SetRenderScale(FVector2D(Scale, Scale));
	}

	// 成功のリングと光の粒：成功の時間だけ。広がりながら薄くなる。
	const bool bBurst = Succ > 0.f && Succ < 1.f;
	if (SuccessRing)
	{
		SetRevealShown(SuccessRing, bBurst);
		const float Ring = RevealEaseOut(Succ);
		const float Scale = FMath::Lerp(SuccessRingScale.X, SuccessRingScale.Y, Ring);
		SuccessRing->SetRenderScale(FVector2D(Scale, Scale));
		Tint(SuccessRing, AccentColor, 1.f - Ring);
	}
	if (SparkPanel)
	{
		SetRevealShown(SparkPanel, bBurst);
		const int32 Count = SparkPanel->GetChildrenCount();
		for (int32 I = 0; I < Count; ++I)
		{
			UWidget* Spark = SparkPanel->GetChildAt(I);
			if (!Spark)
				continue;
			const float Angle = 2.f * PI * (I + 0.5f * (I % 2)) / FMath::Max(Count, 1) + 0.3f;
			const float Distance = SparkDistance * (0.75f + 0.25f * (I % 3) / 2.f) * RevealEaseOut(Succ);
			Spark->SetRenderTranslation(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance);
			Spark->SetRenderOpacity((1.f - Succ) * FMath::Min(Succ * 6.f, 1.f));
			if (auto* SparkImage = Cast<UImage>(Spark))
				Tint(SparkImage, AccentColor);
		}
	}

	// 名前・説明・確認ボタン：画像の拡大と同時に右から出す。
	if (InfoPanel)
	{
		SetRevealShown(InfoPanel, E >= IntroduceStart());
		InfoPanel->SetRenderOpacity(Info);
		InfoPanel->SetRenderTranslation(FVector2D(FMath::Lerp(40.f, 0.f, Info), 0.f));
	}
	ShowConfirm(E >= IntroduceStart(), Phase == EBoarUnlockRevealPhase::AwaitConfirm);
}

#undef LOCTEXT_NAMESPACE
