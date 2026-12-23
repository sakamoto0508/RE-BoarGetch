#include "Tutorial/BoarTutorialPresenterComponent.h"

#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Capture/CapturePresentationComponent.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "EnhancedInputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationComponent.h"
#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"
#include "Stage/StageConfig.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Common/BoarUILayers.h"
#include "UI/Tutorial/BoarTutorialWidget.h"

UBoarTutorialPresenterComponent::UBoarTutorialPresenterComponent()
{
	// 表示待ち・表示中の間だけCore Tickerで見直す。Componentの毎フレームTickは使わない。
	PrimaryComponentTick.bCanEverTick = false;
}

ABoarPlayerController* UBoarTutorialPresenterComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

UBoarTutorialComponent* UBoarTutorialPresenterComponent::GetTutorial() const
{
	const ABoarPlayerController* PC = GetController();
	return PC ? PC->Tutorial.Get() : nullptr;
}

UBoarUIFlowComponent* UBoarTutorialPresenterComponent::GetUIFlow() const
{
	const ABoarPlayerController* PC = GetController();
	return PC ? PC->GetUIFlow() : nullptr;
}

void UBoarTutorialPresenterComponent::BeginPlay()
{
	Super::BeginPlay();

	// 表示は画面を持つローカルプレイヤーだけ。
	ABoarPlayerController* PC = GetController();
	if (!PC || !PC->IsLocalController())
		return;

	CreateConfirmInput();

	if (UBoarTutorialComponent* Tutorial = GetTutorial())
	{
		// RetryでLevelを読み直してもControllerごと作り直されるが、念のため二重に購読しない。
		Tutorial->OnPresentationRequested.RemoveAll(this);
		Tutorial->OnPresentationEnded.RemoveAll(this);
		Tutorial->OnPresentationRequested.AddUObject(this, &UBoarTutorialPresenterComponent::HandlePresentationRequested);
		Tutorial->OnPresentationEnded.AddUObject(this, &UBoarTutorialPresenterComponent::HandlePresentationEnded);
		Tutorial->CanPresent.BindUObject(this, &UBoarTutorialPresenterComponent::CanPresent);
		// 表示側より後に作られたComponent（Stage別の接続役）や演出中の要求は、受付時に出せず表示待ちへ残る。
		// その時点で見直しを始めないと、Menuの開閉などの別の通知が来るまで表示されない。
		Tutorial->OnRequestQueued.RemoveAll(this);
		Tutorial->OnRequestQueued.AddUObject(this, &UBoarTutorialPresenterComponent::UpdateTicker);
	}

	PC->OnInputDeviceChanged.Remove(DeviceChangedHandle);
	DeviceChangedHandle = PC->OnInputDeviceChanged.AddUObject(this, &UBoarTutorialPresenterComponent::HandleInputDeviceChanged);

	// 購読前に受け付けた要求があれば、表示できる状態になり次第出す。
	UpdateTicker();
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->PresentNext();
}

void UBoarTutorialPresenterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shutdown();
	Super::EndPlay(EndPlayReason);
}

void UBoarTutorialPresenterComponent::Shutdown()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();

	// 表示中なら中断として返す。Level遷移なのでフェードせずに外す。
	if (ActiveHandle != 0)
	{
		RememberSeenActive();
		const int32 Handle = ActiveHandle;
		ClearActive(true);
		if (Tutorial && Tutorial->GetActivePresentationHandle() == Handle)
			Tutorial->NotifyPresentationInterrupted(Handle, false);
	}

	// 十分に見せた説明は、最後まで表示する前に移動しても確認済みにする（次に来たときに繰り返さない）。自動表示OFFなら追加しない。
	UBoarGameInstance* Instance = GetWorld() ? GetWorld()->GetGameInstance<UBoarGameInstance>() : nullptr;
	if (Instance && Instance->IsAutoTutorialEnabled())
		for (const FName SeenId : SeenTutorialIds)
			if (!Instance->IsTutorialAcknowledged(SeenId))
			{
				UE_LOG(LogREBoarGetch, Log, TEXT("[Tutorial] %s は表示の途中で移動しましたが、確認済みにします。"), *SeenId.ToString());
				Instance->SaveTutorialAcknowledged(SeenId);
			}
	SeenTutorialIds.Reset();

	if (Tutorial)
	{
		Tutorial->OnPresentationRequested.RemoveAll(this);
		Tutorial->OnPresentationEnded.RemoveAll(this);
		Tutorial->OnRequestQueued.RemoveAll(this);
		if (Tutorial->CanPresent.IsBoundToObject(this))
			Tutorial->CanPresent.Unbind();
	}

	if (ABoarPlayerController* PC = GetController())
		PC->OnInputDeviceChanged.Remove(DeviceChangedHandle);
	DeviceChangedHandle.Reset();

	if (TickerHandle.IsValid())
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	TickerHandle.Reset();

	UnbindConfirmInput();
	FocusTargets.Reset();
	HideNotice(true);
}

