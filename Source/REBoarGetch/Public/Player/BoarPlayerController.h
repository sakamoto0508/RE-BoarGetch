#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "Components/SlateWrapperTypes.h"
#include "BoarPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UBoarHUDWidget;
class AGameModeBase;
class UBoarResultWidget;
class UBoarGameOverWidget;
class UBoarPauseWidget;
class UBoarLoadoutWidget;
class UBoarSettingsWidget;
class UBoarConfirmationWidget;
class UBoarEncyclopediaWidget;
class UUserWidget;
class UWidget;
class UHealthComponent;
class UGadgetComponent;
class ABoarPlayerCharacter;
struct FStageRunData;

/** 最後に使った入力機器（ゲームパッドかどうか）が変わった通知。UIの操作表記の切り替えに使います。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBoarInputDeviceChanged, bool /*bGamepad*/);

// ローカルプレイヤーの入力と画面UIを仲介するControllerです。
// Enhanced InputのActionを受け取り、実際の移動・ジャンプ・ガジェット処理は
// Possess中のABoarPlayerCharacterへ委譲します。また、Character/GameModeの変更通知を
// HUDへ中継し、ステージクリア時だけゲーム入力からResult UI入力へ切り替えます。
// ダメージ計算や捕獲条件などのゲームルールは、このクラスでは扱いません。
/** ローカルプレイヤーのEnhanced Inputと画面操作を仲介する。 */
UCLASS()
class REBOARGETCH_API ABoarPlayerController : public APlayerController
{
	GENERATED_BODY()

	/** 直近の入力がゲームパッドだったか。 */
	bool bLastInputGamepad = false;

public:
	ABoarPlayerController();
	/** 捕獲の見た目・音・カメラ演出を担当するコンポーネント。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class UCapturePresentationComponent> CapturePresentation;
	/** Stage読み込み後からGameplay開始までのステージ開始演出（全景・転送・TPS復帰）です。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class UStageIntroductionPresentationComponent> StageIntroductionPresentation;
	/** タイトル・ステージからロビーへ着いたときのプレイヤー転送・実体化演出です（ステージ進行の無いLevelでだけ動きます）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class ULobbyArrivalPresentationComponent> LobbyArrivalPresentation;
	/** ステージクリア確定後からResult表示までの勝利演出です。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class UStageClearPresentationComponent> StageClearPresentation;
	/** GameOver確定（HP0）後からGameOver UI表示までのダウン演出です。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class UGameOverPresentationComponent> GameOverPresentation;
	/** 常時表示HUDの生成と、Character・GameModeの変更通知のHUDへの中継を担当します。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="UI")
	TObjectPtr<class UBoarHUDPresenterComponent> HUDPresenter;
	/** ボアレーダー使用中の頭上波形HUD・電子ビープ・端末の発光です（装備中のレーダーの通知を購読するだけで、探知はしません）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<class UBoarRadarPresentationComponent> RadarPresentation;
	/** 通常TPSカメラのACF Requestを所有します（ACF無効・Preset未設定ならSpringArmカメラのまま）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera")
	TObjectPtr<class UBoarGameplayCameraComponent> GameplayCamera;
	/**
	 * チュートリアルの表示要求・表示待ち・表示中を管理します（表示とGameplay停止は持ちません）。
	 * Level内の寿命なのでControllerに持たせ、確認済み・完了済みの正本はGameInstanceのSaveGameに置きます。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tutorial")
	TObjectPtr<class UBoarTutorialComponent> Tutorial;
	/**
	 * チュートリアルの表示側です。表示要求を受けてWidgetを出し、停止型ならUIFlowへ停止理由を要求し、確認入力・時間経過で終了を返します。
	 * 確認済みの保存や表示の要否はTutorialが、停止・入力モードはUIFlowが決めます。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tutorial")
	TObjectPtr<class UBoarTutorialPresenterComponent> TutorialPresenter;
	/**
	 * Stage 1 の初見チュートリアルの接続役です。Gameplay・UIの通知を受けて、どの説明を要求するかだけを決めます。
	 * 対象のStage（StageId一致）とLobby（Clear報酬の説明）以外では何もしません。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tutorial")
	TObjectPtr<class UBoarStage01TutorialComponent> Stage01Tutorial;
	/**
	 * Gadget Lab・ガジェットの専用Test Levelの初見チュートリアルの接続役です（Lobbyでは研究所入口の目印だけ）。
	 * 解放・装備・Test対象の選択・試用の通知を受けて、どの説明を要求するかだけを決めます。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tutorial")
	TObjectPtr<class UBoarGadgetLabTutorialComponent> GadgetLabTutorial;
	/** 最後のキー入力がゲームパッドだったか。UIの操作表記（PlayStation式／キーボード）の切り替えにだけ使い、入力処理は変えません。 */
	UFUNCTION(BlueprintPure, Category = "Input")
	bool WasLastInputGamepad() const { return bLastInputGamepad; }

