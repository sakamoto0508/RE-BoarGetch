#include "Player/BoarPlayerController.h"
#include "REBoarGetch.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Component/HealthComponent.h"
#include "Capture/CapturePresentationComponent.h"
#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"
#include "Player/Camera/BoarGameplayCameraComponent.h"
#include "Gadget/GadgetComponent.h"
#include "Core/BoarGameMode.h"
#include "Core/BoarFacilityGameMode.h"
#include "Player/BoarPlayerCharacter.h"
#include "Stage/StageConfig.h"
#include "UI/Gameplay/BoarHUDWidget.h"
#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "Presentation/Gadget/BoarRadarPresentationComponent.h"
#include "UI/Gameplay/BoarResultWidget.h"
#include "UI/Gameplay/BoarGameOverWidget.h"
#include "GameMapsSettings.h"
#include "Misc/PackageName.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "Interaction/BoarInteractable.h"
#include "Stage/BoarLevelTransitionLibrary.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UI/Common/BoarUILayers.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "Tutorial/BoarStage01TutorialComponent.h"
#include "Tutorial/BoarGadgetLabTutorialComponent.h"

ABoarPlayerController::ABoarPlayerController()
{
	CapturePresentation = CreateDefaultSubobject<UCapturePresentationComponent>(TEXT("CapturePresentation"));
	StageIntroductionPresentation = CreateDefaultSubobject<UStageIntroductionPresentationComponent>(TEXT("StageIntroductionPresentation"));
	LobbyArrivalPresentation = CreateDefaultSubobject<ULobbyArrivalPresentationComponent>(TEXT("LobbyArrivalPresentation"));
	StageClearPresentation = CreateDefaultSubobject<UStageClearPresentationComponent>(TEXT("StageClearPresentation"));
	GameOverPresentation = CreateDefaultSubobject<UGameOverPresentationComponent>(TEXT("GameOverPresentation"));
	UIFlow = CreateDefaultSubobject<UBoarUIFlowComponent>(TEXT("UIFlow"));
	HUDPresenter = CreateDefaultSubobject<UBoarHUDPresenterComponent>(TEXT("HUDPresenter"));
	RadarPresentation = CreateDefaultSubobject<UBoarRadarPresentationComponent>(TEXT("RadarPresentation"));
	GameplayCamera = CreateDefaultSubobject<UBoarGameplayCameraComponent>(TEXT("GameplayCamera"));
	Tutorial = CreateDefaultSubobject<UBoarTutorialComponent>(TEXT("Tutorial"));
	TutorialPresenter = CreateDefaultSubobject<UBoarTutorialPresenterComponent>(TEXT("TutorialPresenter"));
	Stage01Tutorial = CreateDefaultSubobject<UBoarStage01TutorialComponent>(TEXT("Stage01Tutorial"));
	GadgetLabTutorial = CreateDefaultSubobject<UBoarGadgetLabTutorialComponent>(TEXT("GadgetLabTutorial"));
}

void ABoarPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// RetryによるLevel再読み込みではControllerの入力状態が残る場合があるため、
	// Mapping ContextやHUDを準備する前に、必ずゲーム操作可能な初期状態へ戻す。
	RestoreGameplayInputState();

	if (const ABoarGameMode* Mode = GetWorld()->GetAuthGameMode<ABoarGameMode>())
		SetStageInputBlocked(!Mode->CanAdvanceStage());

	// Mapping Contextは画面と入力デバイスを持つローカルControllerにだけ登録する。
	// Dedicated Serverや初期化途中ではLocalPlayerが存在しないため、先にnullを許容する。
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;

	if (InputSubsystem && DefaultMappingContext)
	{
		// Priority 0をゲームプレイ入力の基準レイヤーとして使用する。
		// 将来、メニュー等を追加する場合は、より高いPriorityのContextで上書きできる。
		AddOwnedMappingContext(DefaultMappingContext, BoarInputPriority::Default);
		UE_LOG(LogREBoarGetch, Log, TEXT("[Input] MappingContextを追加しました: %s"), *GetNameSafe(DefaultMappingContext));
	}
	else if (IsLocalController())
	{
		UE_LOG(LogREBoarGetch, Warning,
			TEXT("[Input] MappingContextを登録できませんでした。LocalPlayer=%s Subsystem=%s Context=%s"),
			*GetNameSafe(LocalPlayer), *GetNameSafe(InputSubsystem), *GetNameSafe(DefaultMappingContext));
	}

	AddOwnedMappingContext(GlobalMappingContext, BoarInputPriority::Global);

	// Lobby・施設・施設TestのReturnで使用。通常Stageには登録しません。
	if (GetWorld() && !GetWorld()->GetAuthGameMode<ABoarGameMode>())
		AddOwnedMappingContext(FacilityMappingContext, BoarInputPriority::Facility);

	// Mapping Context登録後にHUDを生成し、現在Possess中のCharacterとGameModeへ接続する。
	CreatePlayerHUD();
}