bool UBoarTutorialPresenterComponent::PresentNotice(const FText& Header, const FText& Message, float Seconds, USoundBase* Sound)
{
	UBoarTutorialWidget* NewWidget = CreatePresentationWidget();
	if (!NewWidget || Message.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] %s: 達成通知のWidgetを生成できないため通知を表示しません。"), *GetNameSafe(GetOwner()));
		return false;
	}

	// 前の通知は演出を省いて置き換える（同じ位置に2枚重ねない）。
	HideNotice(true);
	NoticeWidget = NewWidget;

	FBoarTutorialWidgetContent Content;
	Content.Definition.Presentation = EBoarTutorialPresentation::Communication;
	Content.Definition.Completion = EBoarTutorialCompletion::Timed;
	Content.Definition.Message = Message;
	Content.HeaderOverride = Header;
	Content.bSuccessAccent = true;

	// 停止・入力の取得はしない（UIFlowを通さない）。説明より手前に重ねて、表示中の説明を隠さないよう上の層へ置く。
	if (!bCreateWidgetWithoutViewport)
		NewWidget->AddToViewport(BoarUILayer::Tutorial + 1);
	NewWidget->ShowPresentation(Content);

	if (Sound)
		UGameplayStatics::PlaySound2D(this, Sound);
	else if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
		if (auto* Audio = GI->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayUISound(this, EBoarUISound::Confirm);

	// 実時間で下げる（施設のMenuなどで時間が止まっても、通知だけが残り続けないようにする）。
	constexpr float MinNoticeSeconds = 0.5f;
	const TWeakObjectPtr<UBoarTutorialPresenterComponent> Self(this);
	NoticeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float)
	{
		if (Self.IsValid())
		{
			Self->NoticeTickerHandle.Reset();
			Self->HideNotice(false);
		}
		return false;
	}), FMath::Max(MinNoticeSeconds, Seconds));
	return true;
}

void UBoarTutorialPresenterComponent::HideNotice(bool bImmediate)
{
	if (NoticeTickerHandle.IsValid())
		FTSTicker::GetCoreTicker().RemoveTicker(NoticeTickerHandle);
	NoticeTickerHandle.Reset();

	UBoarTutorialWidget* Old = NoticeWidget;
	NoticeWidget = nullptr;
	if (!IsValid(Old))
		return;

	if (bImmediate)
		Old->RemoveFromParent();
	else
		Old->HidePresentation(EBoarTutorialHideStyle::Success);
}

bool UBoarTutorialPresenterComponent::PausesGameplay(const FBoarTutorialDefinition& Definition)
{
	return Definition.bPausesGameplay && Definition.Presentation != EBoarTutorialPresentation::MenuFocus;
}

bool UBoarTutorialPresenterComponent::IsConfirmable(const FBoarTutorialDefinition& Definition)
{
	// 閉じる入力は停止型の確認型だけ。非停止型は左クリック（ガジェット）・○（Interact）などGameplayの入力を奪わないよう、
	// 閉じる入力を割り当てず、時間経過・実践成功で閉じる。Menu強調は対象の操作（決定）を優先する。
	return PausesGameplay(Definition) && Definition.Completion == EBoarTutorialCompletion::Confirm;
}

bool UBoarTutorialPresenterComponent::CompletesOnPauseMenu(const FBoarTutorialDefinition& Definition)
{
	return PausesGameplay(Definition) && Definition.Completion == EBoarTutorialCompletion::Practice
		&& Definition.AfterConfirm == EBoarTutorialConfirmAction::OpenPauseMenu;
}

bool UBoarTutorialPresenterComponent::EmbedsInputLabel(const FBoarTutorialDefinition& Definition)
{
	return Definition.InputAction && Definition.Message.ToString().Contains(TEXT("{Input}"));
}

float UBoarTutorialPresenterComponent::GetReadingSeconds(const FText& Message) const
{
	// 空白・改行を除いた文字数から、読み切れる時間を見積もる（固定値にせず、Editorで調整できる係数を使う）。
	int32 Characters = 0;
	for (const TCHAR Character : Message.ToString())
		if (!FChar::IsWhitespace(Character))
			++Characters;

	const float Seconds = ReadingBaseSeconds + Characters * ReadingSecondsPerCharacter;
	return FMath::Clamp(Seconds, ReadingMinSeconds, FMath::Max(ReadingMinSeconds, ReadingMaxSeconds));
}

float UBoarTutorialPresenterComponent::GetAutoCloseSeconds(const FBoarTutorialDefinition& Definition) const
{
	switch (Definition.Completion)
	{
	case EBoarTutorialCompletion::Timed:
		return Definition.DisplayDuration > 0.f ? Definition.DisplayDuration : GetReadingSeconds(Definition.Message);
	case EBoarTutorialCompletion::Practice:
		// 実践型は成功するまで出し続ける。時間を設定した場合だけ、完了にせず下げる。
		return Definition.DisplayDuration;
	case EBoarTutorialCompletion::Confirm:
	default:
		// 閉じる入力の無い非停止型の確認型は、読み切れる時間を表示して閉じる（Data Validationで警告）。
		return IsConfirmable(Definition) || Definition.Presentation == EBoarTutorialPresentation::MenuFocus
			? 0.f : GetReadingSeconds(Definition.Message);
	}
}


