#include "UI/BoarLobbyWidget.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "UI/BoarStageSelectPresenter.h"
#include "Player/BoarPlayerController.h"
#include "UI/BoarLoadoutEntry.h"
#include "Components/ScrollBox.h"
#include "Components/CanvasPanelSlot.h"
#include "UI/BoarStagePreviewActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "UI/BoarCRTImage.h"
#include "UI/BoarCRTScreen.h"
#include "UI/BoarUIInput.h"

namespace
{
	/** 未解放ステージの一覧項目の不透明度。 */
	constexpr float LockedStageEntryOpacity = 0.45f;

	/** カルーセルで中央以外（前・次）のカードの大きさ。 */
	constexpr float CarouselSideCardScale = .72f;

	/** ミニチュアの彩度：ロック中・次のカード／前のカード（中央は1）。 */
	constexpr float DimmedCardSaturation = .18f;
	constexpr float PreviousCardSaturation = .5f;

	/** ミニチュアの色味：ロック中・次のカード／前のカード（中央は白のまま）。 */
	const FLinearColor DimmedCardTint(.5f, .62f, .78f, 1);
	const FLinearColor PreviousCardTint(.75f, .83f, .9f, 1);

	/** ミニチュア撮影用Actorを置く画面外の位置（cm）。 */
	const FVector PreviewActorSpawnLocation(0, 0, -100000);

	// BP側の任意名Widgetを解決します。未配置・未設定の場合はnullptrとして扱います。
	template <typename TWidget>
	TWidget* ResolveLobbyWidget(UWidgetTree* WidgetTree, const FName WidgetName)
	{
		return WidgetTree && !WidgetName.IsNone()
				? Cast<TWidget>(WidgetTree->FindWidget(WidgetName))
				: nullptr;
	}
}

void UBoarLobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ResolveWidgetReferences();
	StageList = ResolveLobbyWidget<UScrollBox>(WidgetTree, StageListWidgetName);
	StageStatus = ResolveLobbyWidget<UTextBlock>(WidgetTree, StageStatusWidgetName);
	StageProgress = ResolveLobbyWidget<UTextBlock>(WidgetTree, StageProgressWidgetName);
	PreviousButton = ResolveLobbyWidget<UButton>(WidgetTree, PreviousButtonName);
	NextButton = ResolveLobbyWidget<UButton>(WidgetTree, NextButtonName);

	if (PreviousButton)
		PreviousButton->OnClicked.AddUniqueDynamic(this, &UBoarLobbyWidget::PreviousStage);

	if (NextButton)
		NextButton->OnClicked.AddUniqueDynamic(this, &UBoarLobbyWidget::NextStage);

	EncyclopediaButton = ResolveLobbyWidget<UButton>(WidgetTree, EncyclopediaButtonName);
	if (EncyclopediaButton)
	{
		EncyclopediaButton->SetVisibility(ESlateVisibility::Collapsed);
		EncyclopediaButton->OnClicked.AddUniqueDynamic(this, &UBoarLobbyWidget::OpenEncyclopedia);
		EncyclopediaButton->OnHovered.AddUniqueDynamic(this, &UBoarLobbyWidget::FocusEncyclopedia);
	}

	if (StartStageButton)
	{
		StartStageButton->OnClicked.AddUniqueDynamic(this, &UBoarLobbyWidget::HandleStartStageClicked);
	}

	if (CancelButton)
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &UBoarLobbyWidget::HandleCancelClicked);
	}
}

void UBoarLobbyWidget::NativeDestruct()
{
	// Viewとモデル両方の通知を解除し、画面外に生成したプレビューActorも破棄します。
	ReleasePreviews();

	if (Presenter)
	{
		Presenter->OnViewChanged.RemoveDynamic(this, &UBoarLobbyWidget::RefreshSelectedStage);
		Presenter->Shutdown();
	}

	if (PreviousButton)
		PreviousButton->OnClicked.RemoveDynamic(this, &UBoarLobbyWidget::PreviousStage);

	if (NextButton)
		NextButton->OnClicked.RemoveDynamic(this, &UBoarLobbyWidget::NextStage);

	for (const auto& Entry : StageEntries)
		if (Entry)
		{
			Entry->OnFocused.RemoveDynamic(this, &UBoarLobbyWidget::SelectStage);
			Entry->OnChosen.RemoveDynamic(this, &UBoarLobbyWidget::ChooseStage);
		}
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->CloseEncyclopediaFrom(this);

	if (EncyclopediaButton)
	{
		EncyclopediaButton->OnClicked.RemoveDynamic(this, &UBoarLobbyWidget::OpenEncyclopedia);
		EncyclopediaButton->OnHovered.RemoveDynamic(this, &UBoarLobbyWidget::FocusEncyclopedia);
	}

	if (StartStageButton)
	{
		StartStageButton->OnClicked.RemoveDynamic(this, &UBoarLobbyWidget::HandleStartStageClicked);
	}

	if (CancelButton)
	{
		CancelButton->OnClicked.RemoveDynamic(this, &UBoarLobbyWidget::HandleCancelClicked);
	}

	Super::NativeDestruct();
}