void ABoarPlayerController::RestoreGameplayInputState()
{
	// PlayerControllerはLevel再読み込み後も再利用される場合があるため、Result表示時に変更した
	// ignore-input、押下中キー、Mouse/UI入力状態を明示的にゲーム開始状態へ戻す。
	bStageInputRequested = false;
	bGameplayInputBlocked = false;
	bLevelTransitionRequested = false;
	bInitializationFailed = false;
	bGameOverUIUnavailable = false;
	bIsGadgetModifierHeld = false;

	// Result表示時に設定した移動・視点ロックを解除する。
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();

	// Level切替前に押されていたボタンを次のLevelへ持ち越さない。
	FlushPressedKeys();

	// Result用のUI Onlyから通常操作用のGame Onlyへ戻し、マウスカーソルを隠す。
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	SetShowMouseCursor(false);
}

void ABoarPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// RespawnやPawn切替後も古いCharacterのDelegateを購読し続けないよう、
	// HUDの監視対象を新しくPossessしたCharacterへ付け替える。
	ABoarPlayerCharacter* PlayerCharacter = Cast<ABoarPlayerCharacter>(InPawn);
	// 場所ごとのジャンプ回数の上限（Lobbyでは二段ジャンプなし）。0なら元の設定へ戻す。
	if (PlayerCharacter)
		PlayerCharacter->SetJumpCountLimit(MaxJumpCountLimit);
	if (HUDPresenter)
		HUDPresenter->BindCharacter(PlayerCharacter);
	if (RadarPresentation)
		RadarPresentation->BindCharacter(PlayerCharacter);

	// 前のPawnに結び付いた条件の要求を、新しいPawnのまま残さない。
	if (Tutorial)
		Tutorial->RevalidateRequests();
}

void ABoarPlayerController::OnUnPossess()
{
	Super::OnUnPossess();

	// 離れたCharacterのHP・スタミナ・ガジェットの通知を受け取らないよう、HUDの購読を外す（HUDは最後の値のまま）。
	if (HUDPresenter)
		HUDPresenter->BindCharacter(nullptr);
	// 離れたCharacterのレーダーの演出は止め、購読を外す。
	if (RadarPresentation)
		RadarPresentation->BindCharacter(nullptr);

	if (Tutorial)
		Tutorial->RevalidateRequests();
}

void ABoarPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Tutorialの表示（停止理由・確認入力・Widget）を先に片付け、UIFlowのPause解除と順序が入れ替わっても残らないようにする。
	if (TutorialPresenter)
		TutorialPresenter->Shutdown();

	if (UIFlow)
		UIFlow->Shutdown();

	while (!OwnedMappingContexts.IsEmpty())
		RemoveOwnedMappingContext(OwnedMappingContexts.Last());
	// Controller破棄後にDynamic Delegateからコールバックされないよう、
	// CreatePlayerHUD/OnPossessで登録したHUDの購読をすべて解除する。
	if (HUDPresenter)
		HUDPresenter->Shutdown();
	if (RadarPresentation)
		RadarPresentation->Shutdown();

	Super::EndPlay(EndPlayReason);
}

void ABoarPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// Project側のInputComponent classがEnhanced Inputでない場合、ActionをBindできない。
	// Cast失敗を許容しておくことで、設定ミスでもController生成自体は継続できる。
	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	if (EnhancedInput == nullptr)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Input] InputComponentがUEnhancedInputComponentではありません: %s"),
			*GetNameSafe(InputComponent));
		return;
	}

	if (MoveAction)
	{
		// Axis2Dの値が変化している間、毎Frame Moveへ移動方向を渡す。
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABoarPlayerController::Move);
	}

	if (InteractAction)
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this,
			&ABoarPlayerController::InteractWithFacility);

	if (LookAction)
	{
		// Mouse/GamepadのAxis2D入力が続く間、Camera入力をCharacterへ渡す。
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABoarPlayerController::Look);
	}

	if (JumpAction)
	{
		// Startedは押した瞬間だけ発火し、Character側でジャンプ可能回数を判定する。
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ABoarPlayerController::JumpStarted);

		// Completedは離した瞬間にJump入力を止め、長押しジャンプを正しく終了させる。
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABoarPlayerController::JumpCompleted);
	}

	if (GadgetAction)
	{
		// Started/Completed/Canceled を分けて、ガジェット使用ライフサイクルを管理する。
		EnhancedInput->BindAction(GadgetAction, ETriggerEvent::Started, this, &ABoarPlayerController::GadgetStarted);
		EnhancedInput->BindAction(GadgetAction, ETriggerEvent::Completed, this,
			&ABoarPlayerController::GadgetCompleted);
		EnhancedInput->BindAction(GadgetAction, ETriggerEvent::Canceled, this, &ABoarPlayerController::GadgetCompleted);
	}

	if (DashAction)
	{
		// Dashは押下中だけ継続するため、開始と終了を別のCharacter APIへ渡す。
		EnhancedInput->BindAction(DashAction, ETriggerEvent::Started, this, &ABoarPlayerController::DashStarted);
		EnhancedInput->BindAction(DashAction, ETriggerEvent::Completed, this, &ABoarPlayerController::DashCompleted);

		// フォーカス外れ等で入力がキャンセルされた場合も必ずダッシュ解除する。
		EnhancedInput->BindAction(DashAction, ETriggerEvent::Canceled, this, &ABoarPlayerController::DashCompleted);
	}

	if (GadgetModifierAction)
	{
		// Modifierの押下状態をControllerに保持し、Face Button単独入力との競合を避ける。
		EnhancedInput->BindAction(GadgetModifierAction, ETriggerEvent::Started, this,
			&ABoarPlayerController::GadgetModifierStarted);
		EnhancedInput->BindAction(GadgetModifierAction, ETriggerEvent::Completed, this,
			&ABoarPlayerController::GadgetModifierCompleted);
		EnhancedInput->BindAction(GadgetModifierAction, ETriggerEvent::Canceled, this,
			&ABoarPlayerController::GadgetModifierCompleted);
	}

	if (GadgetSlot1Action)
	{
		// Enhanced Inputへ引数付き関数を直接Bindしないため、各入口から0始まりのIndexへ変換する。
		EnhancedInput->BindAction(GadgetSlot1Action, ETriggerEvent::Started, this,
			&ABoarPlayerController::SwitchGadgetSlot1);
	}

	if (GadgetSlot2Action)
	{
		EnhancedInput->BindAction(GadgetSlot2Action, ETriggerEvent::Started, this,
			&ABoarPlayerController::SwitchGadgetSlot2);
	}

	if (GadgetSlot3Action)
	{
		EnhancedInput->BindAction(GadgetSlot3Action, ETriggerEvent::Started, this,
			&ABoarPlayerController::SwitchGadgetSlot3);
	}

	if (GadgetSlot4Action)
	{
		EnhancedInput->BindAction(GadgetSlot4Action, ETriggerEvent::Started, this,
			&ABoarPlayerController::SwitchGadgetSlot4);
	}

	if (PauseAction)
	{
		EnhancedInput->BindAction(PauseAction, ETriggerEvent::Started, this, &ABoarPlayerController::TogglePauseMenu);
	}

	if (UIBackAction)
	{
		EnhancedInput->BindAction(UIBackAction, ETriggerEvent::Started, this, &ABoarPlayerController::HandleMenuBack);
	}
}