bool UBoarTutorialPresenterComponent::IsGameplayPresentable() const
{
	const ABoarPlayerController* PC = GetController();
	const UWorld* World = GetWorld();
	if (!PC || !World || !PC->GetPawn())
		return false;

	// Stage終了・Result・到着演出・初期化失敗（Stage側の入力停止）や、Menu・停止中には出さない。
	const UBoarUIFlowComponent* Flow = GetUIFlow();
	if (PC->IsGameplayInputBlocked() || (Flow && Flow->HasOpenMenu()) || UGameplayStatics::IsGamePaused(this))
		return false;

	// 演出のCamera・HitStop・転送を説明で崩さない。終わるまで要求は表示待ちに残す。
	if ((PC->StageIntroductionPresentation && PC->StageIntroductionPresentation->IsPresentationActive())
		|| (PC->LobbyArrivalPresentation && PC->LobbyArrivalPresentation->IsPresentationActive())
		|| (PC->StageClearPresentation && PC->StageClearPresentation->IsPresentationActive())
		|| (PC->GameOverPresentation && PC->GameOverPresentation->IsPresentationActive())
		|| (PC->CapturePresentation && (PC->CapturePresentation->HasPendingCaptures() || PC->CapturePresentation->IsFocusCameraActive())))
		return false;

	// Stageでは操作できる間（Playing）だけ。開始前・終了確定後は出さない。
	const ABoarGameMode* Mode = World->GetAuthGameMode<ABoarGameMode>();
	return !Mode || Mode->CanAdvanceStage();
}

bool UBoarTutorialPresenterComponent::CanPresent(const FBoarTutorialDefinition& Definition) const
{
	const ABoarPlayerController* PC = GetController();
	if (!PC || !PC->IsLocalController() || PC->IsLevelTransitionRequested() || !WidgetClass)
		return false;

	// Menu強調は対象のMenuが開いている間だけ（Pause中でもよい）。それ以外はGameplay向けの説明。
	if (Definition.Presentation == EBoarTutorialPresentation::MenuFocus)
		return FindFocusTarget(Definition.FocusTargetId) != nullptr;

	// Pause入力で閉じる説明は、押す入力を今のデバイスで表示できるときだけ（割り当てが無いと閉じる手段が分からず止まったままになる）。
	if (CompletesOnPauseMenu(Definition) && ResolveInputLabel(Definition.InputAction, PC->WasLastInputGamepad()).IsEmpty())
		return false;

	return IsGameplayPresentable();
}

bool UBoarTutorialPresenterComponent::CanContinue(const FBoarTutorialDefinition& Definition) const
{
	const ABoarPlayerController* PC = GetController();
	if (!PC || PC->IsLevelTransitionRequested())
		return false;

	if (Definition.Presentation == EBoarTutorialPresentation::MenuFocus)
		return FindFocusTarget(Definition.FocusTargetId) != nullptr;

	// 停止型はWorldを止めているので、演出・Menuが割り込む経路は無い（Pauseへの引継ぎは閉じる処理として扱う）。
	// Stage終了・Level遷移はTutorialComponent側から中断される。
	if (PausesGameplay(Definition))
		return true;

	return IsGameplayPresentable();
}

void UBoarTutorialPresenterComponent::RegisterFocusTarget(FName TargetId, UWidget* Target)
{
	if (TargetId.IsNone() || !Target)
		return;

	FocusTargets.Add(TargetId, Target);

	// 対象のMenuを開くまで待っていたMenu強調を、開いた時点で出す。
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (ActiveHandle == 0 && Tutorial && Tutorial->HasQueuedRequests())
		Tutorial->PresentNext();
}

void UBoarTutorialPresenterComponent::UnregisterFocusTarget(FName TargetId, UWidget* Target)
{
	const TWeakObjectPtr<UWidget>* Registered = FocusTargets.Find(TargetId);
	if (!Registered || (Target && Registered->Get() != Target && Registered->IsValid()))
		return;

	FocusTargets.Remove(TargetId);

	// 指していた対象が消えたら、確認済みにせず表示待ちへ戻す（次にMenuを開いたときに再表示）。
	if (ActiveHandle != 0 && !bClosing && ActiveDefinition.Presentation == EBoarTutorialPresentation::MenuFocus
		&& ActiveDefinition.FocusTargetId == TargetId)
		AbortActive(true);
}

UWidget* UBoarTutorialPresenterComponent::FindFocusTarget(FName TargetId) const
{
	const TWeakObjectPtr<UWidget>* Registered = TargetId.IsNone() ? nullptr : FocusTargets.Find(TargetId);
	UWidget* Target = Registered ? Registered->Get() : nullptr;
	return UBoarTutorialWidget::IsWidgetDisplayed(Target, !bCreateWidgetWithoutViewport) ? Target : nullptr;
}

void UBoarTutorialPresenterComponent::HandleMenuStateChanged()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (ActiveHandle != 0)
	{
		// 非停止型の説明の上にPauseなどが開いたら、確認済みにせず表示待ちへ戻す（閉じた後に再表示）。
		if (!bClosing && !CanContinue(ActiveDefinition))
			AbortActive(true);
		return;
	}

	if (Tutorial && Tutorial->HasQueuedRequests())
		Tutorial->PresentNext();
}

void UBoarTutorialPresenterComponent::HandleGameplayStateChanged()
{
	// 判断はMenuの開閉と同じ（表示中は続けられるか、表示待ちは出せるか）。
	HandleMenuStateChanged();
}