void UBoarLobbyWidget::ShowStageSelection(UStageConfig* StageConfig)
{
	// 既存の単一ステージ向けBP呼び出しも、共通のカタログ表示へ接続します。
	ShowStageCatalog({StageConfig}, StageConfig);
}

void UBoarLobbyWidget::ShowStageCatalog(const TArray<UStageConfig*>& Stages, UStageConfig* FallbackStage)
{
	for (const auto& Entry : StageEntries)
		if (Entry)
		{
			Entry->OnFocused.RemoveDynamic(this, &UBoarLobbyWidget::SelectStage);
			Entry->OnChosen.RemoveDynamic(this, &UBoarLobbyWidget::ChooseStage);
		}
	// カタログを差し替える前に旧Entryの通知を外し、一覧を作り直します。
	StageEntries.Reset();

	if (StageList)
		StageList->ClearChildren();

	if (!Presenter)
		Presenter = NewObject<UBoarStageSelectPresenter>(this);

	Presenter->Initialize(GetGameInstance(), Stages, FallbackStage);
	Presenter->OnViewChanged.AddUniqueDynamic(this, &UBoarLobbyWidget::RefreshSelectedStage);

	for (int32 I = 0; I < Presenter->GetStageCount(); ++I)
	{
		UBoarLoadoutEntry* Entry = !bUseCarousel && StageList && StageEntryClass
				? CreateWidget<UBoarLoadoutEntry>(GetOwningPlayer(), StageEntryClass)
				: nullptr;
		// カルーセルではEntryを作らず、添字だけPresenterのカタログと揃えておきます。
		StageEntries.Add(Entry);

		if (!Entry)
			continue;

		Entry->OnFocused.AddUniqueDynamic(this, &UBoarLobbyWidget::SelectStage);
		Entry->OnChosen.AddUniqueDynamic(this, &UBoarLobbyWidget::ChooseStage);
		StageList->AddChild(Entry);
	}

	SetVisibility(ESlateVisibility::Visible);
	RefreshSelectedStage();
	bInitialFocusPending = true;

	// 転送端末がステージ情報を受信する表示演出。入力は待たせない。
	PlayCRTSignals(ShowSignalScreenNames, EBoarCRTSignal::Transition, true);
}

void UBoarLobbyWidget::PlayCRTSignals(const TArray<FName>& ScreenNames, EBoarCRTSignal Signal, bool bWaitVisible) const
{
	for (const FName Name : ScreenNames)
	{
		if (UBoarCRTScreen* Screen = ResolveLobbyWidget<UBoarCRTScreen>(WidgetTree, Name))
		{
			if (bWaitVisible)
				Screen->PlaySignalWhenVisible(Signal);
			else
				Screen->PlaySignal(Signal);
		}
	}
}

void UBoarLobbyWidget::PlayCRTGlows(const TArray<FName>& GlowNames, EBoarCRTSignal Signal) const
{
	for (const FName Name : GlowNames)
	{
		if (UBoarCRTImage* Glow = ResolveLobbyWidget<UBoarCRTImage>(WidgetTree, Name))
			Glow->PlaySignalGlow(Signal);
	}
}