void ABoarPlayerController::CreatePlayerHUD()
{
	// HUDはローカル画面専用。Server Controllerでは生成しない（生成済み・Class未設定はHUDPresenterが除外する）。
	if (!IsLocalController() || !HUDPresenter)
		return;

	const UWorld* World = GetWorld();
	HUDPresenter->CreateHUD(SelectHUDWidgetClass(World ? World->GetAuthGameMode() : nullptr,
		PlayerHUDWidgetClass, GadgetTestHUDWidgetClass), GetBoarCharacter());
}

TSubclassOf<UBoarHUDWidget> ABoarPlayerController::SelectHUDWidgetClass(const AGameModeBase* GameMode,
	TSubclassOf<UBoarHUDWidget> PlayerHUDClass, TSubclassOf<UBoarHUDWidget> GadgetTestHUDClass)
{
	// 試用の装備は施設のGameModeが一時装備として渡す。HUDは装備の内容を持たず、どのHUDで見せるかだけを決める。
	const ABoarFacilityGameMode* Facility = Cast<ABoarFacilityGameMode>(GameMode);
	const bool bGadgetTest = Facility && Facility->bGadgetTest && Facility->HasTestLoadout();
	return bGadgetTest && GadgetTestHUDClass ? GadgetTestHUDClass : PlayerHUDClass;
}

void ABoarPlayerController::HandleStageCleared(const FStageRunData& Run, int32 TargetCount, bool bSaveSucceeded)
{
	// Server側、二重通知、Widget Class未設定ではResult画面を生成しない。
	if (!IsLocalController() || ResultWidget || !Run.bResultFrozen)
		return;

	// Enhanced Inputの各コールバックもこのフラグを見るため、Widget生成より先に入力を遮断する。
	SetStageInputBlocked(true);

	// Resultと通常HUDが重ならないよう非表示にする。Retry後はLevel開始時に再生成される。
	SetPlayerHUDHidden(true);

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		// IgnoreMoveInputだけでは既存速度やDash状態が残るため、両方を明示的に停止する。
		PlayerCharacter->StopDash();

		if (UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
		}
	}

	if (ResultWidgetClass)
		ResultWidget = CreateWidget<UBoarResultWidget>(this, ResultWidgetClass);

	if (!ResultWidget)
	{
		// C++で代替画面は作りません。Actor停止済みのStageは再開せず、そのままLobbyへ戻します。
		UE_LOG(LogREBoarGetch, Error, TEXT("[Result] %s: ResultWidgetClassが未設定か生成できません。Result画面を省いてLobbyへ戻ります。"),
			*GetNameSafe(GetClass()));
		ReturnToLobby();
		return;
	}

	// Widgetは任意入力だけを通知し、実際のLobby遷移はControllerが担当する。
	ResultWidget->OnDismissRequested.AddUniqueDynamic(this, &ABoarPlayerController::ReturnToLobby);
	ResultWidget->OnSaveRetryRequested.AddUniqueDynamic(this, &ABoarPlayerController::HandleSaveRetryRequested);

	// 通常HUDより前面へ表示し、確定した捕獲数を渡す。
	ResultWidget->AddToViewport(BoarUILayer::EndScreen);
	ResultWidget->InitializeResult(Run, TargetCount);
	ResultWidget->SetSaveFailed(!bSaveSucceeded);

	// Gameplay入力をUI Onlyへ切り替え、任意入力を受け取るResult WidgetへFocusを設定する。
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(ResultWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	SetShowMouseCursor(false);
	ResultWidget->FocusForDismissInput();

	if (StageClearPresentation)
		StageClearPresentation->NotifyResultShown();
}