bool UBoarTutorialPresenterComponent::HandlePauseInput()
{
	if (ActiveHandle == 0 || !CompletesOnPauseMenu(ActiveDefinition))
		return false;

	// 表示直後の押下（読む前の連打）と終了処理中の押下は受け付けないが、通常のPause処理へも流さない（停止型はPauseを重ねない）。
	if (bClosing || ShownElapsed < ConfirmAcceptDelay)
		return true;

	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
		if (auto* Audio = GI->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayUISound(this, EBoarUISound::Confirm);

	// 通常Pauseの停止理由を先に取得してからPause Menuを開く。開けたら完了処理（HandlePauseMenuOpened）で説明の停止理由を外す。
	UBoarUIFlowComponent* Flow = GetUIFlow();
	if (Flow && Flow->OpenPauseMenuFromTutorial(false))
	{
		HandlePauseMenuOpened();
		return true;
	}

	// Pause Menuを開けない（Widget未設定・Stage終了間際など）なら、完了にせず閉じてGameplayへ戻す。説明で永久に止めない。
	UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] %s: Pause Menuを開けなかったため、%s を完了にせず閉じてGameplayへ戻します。"),
		*GetNameSafe(GetOwner()), *ActiveDefinition.TutorialId.ToString());
	AbortActive(false);
	return true;
}

void UBoarTutorialPresenterComponent::HandlePauseMenuOpened()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (!Tutorial)
		return;

	// 表示中・表示待ちの「Pauseを開こう」を集めてから完了にする（完了の通知の中で表示待ちが入れ替わるため）。
	TArray<FName> Completed;
	if (ActiveHandle != 0 && !bClosing && CompletesOnPauseMenu(ActiveDefinition))
		Completed.Add(ActiveDefinition.TutorialId);
	for (const FName Id : Tutorial->GetQueuedTutorialIds())
		if (const FBoarTutorialDefinition* Definition = Tutorial->FindTutorialDefinition(Id); Definition && CompletesOnPauseMenu(*Definition))
			Completed.AddUnique(Id);

	for (const FName Id : Completed)
	{
		if (ActiveHandle != 0 && ActiveDefinition.TutorialId == Id)
			bClosing = true;

		// 表示中なら実践成功として閉じ（停止理由はPause Menuが持っているのでGameplayは再開しない）、続けて装備の強調などを出す。
		Tutorial->ReportPracticeCompleted(Id);
	}
}

UBoarTutorialWidget* UBoarTutorialPresenterComponent::CreatePresentationWidget()
{
	ABoarPlayerController* PC = GetController();
	if (!PC || !WidgetClass)
		return nullptr;

	if (bCreateWidgetWithoutViewport)
	{
		auto* TestWidget = NewObject<UBoarTutorialWidget>(this, WidgetClass);
		TestWidget->SetFocusRequiresViewport(false);
		return TestWidget;
	}

	return CreateWidget<UBoarTutorialWidget>(PC, WidgetClass);
}

void UBoarTutorialPresenterComponent::HandlePresentationRequested(const FBoarTutorialDefinition& Definition, int32 PresentationHandle)
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (!Tutorial)
		return;

	// 主要な説明は同時に1件だけ（TutorialComponentも1件ずつ渡すが、表示側の後始末中に届いた場合の保護）。
	if (ActiveHandle != 0)
	{
		Tutorial->NotifyPresentationInterrupted(PresentationHandle, true);
		return;
	}

	const ABoarPlayerController* OwnerPC = GetController();
	ActiveDefinition = Definition;
	ActiveRawMessage = Definition.Message;
	ActiveDefinition.Message = FormatMessage(Definition.Message,
		ResolveInputLabel(Definition.InputAction, OwnerPC && OwnerPC->WasLastInputGamepad()));
	ActiveHandle = PresentationHandle;
	bClosing = false;
	ShownElapsed = 0.f;

	UBoarTutorialWidget* NewWidget = CreatePresentationWidget();
	if (!NewWidget)
	{
		// 表示できない説明を確認済みにはしない。同じ原因で出し直し続けないよう表示待ちにも戻さない。
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] %s: 説明のWidgetを生成できないため %s を表示しません（確認済みにはしません）。"),
			*GetNameSafe(GetOwner()), *Definition.TutorialId.ToString());
		AbortActive(false);
		return;
	}

	UWidget* FocusTarget = nullptr;
	if (Definition.Presentation == EBoarTutorialPresentation::MenuFocus)
	{
		FocusTarget = FindFocusTarget(Definition.FocusTargetId);
		if (!FocusTarget)
		{
			AbortActive(true);
			return;
		}
	}

	const bool bPause = PausesGameplay(Definition);
	const bool bConfirmable = IsConfirmable(Definition);
	UInputMappingContext* ConfirmContext = bConfirmable ? ConfirmMappingContext.Get() : nullptr;
	BindConfirmInput();

	// 停止の取得・入力の切替はUIFlowが行う。取得できなければ、途中まで用意したものを戻して後で出し直す。
	Widget = NewWidget;
	UBoarUIFlowComponent* Flow = GetUIFlow();
	if (!Flow || !Flow->BeginTutorialPresentation(NewWidget, bPause, ConfirmContext))
	{
		AbortActive(true);
		return;
	}

	if (!bCreateWidgetWithoutViewport)
		NewWidget->AddToViewport(Definition.Presentation == EBoarTutorialPresentation::MenuFocus ? BoarUILayer::TutorialFocus : BoarUILayer::Tutorial);
	NewWidget->OnConfirmClicked.AddUObject(this, &UBoarTutorialPresenterComponent::ConfirmActive);

	const ABoarPlayerController* PC = GetController();
	const bool bGamepad = PC && PC->WasLastInputGamepad();
	FBoarTutorialWidgetContent Content;
	Content.Definition = ActiveDefinition;
	// 本文に入力表記を埋め込んだ説明では、同じ表記をチップでも出さない。
	Content.InputLabel = EmbedsInputLabel(Definition) ? FText::GetEmpty() : ResolveInputLabel(Definition.InputAction, bGamepad);
	if (bConfirmable)
		Content.ConfirmLabel = ResolveConfirmLabel(bGamepad, Content.bConfirmWithMouse);
	Content.bConfirmable = bConfirmable;
	Content.bDimBackground = bPause;
	Content.FocusTarget = FocusTarget;
	// 入手の知らせなどは、見出し・アイコンを定義の内容へ差し替える（空ならWBPの LAB SUPPORT と通信アイコン）。
	if (Definition.Presentation == EBoarTutorialPresentation::Communication)
	{
		Content.HeaderOverride = Definition.Header;
		Content.bSuccessAccent = Definition.bAccentHeader;
		Content.HeaderIcon = Definition.HeaderIcon.LoadSynchronous();
	}
	NewWidget->ShowPresentation(Content);
	UE_LOG(LogREBoarGetch, Log, TEXT("[Tutorial] %s を表示しました。"), *Definition.TutorialId.ToString());

	// 研究所からの通信だけ、受信の合図に短い通信SEを鳴らす（Pause中も鳴るUI音として再生）。
	if (Definition.Presentation == EBoarTutorialPresentation::Communication)
	{
		if (CommunicationSound)
			UGameplayStatics::PlaySound2D(this, CommunicationSound);
		else if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
			if (auto* Audio = GI->GetSubsystem<UBoarAudioManagerSubsystem>())
				Audio->PlayUISound(this, EBoarUISound::Open);
	}

	UpdateTicker();
}