void UBoarLobbyWidget::StopCRTPresentation() const
{
	for (const TArray<FName>* Names : {&ShowSignalScreenNames, &ChannelSignalScreenNames})
		for (const FName Name : *Names)
			if (UBoarCRTScreen* Screen = ResolveLobbyWidget<UBoarCRTScreen>(WidgetTree, Name))
			{
				// ACFの遷移終了を待っている表示演出も取り消す。
				Screen->CancelPendingSignal();
				Screen->StopSignal();
			}

	for (const TArray<FName>* Names : {&ChannelGlowNames, &DepartGlowNames})
		for (const FName Name : *Names)
			if (UBoarCRTImage* Glow = ResolveLobbyWidget<UBoarCRTImage>(WidgetTree, Name))
				Glow->StopPulse();

	for (const FName Name : {PreviousArrowGlowName, NextArrowGlowName})
		if (UBoarCRTImage* Glow = ResolveLobbyWidget<UBoarCRTImage>(WidgetTree, Name))
			Glow->StopPulse();
}

void UBoarLobbyWidget::RefreshSelectedStage()
{
	if (!Presenter)
		return;
	// Viewは整形済みのデータを描画します。SaveGameや解放条件を直接参照しません。
	const auto Data = Presenter->GetSelectedStage();

	for (int32 I = 0; I < Presenter->GetStageCount(); ++I)
	{
		if (!StageEntries.IsValidIndex(I) || !StageEntries[I])
			continue;

		const auto Entry = Presenter->GetStage(I);
		StageEntries[I]->Setup(I, Entry.EntryLabel, Entry.bSelected);
		StageEntries[I]->SetAvailable(Entry.bUnlocked);
		StageEntries[I]->SetRenderOpacity(Entry.bUnlocked ? 1.0f : LockedStageEntryOpacity);
	}

	if (PreviousButton)
		PreviousButton->SetIsEnabled(Presenter->CanStep(-1, bUseCarousel));

	if (NextButton)
		NextButton->SetIsEnabled(Presenter->CanStep(1, bUseCarousel));

	if (StageNameText)
		StageNameText->SetText(Data.DisplayName);

	if (StageDescriptionText)
		StageDescriptionText->SetText(Data.Description);

	if (TargetCaptureCountText) TargetCaptureCountText->SetText(
		Data.bValid ? FText::AsNumber(Data.TargetCaptureCount) : FText::GetEmpty());
	if (StageThumbnailImage)
	{
		UTexture2D* Thumbnail = Data.Thumbnail.LoadSynchronous();
		StageThumbnailImage->SetBrushFromTexture(Thumbnail, true);
		StageThumbnailImage->SetVisibility(Thumbnail
				? ESlateVisibility::SelfHitTestInvisible
				: ESlateVisibility::Collapsed);
	}

	if (StartStageButton)
		StartStageButton->SetIsEnabled(Data.bCanStart);

	if (StageStatus)
		StageStatus->SetText(Data.Status);

	if (StageProgress)
		StageProgress->SetText(Data.Progress);

	auto Ratio = [](int32 Found, int32 Total) { return FText::Format(NSLOCTEXT("StageSelect", "Ratio", "{0} / {1}"), Found, Total); };

	if (auto* Coin = ResolveLobbyWidget<UTextBlock>(WidgetTree, CoinProgressTextWidgetName))
		Coin->SetText(Data.bValid && Data.bUnlocked ? Ratio(Data.CoinsFound, Data.CoinsTotal) : FText::FromString(TEXT("—")));

	if (auto* Book = ResolveLobbyWidget<UTextBlock>(WidgetTree, EncyclopediaProgressTextWidgetName))
		Book->SetText(Data.bValid && Data.bUnlocked ? Ratio(Data.BoarsFound, Data.BoarsTotal) : FText::FromString(TEXT("—")));

	RefreshStatusBadge(Data.bValid && Data.bUnlocked && Data.bCleared);

	if (bUseCarousel)
		RefreshCarousel();
}