void ABoarPlayerController::SetPlayerHUDHidden(bool bHideHUD)
{
	if (HUDPresenter)
		HUDPresenter->SetHUDHidden(bHideHUD);
}

void ABoarPlayerController::SetPlayerHUDOpacity(float Opacity)
{
	if (HUDPresenter)
		HUDPresenter->SetHUDOpacity(Opacity);
}

void ABoarPlayerController::HandleSaveRetryRequested()
{
	ABoarGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr;
	const bool bSaved = Mode && Mode->RetryClearSave();

	// 成功時はRetryClearSave経由でHandleClearSaveRecoveredが呼ばれる。失敗時だけ「まだ保存できない」を伝える。
	if (!bSaved && ResultWidget)
		ResultWidget->NotifySaveRetryFailed();
}

void ABoarPlayerController::HandleClearSaveRecovered()
{
	if (ResultWidget)
		ResultWidget->SetSaveFailed(false);
}

void ABoarPlayerController::ReturnToLobby()
{
	// 任意入力の連打中もLobbyを複数回Openしないよう、最初の要求だけ受け付ける。
	if (bLevelTransitionRequested)
		return;

	const TSoftObjectPtr<UWorld> Destination = GetLobbyLevel();
	if (Destination.IsNull())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[Lobby] %s: 有効なLobbyのLevelがありません（LobbyLevelとGameDefaultMapがどちらも未設定か存在しません）。Lobbyへの遷移を中止します。"),
			*GetNameSafe(GetClass()));
		return;
	}

	// 遷移先が決まってから二重遷移防止を立てる。
	bLevelTransitionRequested = true;

	if (ResultWidget)
	{
		// Levelロード開始までの短い間も追加入力を受けないようWidget全体を無効化する。
		ResultWidget->SetIsEnabled(false);
	}

	// 遷移が確定した時点で1回だけ鳴らす。
	if (UGameInstance* GI = GetGameInstance())
		if (auto* Audio = GI->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayPortalSound(this, EBoarPortalSound::ReturnToLobby);

	// ステージから戻るときだけ、ロビー側で帰還の転送演出を再生させる（施設からの帰還は対象外）。
	const bool bFromStage = GetWorld() && GetWorld()->GetAuthGameMode<ABoarGameMode>();
	UBoarLevelTransitionLibrary::OpenLevelBySoftObjectPtrWithTransition(this, Destination, EBoarLevelTransitionStyle::ReturnToLobby, true,
		bFromStage ? BoarLobbyArrival::MakeTravelOptions(ELobbyArrivalSource::Stage) : FString());
}

TSoftObjectPtr<UWorld> ABoarPlayerController::ResolveLobbyLevel(const TSoftObjectPtr<UWorld>& Configured,
                                                                const FSoftObjectPath& DefaultMap)
{
	if (!Configured.IsNull())
		return Configured;
	// 未設定時は、実在するDefaultMapだけを代替にします。存在しないMapを推測して開きません。
	if (DefaultMap.IsValid() && FPackageName::DoesPackageExist(DefaultMap.GetLongPackageName()))
		return TSoftObjectPtr<UWorld>(DefaultMap);

	return TSoftObjectPtr<UWorld>();
}

TSoftObjectPtr<UWorld> ABoarPlayerController::GetLobbyLevel() const
{
	// LobbyLevel未設定時は、ゲーム開始時のMap（Project Settings > Maps & Modes > Game Default Map）をLobbyの正本として使います。
	const TSoftObjectPtr<UWorld> Destination =
		ResolveLobbyLevel(LobbyLevel, FSoftObjectPath(UGameMapsSettings::GetGameDefaultMap()));
	if (LobbyLevel.IsNull() && !bLobbyLevelFallbackReported)
	{
		bLobbyLevelFallbackReported = true;
		const FString Detail = Destination.IsNull()
			? FString(TEXT("GameDefaultMapも未設定か存在しません。"))
			: FString::Printf(TEXT("代わりにGameDefaultMap '%s' を使います。"), *Destination.ToString());
		// 自動テスト（AddExpectedError）が「LobbyLevel is unset」を照合しているため、この部分は英語のまま。
		UE_LOG(LogREBoarGetch, Error, TEXT("[Lobby] %s: LobbyLevel is unset. %s"), *GetNameSafe(GetClass()), *Detail);
	}

	return Destination;
}