void UBoarTutorialPresenterComponent::RememberSeenActive()
{
	if (ActiveHandle == 0 || ShownElapsed < LeaveAcknowledgeSeconds
		|| ActiveDefinition.Completion == EBoarTutorialCompletion::Practice || GetAutoCloseSeconds(ActiveDefinition) <= 0.f)
		return;

	// 開発時の表示確認はCatalogに無いので保存しない。
	const UBoarTutorialComponent* Tutorial = GetTutorial();
	if (Tutorial && Tutorial->FindTutorialDefinition(ActiveDefinition.TutorialId))
		SeenTutorialIds.Add(ActiveDefinition.TutorialId);
}

void UBoarTutorialPresenterComponent::AbortActive(bool bRequeue)
{
	const int32 Handle = ActiveHandle;
	if (Handle == 0)
		return;

	RememberSeenActive();

	// 先に表示側を片付ける（停止理由・確認入力を戻す）。中断の通知の中から次の表示が始まっても、それを片付けない。
	ClearActive(true);
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->NotifyPresentationInterrupted(Handle, bRequeue);
}

void UBoarTutorialPresenterComponent::ClearActive(bool bImmediate, EBoarTutorialHideStyle Style)
{
	UBoarTutorialWidget* Old = Widget;
	Widget = nullptr;
	ActiveHandle = 0;
	ActiveDefinition = FBoarTutorialDefinition();
	ActiveRawMessage = FText::GetEmpty();
	bClosing = false;
	ShownElapsed = 0.f;

	if (Old)
	{
		Old->OnConfirmClicked.RemoveAll(this);
		if (UBoarUIFlowComponent* Flow = GetUIFlow())
			Flow->EndTutorialPresentation(Old);

		// 停止理由・確認入力は上で戻し終えている。終了演出はWidgetが自分で再生して自分で外れる（演出の完了を待たない）。
		if (bImmediate || bCreateWidgetWithoutViewport)
			Old->RemoveFromParent();
		else
			Old->HidePresentation(Style);
	}

	UpdateTicker();
}

void UBoarTutorialPresenterComponent::HandlePresentationEnded(FName TutorialId, int32 PresentationHandle, EBoarTutorialEndReason Reason)
{
	// 古い表示の終了通知で、今の表示を閉じない。
	if (PresentationHandle == 0 || PresentationHandle != ActiveHandle)
		return;

	// TutorialComponentが先に終わる順でも、見せた説明を失わない（保存はShutdownで行う）。
	if (Reason == EBoarTutorialEndReason::LevelEnding)
		RememberSeenActive();

	// 正常終了は信号の切断、実践成功は成功の発光、OFF・中断・Stage終了は短いフェードで下げる。
	EBoarTutorialHideStyle Style = EBoarTutorialHideStyle::Abort;
	if (Reason == EBoarTutorialEndReason::Finished)
		Style = EBoarTutorialHideStyle::Normal;
	else if (Reason == EBoarTutorialEndReason::PracticeCompleted)
		Style = EBoarTutorialHideStyle::Success;
	ClearActive(Reason == EBoarTutorialEndReason::LevelEnding, Style);
}