	/** UI側（UI Only入力中のWidget）で受けた入力機器を記録します。 */
	void NotifyInputDevice(bool bGamepad);
	/** 入力機器が変わった通知（変わったときだけ）。 */
	FOnBoarInputDeviceChanged OnInputDeviceChanged;
	/** 施設のInteractが受理された通知（Menuを開いた・遷移を始めた）。押しただけ・拒否された操作では通知しません。 */
	FSimpleMulticastDelegate OnFacilityInteractionAccepted;
	/**
	 * 操作の表記に使うMapping Contextを、有効なもの→優先度の高いものの順に返します。
	 * Pause中に外れているGameplay用Contextも含めるので、Pause中でも通常操作の説明に使えます。
	 */
	void GetInputDisplayContexts(TArray<const UInputMappingContext*>& OutContexts) const;
	/** Stage進行・到着演出などによるGameplay入力の停止中か（Menuによる停止は含みません）。 */
	bool IsGameplayInputBlocked() const { return bGameplayInputBlocked; }
	/** Level遷移を要求済みか。 */
	bool IsLevelTransitionRequested() const { return bLevelTransitionRequested; }
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	/** 押下済みキーを捨てたら、ガジェットの使用ボタンは新しく押すまで使用を開始しません。 */
	virtual void FlushPressedKeys() override;
	/** 勝利演出中に通常HUDを隠します。 */
	void SetPlayerHUDHidden(bool bHideHUD);
	/** GameOver演出中に通常HUDをフェードアウトします（1で元に戻ります）。 */
	void SetPlayerHUDOpacity(float Opacity);
	/** ステージ外の端末から開く専用の入口。既存のWidget・セーブの実装を再利用する。 */
	void OpenFacilityMenu(bool bArchive);
	void OpenArchiveDisplaySelection();

	UFUNCTION()
	void CloseArchiveDisplaySelection();

	/** ステージクリア時に操作を停止し、リザルト画面を表示します。 */
	/** bSaveSucceededがfalseなら、Resultに保存失敗の警告と再試行・保存せず戻るの操作を出します。 */
	void HandleStageCleared(const FStageRunData& Run, int32 TargetCount, bool bSaveSucceeded = true);
	/** Result表示後の再試行で保存できたときにGameModeから呼ばれます。 */
	void HandleClearSaveRecovered();
	/** 終了演出からUIまでゲーム入力を遮断します（Stage進行による入力禁止。メニュー表示による禁止はUIFlowが管理します）。 */
	void SetStageInputBlocked(bool bBlocked);