bool ABoarPlayerController::IsInLobbyLevel() const
{
	const UWorld* World = GetWorld();
	const AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	if (!GameMode || GameMode->IsA<ABoarGameMode>())
		return false;

	const auto* Facility = Cast<ABoarFacilityGameMode>(GameMode);
	if (Facility && (Facility->bArchive || Facility->bGadgetTest))
		return false;

	// 復帰先の代替（GameDefaultMap＝Title）をLobbyとみなさないよう、設定済みのLobbyLevelだけで比べる。
	return UBoarTutorialComponent::IsLevelPackage(World->GetOutermost()->GetName(), LobbyLevel);
}

void ABoarPlayerController::SetStageInputBlocked(bool bBlocked)
{
	bStageInputRequested = bBlocked;
	RefreshGameplayInputBlock();
}

void ABoarPlayerController::ChangeArrivalInputLock(bool bAcquire)
{
	ArrivalInputLocks += bAcquire ? 1 : -1;
	RefreshGameplayInputBlock();
}

void ABoarPlayerController::RefreshGameplayInputBlock()
{
	if (bStageInputRequested || ArrivalInputLocks > 0)
		ResumeFromPause();
	// Pause解除中に別の要求が届く可能性があるため、解除後の状態を使う。
	const bool bBlocked = bStageInputRequested || ArrivalInputLocks > 0;
	// Ignore入力は加算式なので、状態が変わるときだけ1回設定します。
	if (bGameplayInputBlocked == bBlocked)
		return;

	bGameplayInputBlocked = bBlocked;

	if (bBlocked)
	{
		bIsGadgetModifierHeld = false;
		// 停止中は入力解放を受け取らないため、Hold使用（レーダー等）はここで終える。OneShotは既存の完了・中断経路に任せる。
		if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
			PlayerCharacter->StopGadgetUse();
	}

	SetIgnoreMoveInput(bBlocked);
	SetIgnoreLookInput(bBlocked);
	FlushPressedKeys();

	// 操作を解放した時点で、演出の間に表示待ちになった説明を出す（次の見直しまで待たせない）。
	if (!bBlocked && TutorialPresenter)
		TutorialPresenter->HandleGameplayStateChanged();
}

void ABoarPlayerController::HandleStageGameOver()
{
	if (!IsLocalController() || GameOverWidget || bGameOverUIUnavailable)
		return;

	SetStageInputBlocked(true);

	SetPlayerHUDHidden(true);

	UBoarGameOverWidget* Widget = GameOverWidgetClass
			? CreateWidget<UBoarGameOverWidget>(this, GameOverWidgetClass)
			: nullptr;
	// 必須ボタンが欠けた画面は表示しません。C++で代替画面は作らず、GameOver状態のまま止めます（自動Retry・Level遷移なし）。
	const TArray<FString> Missing = Widget ? Widget->GetMissingRequiredWidgets() : TArray<FString>();
	if (!Widget || !Missing.IsEmpty())
	{
		bGameOverUIUnavailable = true;

		// UE_LOGは複文に展開されるため、if/elseは波括弧で囲む。
		if (!Widget)
		{
			UE_LOG(LogREBoarGetch, Error, TEXT("[GameOver] %s: GameOverWidgetClass（%s）が未設定か生成できません。GameOver画面は表示しません。"),
				*GetNameSafe(GetClass()), *GetNameSafe(GameOverWidgetClass.Get()));
		}
		else
		{
			UE_LOG(LogREBoarGetch, Error, TEXT("[GameOver] %s（%s.GameOverWidgetClass）: 必須のWidgetがありません: %s。GameOver画面は表示しません。"),
				*GetNameSafe(Widget->GetClass()), *GetNameSafe(GetClass()), *FString::Join(Missing, TEXT(", ")));
		}

		// Viewport未追加・Delegate未登録なので、参照を持たなければGCで破棄されます。
		return;
	}

	GameOverWidget = Widget;
	GameOverWidget->OnRetryRequested.AddUniqueDynamic(this, &ABoarPlayerController::RetryStage);
	GameOverWidget->OnLobbyRequested.AddUniqueDynamic(this, &ABoarPlayerController::ReturnToLobby);
	GameOverWidget->AddToViewport(BoarUILayer::EndScreen);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(GameOverWidget->TakeWidget());
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
	GameOverWidget->FocusInitialChoice();

	if (GameOverPresentation)
		GameOverPresentation->NotifyGameOverUIShown();
}

void ABoarPlayerController::RetryStage()
{
	const ABoarGameMode* Mode = GetWorld()->GetAuthGameMode<ABoarGameMode>();

	if (bLevelTransitionRequested || (!bInitializationFailed &&
		(!Mode || Mode->GetStageState() != EBoarStageState::GameOver)))
		return;

	bLevelTransitionRequested = true;

	// Map再読込でHP・檻・Boar・Timerを初期化し、GameInstanceの保存済み装備は維持します。
	// 開始演出をRetry用の短い構成にするため、遷移オプションでRetryであることだけを伝えます（保存はしません）。
	UBoarLevelTransitionLibrary::OpenLevelWithTransition(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)), EBoarLevelTransitionStyle::Menu,
		true, FString::Printf(TEXT("%s=%s"), BoarStageIntroduction::TravelOptionKey, BoarStageIntroduction::RetryOptionValue));
}