void UBoarLobbyWidget::HideStageSelection()
{
	StopCRTPresentation();
	// 切り替えの途中で閉じても、次に開いたときに縮小・透明のまま始まらないよう進行を捨てる。
	DioramaSwitch.Reset();
	ReleasePreviews();

	if (Presenter)
		Presenter->Shutdown();

	bInitialFocusPending = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void UBoarLobbyWidget::ResolveWidgetReferences()
{
	StageNameText = ResolveLobbyWidget<UTextBlock>(WidgetTree, StageNameTextWidgetName);
	StageDescriptionText = ResolveLobbyWidget<UTextBlock>(WidgetTree, StageDescriptionTextWidgetName);
	TargetCaptureCountText = ResolveLobbyWidget<UTextBlock>(WidgetTree, TargetCaptureCountTextWidgetName);
	StageThumbnailImage = ResolveLobbyWidget<UImage>(WidgetTree, StageThumbnailImageWidgetName);
	StartStageButton = ResolveLobbyWidget<UButton>(WidgetTree, StartStageButtonWidgetName);
	CancelButton = ResolveLobbyWidget<UButton>(WidgetTree, CancelButtonWidgetName);
}

namespace
{
	// Stage SelectのSEはUI共通SE（Project Settings）を使い、画面ごとに音源参照を持たない。
	void PlayStageSelectSound(const UUserWidget* Widget, EBoarUISound Sound)
	{
		UGameInstance* Instance = Widget ? Widget->GetGameInstance() : nullptr;
		if (auto* Audio = Instance ? Instance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
			Audio->PlayUISound(const_cast<UUserWidget*>(Widget), Sound);
	}
}

void UBoarLobbyWidget::HandleStartStageClicked()
{
	// Presenterの開始判定を通った定義だけを通知し、保存とレベル遷移はStageEntranceに委ねます。
	// 未解放Stageなど開始判定を通らない決定は拒否音を鳴らします（遷移演出の音はStageEntranceが鳴らします）。
	if (UStageConfig* Stage = Presenter ? Presenter->RequestStart() : nullptr)
	{
		PlayStageSelectSound(this, EBoarUISound::Confirm);
		// 端末の応答としての発光だけを出す。転送演出とLevel遷移はStageEntrance・ACFが担当し、ここでは待たない。
		PlayCRTGlows(DepartGlowNames, EBoarCRTSignal::Focus);
		OnStageStartRequested.Broadcast(Stage);
	}
	else if (Presenter)
		PlayStageSelectSound(this, EBoarUISound::Reject);
}

void UBoarLobbyWidget::HandleCancelClicked()
{
	PlayStageSelectSound(this, EBoarUISound::Cancel);
	HideStageSelection();
	OnStageSelectionClosed.Broadcast();
}

void UBoarLobbyWidget::OpenEncyclopedia()
{
	if (auto* PC = Cast<ABoarPlayerController>(GetOwningPlayer()))
		PC->OpenEncyclopedia(this, EncyclopediaButton);
}

void UBoarLobbyWidget::FocusEncyclopedia() { if (EncyclopediaButton) EncyclopediaButton->SetKeyboardFocus(); }

void UBoarLobbyWidget::SelectStage(int32 Index)
{
	if (!Presenter || !Presenter->TrySelect(Index))
		return;

	RefreshSelectedStage();

	if (StageList && StageEntries.IsValidIndex(Index) && StageEntries[Index]) StageList->ScrollWidgetIntoView(
		StageEntries[Index], true);
}

void UBoarLobbyWidget::ChooseStage(int32 Index)
{
	SelectStage(Index);

	if (Presenter && Presenter->GetSelectedIndex() == Index)
		HandleStartStageClicked();
}

void UBoarLobbyWidget::StepStage(int32 Direction)
{
	if (!Presenter)
		return;

	const TGuardValue<bool> StageStepGuard(bStageStepInProgress, true);
	const bool bStepped = Presenter->RequestStep(Direction, bUseCarousel);
	if (bStepped)
	{
		PlayStageSelectSound(this, EBoarUISound::Select);

		// チャンネル切替の演出は選択の結果を表すだけで、選択や入力を待たせない。
		// 連打したときはScreen側が最短間隔で受け付けを絞り、乱れを積み重ねない。
		PlayCRTSignals(ChannelSignalScreenNames, EBoarCRTSignal::Transition, false);
		PlayCRTGlows(ChannelGlowNames, EBoarCRTSignal::Focus);
		if (UBoarCRTImage* Arrow = ResolveLobbyWidget<UBoarCRTImage>(WidgetTree, Direction < 0 ? PreviousArrowGlowName : NextArrowGlowName))
			Arrow->PlaySignalGlow(EBoarCRTSignal::Focus);
	}

	if (bUseCarousel)
	{
		if (!bStepped)
			return;

		// 表示の入れ替えはジオラマが見えなくなった時点で1回だけ行う。連打で途中の選択が確定しても、
		// ここで中央カードやHeaderを更新しないことで、半透明の途中に別のステージが一瞬映ることを防ぐ。
		DioramaSwitch.BeginFadeOut();
		UpdatePreviewTurntables();

		if (StartStageButton)
			StartStageButton->SetIsEnabled(false);

		return;
	}

	if (bStepped)
	{
		SelectStage(Presenter->GetSelectedIndex());
		FocusSelection();
	}
}

void UBoarLobbyWidget::PreviousStage() { StepStage(-1); }
void UBoarLobbyWidget::NextStage() { StepStage(1); }

void UBoarLobbyWidget::FocusSelection()
{
	const int32 SelectedStageIndex = Presenter ? Presenter->GetSelectedIndex() : INDEX_NONE;
	if (StageEntries.IsValidIndex(SelectedStageIndex) && StageEntries[SelectedStageIndex]) StageEntries[
		SelectedStageIndex]->FocusEntry();
	else if (StartStageButton && StartStageButton->GetIsEnabled())
		StartStageButton->SetKeyboardFocus();
	else if (CancelButton)
		CancelButton->SetKeyboardFocus();
}

void UBoarLobbyWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	if (bUseCarousel && Presenter && DioramaSwitch.IsActive())
		AnimateDioramaSwitch(DeltaTime);

	if (IsVisible())
		UpdateActionHighlight();
	// 表示の次のTickでフォーカスを設定し、生成直後のWidgetへの設定を避けます。
	if (bInitialFocusPending && IsVisible())
	{
		bInitialFocusPending = false;
		FocusSelection();
	}
}

FReply UBoarLobbyWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// 押しっぱなしによる連続移動は抑え、対応キーは子Widgetへ伝播させずここで消費します。
	if (PreviousStageKeys.Contains(Event.GetKey()))
	{
		if (!Event.IsRepeat())
			PreviousStage();

		return FReply::Handled();
	}

	if (NextStageKeys.Contains(Event.GetKey()))
	{
		if (!Event.IsRepeat())
			NextStage();

		return FReply::Handled();
	}

	// 決定・戻るは全画面共通の割り当て（BoarUIInput）です。決定はゲームパッドの○だけをここで扱い、
	// Enter・Spaceはフォーカス中のボタン（左右の矢印など）をそのまま押すSlate標準の動作に任せます。
	if (BoarUIInput::IsGamepadConfirm(Event.GetKey()))
	{
		// 戻るボタンにフォーカスがあれば戻る、それ以外は開始します。
		if (!Event.IsRepeat())
		{
			if (CancelButton && CancelButton->HasAnyUserFocus())
				HandleCancelClicked();
			else if (StartStageButton && StartStageButton->GetIsEnabled())
				HandleStartStageClicked();
		}

		return FReply::Handled();
	}

	if (BoarUIInput::IsBack(Event.GetKey()))
	{
		if (!Event.IsRepeat())
			HandleCancelClicked();

		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UBoarLobbyWidget::ShowTravelError(const FText& Message)
{
	if (StageStatus)
		StageStatus->SetText(Message);
	// 遷移エラーはCLEAR表示より優先して見せます。
	RefreshStatusBadge(false);
}

// クリア済みならCLEAR表示、それ以外（未クリア・LOCKED・エラー文）は状態テキストを同じ位置に出します。
void UBoarLobbyWidget::RefreshStatusBadge(bool bCleared)
{
	UWidget* Badge = ResolveLobbyWidget<UWidget>(WidgetTree, ClearBadgeWidgetName);
	if (!Badge)
		return;

	Badge->SetVisibility(bCleared ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	if (StageStatus)
		StageStatus->SetVisibility(bCleared ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

// フォーカス中の開始／戻るボタンの枠を選択テクスチャにします。ホバーし始めたボタンへはフォーカスも移します。
void UBoarLobbyWidget::UpdateActionHighlight()
{
	if (!ButtonSelectedTexture || !ButtonNormalTexture)
		return;

	UButton* Buttons[2] = {StartStageButton, CancelButton};
	bool* Hovered[2] = {&bStartHovered, &bCancelHovered};
	int32 Active = INDEX_NONE;

	for (int32 I = 0; I < 2; ++I)
	{
		if (!Buttons[I])
			continue;

		const bool bHover = Buttons[I]->IsHovered();
		if (bHover && !*Hovered[I] && Buttons[I]->GetIsEnabled())
			Buttons[I]->SetKeyboardFocus();
		*Hovered[I] = bHover;
		if (Buttons[I]->HasAnyUserFocus())
			Active = I;
	}

	if (Active == HighlightedAction)
		return;

	HighlightedAction = Active;
	UImage* Frames[2] = {ResolveLobbyWidget<UImage>(WidgetTree, StartButtonFrameImageName),
		ResolveLobbyWidget<UImage>(WidgetTree, CancelButtonFrameImageName)};
	for (int32 I = 0; I < 2; ++I)
		if (Frames[I])
			Frames[I]->SetBrushFromTexture(I == Active ? ButtonSelectedTexture.Get() : ButtonNormalTexture.Get(), false);
}

void UBoarLobbyWidget::RefreshCarousel()
{
	// 中央と左右のカードに必要なミニチュアだけを残し、範囲外のActorとMaterialを解放します。
	for (auto It = PreviewActors.CreateIterator(); It; ++It)
	{
		if (!Presenter->IsPreviewVisible(It.Key()))
		{
			if (IsValid(It.Value()))
				It.Value()->Destroy();

			PreviewBrushes.Remove(It.Key());
			It.RemoveCurrent();
		}
	}

	const TCHAR* Names[] = {TEXT("Previous"), TEXT("Current"), TEXT("Next")};

	for (int32 I = 0; I < 3; ++I)
	{
		const FString Prefix = FString(TEXT("Carousel")) + Names[I];
		auto* Card = WidgetTree->FindWidget(FName(*Prefix));
		const auto Stage = Presenter->GetCarouselStage(I - 1);

		if (!Card)
			continue;

		Card->SetVisibility(Stage.bValid ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		Card->SetRenderTranslation(FVector2D::ZeroVector);
		Card->SetRenderScale(FVector2D(I == 1 ? 1.f : CarouselSideCardScale));
		Card->SetRenderOpacity(I == 1 ? 1.f : I == 0 ? PreviousCardOpacity : NextCardOpacity);
		const bool bUnlocked = Stage.bUnlocked;

		if (auto* Label = ResolveLobbyWidget<UTextBlock>(WidgetTree, FName(*(Prefix + TEXT("Label")))))
			Label->SetText(!Stage.bValid
					? FText::GetEmpty()
					: !bUnlocked
					? FText::FromString(TEXT("???"))
					: I == 2
					? FText::FromName(Stage.StageId)
					: Stage.DisplayName);

		if (auto* Badge = ResolveLobbyWidget<UTextBlock>(WidgetTree, FName(*(Prefix + TEXT("Badge")))))
			Badge->SetText(Stage.Badge);

		if (auto* Lock = WidgetTree->FindWidget(FName(*(Prefix + TEXT("Lock"))))) Lock->SetVisibility(
			Stage.bValid && !bUnlocked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		UTexture2D* Thumbnail = Stage.Thumbnail.LoadSynchronous();
		UMaterialInstanceDynamic* Diorama = Stage.bValid ? GetDioramaBrush(Stage) : nullptr;
		if (Diorama) Diorama->SetScalarParameterValue(
			TEXT("Saturation"), !bUnlocked || I == 2 ? DimmedCardSaturation : I == 0 ? PreviousCardSaturation : 1.f);
		if (auto* Preview = ResolveLobbyWidget<UImage>(WidgetTree, FName(*(Prefix + TEXT("Image")))))
		{
			if (Diorama)
				Preview->SetBrushFromMaterial(Diorama);
			else
				Preview->SetBrushFromTexture(Thumbnail, false);

			Preview->SetVisibility(Diorama || Thumbnail
					? ESlateVisibility::HitTestInvisible
					: ESlateVisibility::Collapsed);
			// 次のカードとロック中のカードは輪郭を残しつつ、明るい細部を抑えて表示します。
			Preview->SetColorAndOpacity(!bUnlocked || I == 2
					? DimmedCardTint
					: I == 0
					? PreviousCardTint
					: FLinearColor::White);
		}

		if (auto* Empty = WidgetTree->FindWidget(FName(*(Prefix + TEXT("Empty"))))) Empty->SetVisibility(
			Stage.bValid && !Thumbnail && !Diorama ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	const auto Selected = Presenter->GetSelectedStage();

	if (auto* Number = ResolveLobbyWidget<UTextBlock>(WidgetTree, TEXT("Text_StageNumber"))) Number->SetText(
		Selected.bValid ? FText::FromName(Selected.StageId) : FText::GetEmpty());
	if (!Selected.bUnlocked)
	{
		// ロック中の中央カードは閲覧できますが、詳細名・説明・進捗は伏せます。
		if (StageNameText)
			StageNameText->SetText(FText::FromString(TEXT("???")));

		if (StageDescriptionText)
			StageDescriptionText->SetText(FText::GetEmpty());

		if (TargetCaptureCountText)
			TargetCaptureCountText->SetText(FText::FromString(TEXT("—")));

		if (StageProgress)
			StageProgress->SetText(FText::GetEmpty());

		if (StageStatus)
			StageStatus->SetText(FText::FromString(TEXT("LOCKED")));
	}

	// 上の処理は中央カードを通常表示へ戻すため、切り替えの途中（進捗通知による再描画など）なら途中の見え方を掛け直す。
	if (DioramaSwitch.IsActive())
		ApplyDioramaSwitchLook();

	UpdatePreviewTurntables();
}

UMaterialInstanceDynamic* UBoarLobbyWidget::GetDioramaBrush(const FBoarStageSelectViewData& Stage)
{
	if (!Stage.bValid || Stage.PreviewActorClass.IsNull() || !PreviewMaterial || !GetWorld())
		return nullptr;
	// 再描画のたびにActorやRenderTargetを作り直さないよう、StageId単位で再利用します。
	if (auto* Existing = PreviewBrushes.Find(Stage.StageId))
		return Existing->Get();

	UClass* Class = Stage.PreviewActorClass.LoadSynchronous();
	if (!Class)
		return nullptr;
	// ミニチュア撮影用の一時Actorを画面外に生成します。閉じる際はReleasePreviewsで破棄します。
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Actor = GetWorld()->SpawnActor<ABoarStagePreviewActor>(Class, PreviewActorSpawnLocation, FRotator::ZeroRotator,
		Params);
	if (!Actor)
		return nullptr;

	UTextureRenderTarget2D* Target = Actor->CreatePreview();
	if (!Target)
	{
		Actor->Destroy();
		return nullptr;
	}

	auto* Brush = UMaterialInstanceDynamic::Create(PreviewMaterial, this);
	Brush->SetTextureParameterValue(TEXT("PreviewTexture"), Target);
	PreviewActors.Add(Stage.StageId, Actor);
	PreviewBrushes.Add(Stage.StageId, Brush);
	return Brush;
}

void UBoarLobbyWidget::ReleasePreviews()
{
	for (auto& Pair : PreviewActors)
		if (IsValid(Pair.Value))
			Pair.Value->Destroy();

	PreviewActors.Empty();
	PreviewBrushes.Empty();
}

void UBoarLobbyWidget::AnimateDioramaSwitch(float DeltaTime)
{
	switch (DioramaSwitch.Advance(DeltaTime, DioramaFadeOutDuration, DioramaFadeInDuration))
	{
	case EStageDioramaSwitchEvent::Swap:
		// 見えなくなった瞬間に選択を確定し、ジオラマ・Header・Mission Dataを同時に次のステージへ揃える。
		// 隣のジオラマは表示範囲として生成済みなので、ここでActorの生成や撮影の準備待ちは起きない。
		Presenter->CommitPendingSelection();
		RefreshSelectedStage();
		FocusSelection();
		break;

	case EStageDioramaSwitchEvent::Finished:
		UpdatePreviewTurntables();
		break;

	default:
		break;
	}

	ApplyDioramaSwitchLook();
}

void UBoarLobbyWidget::ApplyDioramaSwitchLook()
{
	UWidget* Card = WidgetTree ? WidgetTree->FindWidget(TEXT("CarouselCurrent")) : nullptr;
	if (!Card)
		return;

	// 始めと終わりをなめらかにし、入れ替えの瞬間（見え方0）を最小の大きさ・完全な透明にする。
	const float Visible = FMath::SmoothStep(0.f, 1.f, DioramaSwitch.GetVisibility());
	Card->SetRenderOpacity(Visible);
	Card->SetRenderScale(FVector2D(FMath::Lerp(DioramaSwitchScale, 1.f, Visible)));
}

void UBoarLobbyWidget::UpdatePreviewTurntables()
{
	// 回すのは中央に表示しているステージだけ。隣のカード用は撮影済みの画像を保ったまま止め、追加の撮影負荷を出さない。
	const FName ShownStageId = Presenter && !DioramaSwitch.IsActive() ? Presenter->GetSelectedStage().StageId : NAME_None;
	for (const auto& Pair : PreviewActors)
		if (IsValid(Pair.Value))
			Pair.Value->SetTurntableActive(!ShownStageId.IsNone() && Pair.Key == ShownStageId);
}