	/** 捕獲Orbitカメラの再生中か。この間はGameplay入力を受け付けず、Playerは接触ダメージを受けません。 */
	bool IsCaptureCameraActive() const;
	/** ローカルメニューの入力状態を管理するUIFlow。ステージ選択画面などActor側のUIもここへ入力管理を委ねます。 */
	class UBoarUIFlowComponent* GetUIFlow() const { return UIFlow; }
	/**	 ステージクリア失敗時に操作を停止し、ゲームオーバー画面を表示します。 */
	void HandleStageGameOver();
	void HandleStageInitializationFailed(const FText& Reason);
	/** Lobby復帰先の判定です。設定済みのLobbyLevelを優先し、未設定なら実在するDefaultMapだけを返します。どちらも無効なら空です。 */
	static TSoftObjectPtr<UWorld> ResolveLobbyLevel(const TSoftObjectPtr<UWorld>& Configured, const FSoftObjectPath& DefaultMap);
	/**
	 * 生成するHUDのClassを選びます。ガジェット試用の施設（試用装備あり）ではGadgetTestHUDClassを、それ以外はPlayerHUDClassを使います。
	 * GadgetTestHUDClassが未設定なら、試用の施設でもPlayerHUDClassのままです。
	 */
	static TSubclassOf<UBoarHUDWidget> SelectHUDWidgetClass(const AGameModeBase* GameMode,
		TSubclassOf<UBoarHUDWidget> PlayerHUDClass, TSubclassOf<UBoarHUDWidget> GadgetTestHUDClass);
	/** このControllerのLobby復帰先です。LobbyLevel未設定ならGameDefaultMapを使い、設定不足をErrorで1回だけ報告します。 */
	TSoftObjectPtr<UWorld> GetLobbyLevel() const;
	/**
	 * 今いるWorldがLobbyか（設定済みのLobbyLevelと同じLevelか）です。Stage・図鑑・ガジェット試用の施設では常にfalseです。
	 * LobbyのGameModeは施設用のGameMode（ABoarFacilityGameMode）ではないため、GameModeの型でLobbyを見分けないでください。
	 */
	bool IsInLobbyLevel() const;
	/** このControllerが操作するPlayerのジャンプ回数の上限です（0は制限なし）。 */
	int32 GetMaxJumpCountLimit() const { return MaxJumpCountLimit; }
	/** GameOverまたは初期化失敗から、現在のLevelを読み直して再挑戦する。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Stage")
	void RetryStage();

	/** ポーズ画面を開き、ゲーム入力を遮断します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void OpenPauseMenu();

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void TogglePauseMenu();

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void OpenLoadoutMenu();

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void CloseLoadoutMenu();

	UFUNCTION()
	void HandleMenuBack();

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void OpenSettingsMenu(UUserWidget* ParentMenu, UWidget* ReturnFocus);

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void CloseSettingsMenu();

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void OpenEncyclopedia(UUserWidget* ParentMenu, UWidget* ReturnFocus);

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void CloseEncyclopedia();

	void CloseEncyclopediaFrom(UUserWidget* ParentMenu);
	/** ポーズ画面を閉じてゲーム入力へ戻す。*/
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void ResumeFromPause();

	/** ポーズ画面からLobby退出確認を開きます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI")
	void LeaveStageFromPause();

	/** ポーズメニューが開いているかどうかを返します。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|UI")
	bool IsPauseMenuOpen() const;

protected:
	/** 入力Mapping Contextをローカルプレイヤーへ登録します。 */
	virtual void BeginPlay() override;
	/** PossessしたプレイヤーのHP変更通知をHUDへ接続します。 */
	virtual void OnPossess(APawn* InPawn) override;
	/** Possess解除時に、HUDの購読を解除して離れたCharacterの通知を受け取らないようにします。 */
	virtual void OnUnPossess() override;
	/** PlayerController終了時にHUD用イベント購読を解除します。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 設定済みInput ActionをEnhanced Input Componentへ登録します。未設定Actionは安全に無視します。 */
	virtual void SetupInputComponent() override;

private:
	/** Stage初期化に失敗した状態です。専用画面は出さず、理由はErrorログだけで報告します。 */
	bool bInitializationFailed = false;
	/** GameOver画面を表示できなかった（クラス未設定・必須ボタン欠落）状態です。Errorの重複出力を防ぎます。 */
	bool bGameOverUIUnavailable = false;
	/** LobbyLevel未設定の報告済みフラグです。 */
	mutable bool bLobbyLevelFallbackReported = false;
	friend class UBoarUIFlowComponent;
	friend class FCaptureCameraInputLockTest;
	friend class FBoarFacilityInteractionTest;
	friend class FBoarControlsMenuFlowTest;
	friend class FBoarStage01TutorialTest;
	friend class FBoarLobbyDetectionTest;
	friend class FBoarRadarHoldLifecycleTest;