void ABoarPlayerController::HandleStageInitializationFailed(const FText& Reason)
{
	// 失敗理由はErrorログだけで報告します。専用画面・自動Retry・Level遷移は行わず、失敗状態のまま操作を止めます。
	if (!IsLocalController() || bInitializationFailed)
		return;

	bInitializationFailed = true;
	SetStageInputBlocked(true);

	SetPlayerHUDHidden(true);
	// 理由の文言は呼び出し元（GameMode / FacilityGameMode）が直前にErrorで出力済みなので、ここでは状態だけを記録します。
	UE_LOG(LogREBoarGetch, Error, TEXT("[WorldInit] %s: 初期化に失敗しました。エラー画面は出さず、ゲームは停止したままにします（自動リトライやLevel遷移はしません）。"),
		*GetNameSafe(GetClass()));
}

void ABoarPlayerController::TogglePauseMenu()
{
	// 開始演出の間はPauseを開けない（Playing前）ため、同じボタンを演出のスキップに使う。受け付けた入力はほかへ流さない。
	if (StageIntroductionPresentation && StageIntroductionPresentation->IsPresentationActive())
	{
		StageIntroductionPresentation->RequestSkip();
		return;
	}

	// ロビー到着の転送中（約1秒）は、実体化前のPlayerでPauseを開かない。入力は捨て、演出の完了で通常どおり開けるようになる。
	if (LobbyArrivalPresentation && LobbyArrivalPresentation->IsPresentationActive())
		return;

	// 「Pauseを開こう」の説明（Gameplayを止めている）を表示中は、説明側が通常Pauseへの引継ぎと完了を行う。
	if (TutorialPresenter && TutorialPresenter->HandlePauseInput())
		return;

	if (!UIFlow)
		return;

	const bool bWasPauseOpen = UIFlow->IsPauseMenuOpen();
	UIFlow->TogglePauseMenu();

	// 実際のPause入力でPause Menuが開いたことは、Pause操作の実践の成功（説明が出る前に自分で開いた場合も含む）。
	if (!bWasPauseOpen && UIFlow->IsPauseMenuOpen() && TutorialPresenter)
		TutorialPresenter->HandlePauseMenuOpened();
}

void ABoarPlayerController::HandleMenuBack()
{
	if (UIFlow)
		UIFlow->HandleMenuBack();
}

void ABoarPlayerController::OpenLoadoutMenu()
{
	if (UIFlow)
		UIFlow->OpenLoadoutMenu();
}

void ABoarPlayerController::OpenEncyclopedia(UUserWidget* ParentMenu, UWidget* ReturnFocus)
{
	if (UIFlow)
		UIFlow->OpenEncyclopedia(ParentMenu, ReturnFocus);
}

void ABoarPlayerController::CloseEncyclopedia()
{
	if (UIFlow)
		UIFlow->CloseEncyclopedia();
}

void ABoarPlayerController::CloseEncyclopediaFrom(UUserWidget* ParentMenu)
{
	if (UIFlow)
		UIFlow->CloseEncyclopediaFrom(ParentMenu);
}

void ABoarPlayerController::OpenSettingsMenu(UUserWidget* ParentMenu, UWidget* ReturnFocus)
{
	if (UIFlow)
		UIFlow->OpenSettingsMenu(ParentMenu, ReturnFocus);
}

void ABoarPlayerController::CloseSettingsMenu()
{
	if (UIFlow)
		UIFlow->CloseSettingsMenu();
}

void ABoarPlayerController::CloseLoadoutMenu()
{
	if (UIFlow)
		UIFlow->CloseLoadoutMenu();
}

void ABoarPlayerController::OpenPauseMenu()
{
	if (UIFlow)
		UIFlow->OpenPauseMenu();
}

void ABoarPlayerController::ResumeFromPause()
{
	if (UIFlow)
		UIFlow->ResumeFromPause();
}

void ABoarPlayerController::LeaveStageFromPause()
{
	if (UIFlow)
		UIFlow->LeaveStageFromPause();
}

void ABoarPlayerController::RemoveLobbyExitConfirmation()
{
	if (UIFlow)
		UIFlow->RemoveLobbyExitConfirmation();
}

void ABoarPlayerController::ResolveLobbyExit(bool bConfirmed)
{
	if (UIFlow)
		UIFlow->ResolveLobbyExit(bConfirmed);
}

void ABoarPlayerController::Move(const FInputActionValue& Value)
{
	// Result表示中はInput Modeとは別に入口でも遮断し、入力状態変更の隙間を防ぐ。
	if (!CanProcessGameplayInput())
		return;

	// Axis2DをCharacterへ渡す。移動方向のWorld変換やAction Lock判定はCharacter側の責務。
	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->Move(Value.Get<FVector2D>());
	}
}

void ABoarPlayerController::Look(const FInputActionValue& Value)
{
	// Camera感度やYaw/Pitch反映はCharacter側へ委譲する。
	if (!CanProcessGameplayInput())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->Look(Value.Get<FVector2D>());
	}
}

void ABoarPlayerController::JumpStarted()
{
	// Jump可能回数、Stun、Gadget使用中などの可否判定はCharacter側で行う。
	if (!CanProcessGameplayInput())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->StartJump();
	}
}