void UBoarTutorialPresenterComponent::ConfirmActive()
{
	// 連打・押しっぱなし・ButtonとEnhanced Inputの重複を、表示1回につき1回の終了にまとめる。
	if (ActiveHandle == 0 || bClosing || !IsConfirmable(ActiveDefinition) || ShownElapsed < ConfirmAcceptDelay)
		return;

	if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
		if (auto* Audio = GI->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayUISound(this, EBoarUISound::Confirm);

	// 文言が指す画面（Pause・装備画面）へ、停止を途切れさせずに引き継ぐ。開けなければ通常どおり閉じてGameplayへ戻る。
	if (ActiveDefinition.AfterConfirm != EBoarTutorialConfirmAction::None
		&& FinishAndOpenPauseMenu(ActiveDefinition.AfterConfirm == EBoarTutorialConfirmAction::OpenLoadout))
		return;

	bClosing = true;
	const int32 Handle = ActiveHandle;

	// 正常終了はTutorialComponentが確認済みにし、終了通知（HandlePresentationEnded）で表示を片付ける。
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if ((!Tutorial || !Tutorial->NotifyPresentationFinished(Handle)) && ActiveHandle == Handle)
		ClearActive(false, EBoarTutorialHideStyle::Normal);
}

bool UBoarTutorialPresenterComponent::FinishAndOpenPauseMenu(bool bOpenLoadout)
{
	UBoarUIFlowComponent* Flow = GetUIFlow();
	if (ActiveHandle == 0 || bClosing || !PausesGameplay(ActiveDefinition) || !Flow)
		return false;

	// Pause Menuの停止理由を先に取得してから説明を閉じる。間でGameplay・AI・Timerが進まない。
	if (!Flow->OpenPauseMenuFromTutorial(bOpenLoadout))
		return false;

	bClosing = true;
	const int32 Handle = ActiveHandle;
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if ((!Tutorial || !Tutorial->NotifyPresentationFinished(Handle)) && ActiveHandle == Handle)
		ClearActive(false, EBoarTutorialHideStyle::Normal);

	return true;
}

FText UBoarTutorialPresenterComponent::FormatMessage(const FText& Message, const FText& InputLabel) const
{
	// 文言の数値・入力表記はStageの設定と現在のMappingから差し込む（文言側へ直書きしない）。
	// 差し込む値が無い引数は残さず、元の文言をそのまま出す（Stage以外では目標捕獲数を置き換えない）。
	const UWorld* World = GetWorld();
	const auto* Mode = World ? World->GetAuthGameMode<ABoarGameMode>() : nullptr;
	const UStageConfig* Config = Mode ? Mode->GetStageConfig() : nullptr;

	FFormatNamedArguments Args;
	if (Config)
		Args.Add(TEXT("TargetCaptureCount"), FText::AsNumber(Config->TargetCaptureCount));
	if (!InputLabel.IsEmpty())
		Args.Add(TEXT("Input"), InputLabel);
	return Args.IsEmpty() ? Message : FText::Format(Message, Args);
}

FText UBoarTutorialPresenterComponent::ResolveInputLabel(const UInputAction* Action, bool bGamepad) const
{
	return Action ? UBoarInputDisplayLibrary::FormatActionLabel(GetController(), Action, bGamepad) : FText::GetEmpty();
}

void UBoarTutorialPresenterComponent::HandleInputDeviceChanged(bool bGamepad)
{
	RefreshInputLabels();
}

void UBoarTutorialPresenterComponent::RefreshInputLabels()
{
	const ABoarPlayerController* PC = GetController();
	if (!Widget || !PC)
		return;

	const bool bGamepad = PC->WasLastInputGamepad();
	bool bMouse = false;
	const FText ConfirmLabel = IsConfirmable(ActiveDefinition) ? ResolveConfirmLabel(bGamepad, bMouse) : FText::GetEmpty();
	const FText InputLabel = ResolveInputLabel(ActiveDefinition.InputAction, bGamepad);

	// 本文に埋め込んだ入力表記も、使用デバイスに合わせて差し込み直す（チップは出さない）。
	FBoarTutorialDefinition Raw = ActiveDefinition;
	Raw.Message = ActiveRawMessage;
	const bool bEmbedded = EmbedsInputLabel(Raw);
	if (bEmbedded)
	{
		ActiveDefinition.Message = FormatMessage(ActiveRawMessage, InputLabel);
		Widget->SetMessage(ActiveDefinition.Message);
	}
	Widget->SetInputLabels(bEmbedded ? FText::GetEmpty() : InputLabel, ConfirmLabel, bMouse);
}

FText UBoarTutorialPresenterComponent::ResolveConfirmLabel(bool bGamepad, bool& bOutMouse) const
{
	const TArray<FBoarInputKeyDisplay> Keys = UBoarInputDisplayLibrary::ResolveActionKeys(ConfirmAction, {ConfirmMappingContext.Get()}, bGamepad);
	// キーボード・マウス操作では左クリックで閉じる。表示もマウスの絵で見せる。
	bOutMouse = !Keys.IsEmpty() && Keys[0].Key.IsMouseButton();
	return UBoarInputDisplayLibrary::JoinLabels(Keys);
}

void UBoarTutorialPresenterComponent::CreateConfirmInput()
{
	if (ConfirmAction)
		return;

	// 確認入力：ゲームパッドはUI共通の決定（○）、キーボード・マウス操作では左クリック。停止型の確認型を表示している間だけ使う。
	// Pause中も受け付け、同じ一押しを下位のGameplay操作（左クリックのガジェット使用など）へ流さない。
	// 追加・削除はUIFlowが「押されているキーを一度離すまで無視する」設定で行うため、表示前から押していた○・左クリックでは閉じず、
	// 閉じた左クリックを押したままでも再開後のガジェットは発動しない。
	ConfirmAction = NewObject<UInputAction>(this, TEXT("IA_TutorialConfirm"), RF_Transient);
	ConfirmAction->ValueType = EInputActionValueType::Boolean;
	ConfirmAction->bTriggerWhenPaused = true;
	ConfirmAction->bConsumeInput = true;

	ConfirmMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_TutorialConfirm"), RF_Transient);
	ConfirmMappingContext->MapKey(ConfirmAction, EKeys::Gamepad_FaceButton_Right);
	ConfirmMappingContext->MapKey(ConfirmAction, EKeys::LeftMouseButton);
}

void UBoarTutorialPresenterComponent::BindConfirmInput()
{
	const ABoarPlayerController* PC = GetController();
	auto* Input = PC ? Cast<UEnhancedInputComponent>(PC->InputComponent) : nullptr;
	if (!Input || !ConfirmAction || BoundInput.Get() == Input)
		return;

	UnbindConfirmInput();
	ConfirmBindingHandle = Input->BindAction(ConfirmAction, ETriggerEvent::Started, this, &UBoarTutorialPresenterComponent::ConfirmActive).GetHandle();
	BoundInput = Input;
}

void UBoarTutorialPresenterComponent::UnbindConfirmInput()
{
	if (UEnhancedInputComponent* Input = BoundInput.Get())
		Input->RemoveBindingByHandle(ConfirmBindingHandle);
	BoundInput.Reset();
	ConfirmBindingHandle = 0;
}

void UBoarTutorialPresenterComponent::UpdateTicker()
{
	const UBoarTutorialComponent* Tutorial = GetTutorial();
	const bool bNeeded = ActiveHandle != 0 || (Tutorial && Tutorial->HasQueuedRequests() && Tutorial->OnPresentationRequested.IsBoundToObject(this));
	if (bNeeded && !TickerHandle.IsValid())
	{
		PendingCheckElapsed = 0.f;
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBoarTutorialPresenterComponent::TickPresentation));
	}
	else if (!bNeeded && TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
}