	/**
	 * 押下済みキーを捨てた（Pause・Tutorial停止・入力停止からの復帰、Level開始など）後、ガジェットの使用ボタンが
	 * 新しく押される（または一度離される）までガジェット使用を開始しないためのフラグです。
	 * Gamepadのボタンは押し続けるとRepeat入力で押下状態へ戻るため、押しっぱなしのまま復帰した入力を新規押下と区別します。
	 */
	bool bGadgetPressNeedsRelease = false;
	/** KeyがIA_Gadgetに割り当てられているか（現在のMapping）。 */
	bool IsGadgetKey(const FKey& Key) const;

	/** 画面遷移とメニューの入力モードを担当するコンポーネント。 */
	UPROPERTY(Transient)
	TObjectPtr<class UBoarUIFlowComponent> UIFlow;

	/** 展示枠を編集する画面のWidgetクラス。 */
	UPROPERTY(EditDefaultsOnly,Category="UI")
	TSubclassOf<class UBoarArchiveSelectionWidget> ArchiveSelectionWidgetClass;

	/** 施設の共通Interactを受け取る入力Action。 */
	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> InteractAction;

	/** 施設で有効にする入力Mapping Context。 */
	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputMappingContext> FacilityMappingContext;

	/** UI生成やDelegateから同じ入力処理へ同期的に再入するのを防ぎます。 */
	bool bInteractingWithFacility = false;

	void InteractWithFacility();
	void CloseFacilityMenuInput();

	/** 図鑑を表示するWidgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarEncyclopediaWidget> EncyclopediaWidgetClass;

	/** ロビーへ戻る操作を承認する確認Widgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarConfirmationWidget> LobbyExitConfirmationClass;

	UFUNCTION()
	void ResolveLobbyExit(bool bConfirmed);

	void RemoveLobbyExitConfirmation();

	/** 音量等の設定を表示するWidgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarSettingsWidget> SettingsWidgetClass;

	/** 設定画面から開く操作一覧（Titleと同じWBP_Controls_CRT）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<class UBoarControlsWidget> ControlsWidgetClass;

	/** ガジェット装備を編集するWidgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarLoadoutWidget> LoadoutWidgetClass;

	/** ポーズメニューWidget Blueprintクラスです。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarPauseWidget> PauseWidgetClass;

	/** ゲームオーバー画面Widget Blueprintクラスです。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarGameOverWidget> GameOverWidgetClass;

	/**	 現在表示中のゲームオーバーWidgetです。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarGameOverWidget> GameOverWidget;

	/** ゲームプレイ中に常時表示するHUD Widget Blueprintクラスです。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarHUDWidget> PlayerHUDWidgetClass;

	/**
	 * ガジェット試用の施設で使うHUD Widget Blueprintクラスです。試用中の装備をステージと同じ4方向の装備HUDで見せるために、
	 * 施設用のHUD（PlayerHUDWidgetClass）の代わりに使います。未設定ならPlayerHUDWidgetClassを使います。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBoarHUDWidget> GadgetTestHUDWidgetClass;

	/** ローカルControllerにHUDを一度だけ生成し、初期値の反映とイベント購読を行います（実体はHUDPresenter）。 */
	void CreatePlayerHUD();

public:
private:

	/** Level開始時にリザルト画面で設定した入力ロックを解除します。 */
	void RestoreGameplayInputState();

	/** ステージクリア時に表示するWidget Blueprintクラスです。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|UI")
	TSubclassOf<UBoarResultWidget> ResultWidgetClass;

	/** 現在表示中のリザルトWidgetです。多重生成防止にも使用します。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarResultWidget> ResultWidget;

	/** このControllerが操作するPlayerのジャンプ可能回数の上限です。0なら制限しません（Lobbyは1で二段ジャンプを禁止）。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Movement", meta = (ClampMin = "0"))
	int32 MaxJumpCountLimit = 0;

	/** リザルト終了時・Pauseから戻るLobby Levelです。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|UI")
	TSoftObjectPtr<UWorld> LobbyLevel;

	friend class ULobbyArrivalPresentationComponent;
	/** 到着演出の取得分だけを加減し、ステージの要求と合わせて入力に反映します。 */
	void ChangeArrivalInputLock(bool bAcquire);
	void RefreshGameplayInputBlock();
	/** ステージからの入力停止要求。到着演出が終了しても維持します。 */
	bool bStageInputRequested = false;
	/** 同時に入力を止めている到着演出の数。 */
	int32 ArrivalInputLocks = 0;
	/** Result表示中にEnhanced Inputの各入口を遮断するフラグです。 */
	bool bGameplayInputBlocked = false;