void ABoarPlayerController::JumpCompleted()
{
	// ボタンを離したことだけを通知し、CharacterMovementのJump保持を終了する。
	if (!CanProcessInputRelease())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->StopJump();
	}
}

void ABoarPlayerController::GadgetStarted()
{
	// Cooldownや装備有無、Action LockはGadget/Character側で検証する。
	if (!CanProcessGameplayInput())
		return;

	// Pause・Tutorial停止などから押しっぱなしで復帰した入力では使用を始めない。一度離して押し直す必要がある。
	if (bGadgetPressNeedsRelease)
	{
		UE_LOG(LogREBoarGetch, Log, TEXT("[Input] 復帰前から押されていたガジェット入力のため、使用を開始しません"));
		return;
	}

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		UE_LOG(LogREBoarGetch, Log, TEXT("[Input] ガジェット入力開始"));
		PlayerCharacter->StartGadgetUse();
	}
}

void ABoarPlayerController::GadgetCompleted()
{
	// Canceledもこの関数へBindされるため、フォーカス喪失時にも押下状態を終了できる。
	if (!CanProcessInputRelease())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		UE_LOG(LogREBoarGetch, Log, TEXT("[Input] ガジェット入力終了"));
		PlayerCharacter->StopGadgetUse();
	}
}

void ABoarPlayerController::DashStarted()
{
	// Controllerは入力開始だけを通知し、速度変更とAction StateはCharacterが管理する。
	if (!CanProcessGameplayInput())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->StartDash();
	}
}

void ABoarPlayerController::DashCompleted()
{
	// Completed/Canceledの両方から呼ばれ、Dash速度が残らないよう必ず終了通知する。
	if (!CanProcessInputRelease())
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->StopDash();
	}
}

void ABoarPlayerController::GadgetModifierStarted()
{
	// Face Buttonを通常操作ではなくガジェット選択として解釈する期間を開始する。
	if (!CanProcessGameplayInput())
		return;

	bIsGadgetModifierHeld = true;
}

void ABoarPlayerController::GadgetModifierCompleted()
{
	// Canceled時にもfalseへ戻し、フォーカス復帰後に選択モードが残るのを防ぐ。
	if (!CanProcessInputRelease())
		return;

	bIsGadgetModifierHeld = false;
}

void ABoarPlayerController::SwitchGadgetSlot1()
{
	TrySwitchGadgetSlot(0);
}

void ABoarPlayerController::SwitchGadgetSlot2()
{
	TrySwitchGadgetSlot(1);
}

void ABoarPlayerController::SwitchGadgetSlot3()
{
	TrySwitchGadgetSlot(2);
}

void ABoarPlayerController::SwitchGadgetSlot4()
{
	TrySwitchGadgetSlot(3);
}

void ABoarPlayerController::TrySwitchGadgetSlot(int32 SlotIndex)
{
	// Result中、またはModifierなしのFace Button入力ではガジェットを切り替えない。
	if (!CanProcessGameplayInput())
		return;

	if (!bIsGadgetModifierHeld)
		return;

	if (ABoarPlayerCharacter* PlayerCharacter = GetBoarCharacter())
	{
		PlayerCharacter->SwitchGadgetSlot(SlotIndex);
	}
}

ABoarPlayerCharacter* ABoarPlayerController::GetBoarCharacter() const
{
	// CharacterをメンバにキャッシュするとRespawn/Possess変更時に古い参照が残り得るため、
	// 必要な時点のGetPawn()を毎回Castして常に現在の操作対象を返す。
	return Cast<ABoarPlayerCharacter>(GetPawn());
}

bool ABoarPlayerController::IsCaptureCameraActive() const
{
	return CapturePresentation && CapturePresentation->IsFocusCameraActive();
}

bool ABoarPlayerController::CanProcessGameplayInput() const
{
	// 捕獲カメラ中はPlayerが画面の中心にいないため操作させない。秒数ではなくカメラの再生状態を見て、演出の長さとずれないようにする。
	return CanProcessInputRelease() && !IsCaptureCameraActive();
}

bool ABoarPlayerController::CanProcessInputRelease() const
{
	return !bGameplayInputBlocked && (!UIFlow || !UIFlow->BlocksGameplayInput()) && !bLevelTransitionRequested;
}

void ABoarPlayerController::AddOwnedMappingContext(UInputMappingContext* Context, int32 Priority)
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	auto* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !Context || Subsystem->HasMappingContext(Context))
		return;

	// 追加の時点で押されていたキーは、一度離すまでどのActionにも入れない（押しっぱなしで追加先の操作が誤って始まらない）。
	FModifyContextOptions Options;
	Options.bIgnoreAllPressedKeysUntilRelease = true;
	Subsystem->AddMappingContext(Context, Priority, Options);
	OwnedMappingContexts.AddUnique(Context);
}