bool UBoarTutorialPresenterComponent::TickPresentation(float DeltaTime)
{
	// Core Tickerは実時間で進み、World Pauseの影響を受けない（停止型の時間経過型も表示時間どおりに終わる）。
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (ActiveHandle != 0)
	{
		ShownElapsed += DeltaTime;
		const float AutoClose = GetAutoCloseSeconds(ActiveDefinition);
		if (!bClosing && AutoClose > 0.f && ShownElapsed >= AutoClose)
		{
			bClosing = true;
			const int32 Handle = ActiveHandle;
			if (ActiveDefinition.Completion == EBoarTutorialCompletion::Practice)
			{
				// 実践型を時間で下げても完了にはしない（表示待ちにも戻さない。必要なら発火側が改めて要求する）。
				ClearActive(false, EBoarTutorialHideStyle::Normal);
				if (Tutorial)
					Tutorial->NotifyPresentationInterrupted(Handle, false);
			}
			else if ((!Tutorial || !Tutorial->NotifyPresentationFinished(Handle)) && ActiveHandle == Handle)
			{
				ClearActive(false, EBoarTutorialHideStyle::Normal);
			}
		}
		else if (!bClosing && !CanContinue(ActiveDefinition))
		{
			AbortActive(true);
		}
	}
	else if (Tutorial && Tutorial->HasQueuedRequests())
	{
		// 演出の終了などは通知が無いものもあるため、表示待ちがある間だけ間隔を空けて見直す。
		PendingCheckElapsed += DeltaTime;
		if (PendingCheckElapsed >= PendingCheckInterval)
		{
			PendingCheckElapsed = 0.f;
			Tutorial->PresentNext();
		}
	}

	const bool bKeep = ActiveHandle != 0 || (Tutorial && Tutorial->HasQueuedRequests());
	if (!bKeep)
		TickerHandle.Reset();
	return bKeep;
}

#if !UE_BUILD_SHIPPING
// ---- 開発時の表示確認（Shippingには含めない） ----
// 本編の初見導線とは独立して、A・B・Cの見せ方、停止・入力、OFF・中断、通常Pauseとの競合を確かめるためのコマンドです。
// 表示確認の定義はCatalogを通さず、確認済み・完了済みの判定と保存を一切行わないので、通常プレイの進捗に混ざりません。
namespace BoarTutorialDevCheck
{
	const TCHAR* CatalogPath = TEXT("/Game/REBoarGetch/Levels/Tutorial/Dev/DA_TutorialCatalog_DevCheck.DA_TutorialCatalog_DevCheck");

	ABoarPlayerController* FindPlayer(UWorld* World)
	{
		return World ? Cast<ABoarPlayerController>(World->GetFirstPlayerController()) : nullptr;
	}

	FName ResolveCase(const FString& Case)
	{
		static const TMap<FString, FName> Cases = {
			{TEXT("Guide"), TEXT("Tutorial.Dev.ControlGuide")},
			{TEXT("CommPaused"), TEXT("Tutorial.Dev.CommunicationPaused")},
			{TEXT("CommContinue"), TEXT("Tutorial.Dev.CommunicationContinue")},
			{TEXT("Timed"), TEXT("Tutorial.Dev.TimedPaused")},
			{TEXT("Focus"), TEXT("Tutorial.Dev.MenuFocus")},
			{TEXT("Long"), TEXT("Tutorial.Dev.LongText")},
			{TEXT("GuidePractice"), TEXT("Tutorial.Dev.GuidePractice")},
		};
		const FName* Found = Cases.Find(Case);
		return Found ? *Found : NAME_None;
	}