	/** 任意入力の連打による複数OpenLevel要求を防ぎます。 */
	bool bLevelTransitionRequested = false;
	/** Gameplay入力を新しく受け付けられるか。 */
	bool CanProcessGameplayInput() const;
	/** ボタンを離した通知を処理できるか。捕獲カメラ中も処理し、ダッシュなどの押下状態を残しません。 */
	bool CanProcessInputRelease() const;
	void AddOwnedMappingContext(UInputMappingContext* Context, int32 Priority);
	void RemoveOwnedMappingContext(UInputMappingContext* Context);

	/** このControllerが追加し解除責任を持つMapping Context一覧。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputMappingContext>> OwnedMappingContexts;

	/** プレイ中と施設で共通使用するMapping Context。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> GlobalMappingContext;

	/** メニューのナビゲーション操作を有効にするMapping Context。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> UIMappingContext;

	UFUNCTION()
	void ReturnToLobby();

	/** Resultの［再試行］から呼ばれ、GameModeでClear時の保存を再試行します。 */
	UFUNCTION()
	void HandleSaveRetryRequested();

	/** BeginPlay時にPriority 0で登録するMapping Contextです。Controller Blueprintで設定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** 移動入力（Axis2D） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> MoveAction;

	/** カメラ入力(Axis2D) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> LookAction;

	/** ジャンプ入力（Digital） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> JumpAction;

	/** ガジェット入力（Digital） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetAction;

	/** ダッシュ入力（Digital/Hold） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> DashAction;

	/** ガジェット切替モディファイア入力（R1想定） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetModifierAction;

	/** ガジェットスロット1入力（□想定） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetSlot1Action;

	/** ガジェットスロット2入力（△想定） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetSlot2Action;

	/** ガジェットスロット3入力（○想定） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetSlot3Action;

	/** ガジェットスロット4入力（×想定） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> GadgetSlot4Action;

	/** ポーズ入力（Digital） */
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Input",meta=(AllowPrivateAccess="true"))
	TObjectPtr<UInputAction> PauseAction;

	/** 開いている画面を戻る操作の入力Action。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> UIBackAction;

	/**
	 * 移動入力を受け取る。
	 */
	void Move(const FInputActionValue& Value);

	/**
	 * カメラ入力を受け取る。
	 */
	void Look(const FInputActionValue& Value);

	/**
	 * ジャンプ開始入力を受け取る。
	 */
	void JumpStarted();

	/**
	 * ジャンプ終了入力を受け取る。
	 */
	void JumpCompleted();

	/**
	 * ガジェット使用開始入力を受け取る。
	 */
	void GadgetStarted();

	/**
	 * ガジェット使用終了入力を受け取る。
	 */
	void GadgetCompleted();

	/**
	 * ダッシュ開始入力を受け取る。
	 */
	void DashStarted();

	/**
	 * ダッシュ終了入力を受け取る。
	 */
	void DashCompleted();

	/** ガジェット切替モディファイアを押下状態にします。 */
	void GadgetModifierStarted();
	/** ガジェット切替モディファイアを解除状態にします。 */
	void GadgetModifierCompleted();
	/** モディファイア押下中であればスロット1へ切り替えます。 */
	void SwitchGadgetSlot1();
	/** モディファイア押下中であればスロット2へ切り替えます。 */
	void SwitchGadgetSlot2();
	/** モディファイア押下中であればスロット3へ切り替えます。 */
	void SwitchGadgetSlot3();
	/** モディファイア押下中であればスロット4へ切り替えます。 */
	void SwitchGadgetSlot4();
	/** 切替条件を満たす場合に指定スロットへの変更をCharacterへ依頼します。 */
	void TrySwitchGadgetSlot(int32 SlotIndex);

	/** 現在Possess中のPawnをBoarPlayerCharacterとして取得します。キャッシュせずPossess変更へ追従します。 */
	ABoarPlayerCharacter* GetBoarCharacter() const;

	/** ガジェット切替モディファイアを押している間だけtrueになります。 */
	bool bIsGadgetModifierHeld = false;
};