void ABoarPlayerController::RemoveOwnedMappingContext(UInputMappingContext* Context)
{
	if (!Context || !OwnedMappingContexts.Remove(Context))
		return;

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (auto* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
	{
		// 外した時点で押されていたキー（停止型Tutorialを閉じた左クリックなど）は、一度離すまで下位のGameplay操作へ渡さない。
		FModifyContextOptions Options;
		Options.bIgnoreAllPressedKeysUntilRelease = true;
		Subsystem->RemoveMappingContext(Context, Options);
	}
}

void ABoarPlayerController::OpenFacilityMenu(bool bArchive)
{
	if (UIFlow)
		UIFlow->OpenFacilityMenu(bArchive);
}

void ABoarPlayerController::InteractWithFacility()
{
	if (!IsValid(this) || bInteractingWithFacility || !CanProcessGameplayInput() || bIsGadgetModifierHeld ||
		!GetWorld() || GetWorld()->GetAuthGameMode<ABoarGameMode>())
		return;

	APawn* PlayerPawn = GetPawn();
	if (!IsValid(PlayerPawn))
		return;

	TGuardValue<bool> Guard(bInteractingWithFacility, true);
	TArray<AActor*> Nearby;
	PlayerPawn->GetOverlappingActors(Nearby);
	AActor* Nearest = nullptr;
	for (AActor* Actor : Nearby)
	{
		const auto* Candidate = IsValid(Actor) ? Cast<IBoarInteractable>(Actor) : nullptr;
		if (!Candidate || !Candidate->CanInteract(this))
			continue;

		// 等距離ならOverlap配列で先に見つけた対象を維持する。
		if (!IsValid(Nearest) || PlayerPawn->GetSquaredDistanceTo(Actor) < PlayerPawn->GetSquaredDistanceTo(Nearest))
			Nearest = Actor;
	}

	// 実行先でLevel遷移やActor破棄が起こり得るため、実行後は候補に触れない。
	if (!IsValid(Nearest) || !IsValid(this) || !IsValid(PlayerPawn) || GetPawn() != PlayerPawn)
		return;

	// 受理された（Menuが開いた・遷移を始めた）ときだけ通知する。範囲外・遷移中などで拒否された入力は操作の成功にしない。
	const bool bMenuBefore = UIFlow && UIFlow->HasOpenMenu();
	const bool bTravelBefore = IsLevelTransitionRequested();
	CastChecked<IBoarInteractable>(Nearest)->Interact(this);
	if (IsValid(this) && ((!bMenuBefore && UIFlow && UIFlow->HasOpenMenu()) || (!bTravelBefore && IsLevelTransitionRequested())))
		OnFacilityInteractionAccepted.Broadcast();
}

void ABoarPlayerController::OpenArchiveDisplaySelection()
{
	if (UIFlow)
		UIFlow->OpenArchiveDisplaySelection();
}

void ABoarPlayerController::CloseArchiveDisplaySelection()
{
	if (UIFlow)
		UIFlow->CloseArchiveDisplaySelection();
}

void ABoarPlayerController::CloseFacilityMenuInput()
{
	if (UIFlow)
		UIFlow->CloseFacilityMenuInput();
}

bool ABoarPlayerController::IsPauseMenuOpen() const
{
	return UIFlow && UIFlow->IsPauseMenuOpen();
}

// ゲーム入力の機器だけを記録し、処理は通常どおり親へ渡します（Gameplayの入力挙動は変えません）。
bool ABoarPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	NotifyInputDevice(Params.Key.IsGamepadKey());

	// 押下済みキーを捨てた後は、使用ボタンの新しい押下か解放を受け取ってから使用開始を受け付ける。
	// Repeat（押し続け）は押しっぱなしのまま復帰した入力なので解除しない。Enhanced Inputの評価より先に判定する。
	if (bGadgetPressNeedsRelease && (Params.Event == IE_Pressed || Params.Event == IE_Released) && IsGadgetKey(Params.Key))
		bGadgetPressNeedsRelease = false;

	return Super::InputKey(Params);
}

void ABoarPlayerController::FlushPressedKeys()
{
	Super::FlushPressedKeys();
	bGadgetPressNeedsRelease = true;
}

bool ABoarPlayerController::IsGadgetKey(const FKey& Key) const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const auto* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return Subsystem && GadgetAction && Subsystem->QueryKeysMappedToAction(GadgetAction).Contains(Key);
}

void ABoarPlayerController::NotifyInputDevice(bool bGamepad)
{
	if (bLastInputGamepad == bGamepad)
		return;

	bLastInputGamepad = bGamepad;
	OnInputDeviceChanged.Broadcast(bGamepad);
}

void ABoarPlayerController::GetInputDisplayContexts(TArray<const UInputMappingContext*>& OutContexts) const
{
	// BoarInputPriorityの高い順（UI > Facility > Global > Default）。現在有効なContextの割り当てを先に見せる。
	const UInputMappingContext* const Known[] = {UIMappingContext, FacilityMappingContext, GlobalMappingContext, DefaultMappingContext};

	TArray<const UInputMappingContext*> Inactive;
	for (const UInputMappingContext* Context : Known)
	{
		if (!Context)
			continue;
		const bool bActive = OwnedMappingContexts.Contains(Context);
		(bActive ? OutContexts : Inactive).AddUnique(Context);
	}

	OutContexts.Append(Inactive);
}