	void Preview(const TArray<FString>& Args, UWorld* World)
	{
		ABoarPlayerController* PC = FindPlayer(World);
		const auto* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, CatalogPath);
		if (!PC || !PC->Tutorial || !Catalog)
		{
			UE_LOG(LogREBoarGetch, Warning, TEXT("[TutorialDev] PlayerControllerか表示確認用Catalog（%s）がありません。"), CatalogPath);
			return;
		}

		const FString Case = Args.IsEmpty() ? FString(TEXT("CommPaused")) : Args[0];
		// 複数の要求：優先度の違う3件を同時に積み、Timed(10) → Guide(5) → CommContinue(0) の順に1件ずつ出ることを見る。
		const TArray<FString> Requested = Case == TEXT("Multi")
			? TArray<FString>{TEXT("CommContinue"), TEXT("Guide"), TEXT("Timed")}
			: TArray<FString>{Case};

		for (const FString& Item : Requested)
		{
			const FBoarTutorialDefinition* Definition = Catalog->FindDefinition(ResolveCase(Item));
			const bool bAccepted = Definition && PC->Tutorial->RequestPreview(*Definition);
			UE_LOG(LogREBoarGetch, Display, TEXT("[TutorialDev] %s: %s"), *Item, bAccepted ? TEXT("受け付けました") : TEXT("受け付けません（定義なし・OFF・重複・場所が合わない）"));
		}
	}

	void Status(UWorld* World)
	{
		const ABoarPlayerController* PC = FindPlayer(World);
		if (!PC || !PC->Tutorial || !PC->GetUIFlow())
			return;

		const UBoarUIFlowComponent* Flow = PC->GetUIFlow();
		const UBoarGameInstance* GI = World->GetGameInstance<UBoarGameInstance>();
		TArray<FString> Queued;
		for (const FName Id : PC->Tutorial->GetQueuedTutorialIds())
			Queued.Add(Id.ToString());

		UE_LOG(LogREBoarGetch, Display, TEXT("[TutorialDev] 表示中=%s Handle=%d 表示待ち=[%s] 停止理由: PauseMenu=%d Tutorial=%d WorldPaused=%d 自動表示=%s"),
			*PC->Tutorial->GetActiveTutorialId().ToString(), PC->Tutorial->GetActivePresentationHandle(), *FString::Join(Queued, TEXT(", ")),
			Flow->HoldsPause(EBoarPauseReason::PauseMenu), Flow->HoldsPause(EBoarPauseReason::Tutorial), UGameplayStatics::IsGamePaused(PC),
			GI && GI->IsAutoTutorialEnabled() ? TEXT("ON") : TEXT("OFF"));
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPreview(
		TEXT("Boar.Tutorial.Preview"),
		TEXT("開発用：Tutorialの表示確認。引数 Guide | GuidePractice | CommPaused | CommContinue | Timed | Focus | Long | Multi（保存しません）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Preview));

	FAutoConsoleCommandWithWorld CmdStatus(
		TEXT("Boar.Tutorial.Status"),
		TEXT("開発用：表示中・表示待ち・停止理由・自動表示ON/OFFをログへ出します。"),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Status));

	FAutoConsoleCommandWithWorldAndArgs CmdInterrupt(
		TEXT("Boar.Tutorial.Interrupt"),
		TEXT("開発用：表示中の説明を中断します。引数 1 で表示待ちへ戻し、0（既定）で破棄します。確認済みにはしません。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABoarPlayerController* PC = FindPlayer(World); PC && PC->Tutorial)
				PC->Tutorial->NotifyPresentationInterrupted(PC->Tutorial->GetActivePresentationHandle(), !Args.IsEmpty() && Args[0] == TEXT("1"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdHandOff(
		TEXT("Boar.Tutorial.HandOff"),
		TEXT("開発用：停止型の説明を閉じて、停止を途切れさせずに通常Pauseへ引き継ぎます。引数 Loadout で装備画面も開きます。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABoarPlayerController* PC = FindPlayer(World); PC && PC->TutorialPresenter)
			{
				const bool bOpened = PC->TutorialPresenter->FinishAndOpenPauseMenu(!Args.IsEmpty() && Args[0] == TEXT("Loadout"));
				UE_LOG(LogREBoarGetch, Display, TEXT("[TutorialDev] Pauseへの引継ぎ: %s"), bOpened ? TEXT("成功") : TEXT("停止型の説明が表示されていません"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPractice(
		TEXT("Boar.Tutorial.Practice"),
		TEXT("開発用：実践成功の通知を送ります（引数 TutorialId、既定 Tutorial.Dev.MenuFocus）。表示確認の項目は保存しません。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABoarPlayerController* PC = FindPlayer(World); PC && PC->Tutorial)
				PC->Tutorial->ReportPracticeCompleted(Args.IsEmpty() ? FName(TEXT("Tutorial.Dev.MenuFocus")) : FName(*Args[0]));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdEnable(
		TEXT("Boar.Tutorial.Enable"),
		TEXT("開発用：Tutorial自動表示のON(1)/OFF(0)。設定ファイルへ保存されるため、確認後は 1 に戻してください。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (auto* GI = World ? World->GetGameInstance<UBoarGameInstance>() : nullptr; GI && !Args.IsEmpty())
				GI->SetAutoTutorialEnabled(Args[0] != TEXT("0"));
		}));
}
#endif
