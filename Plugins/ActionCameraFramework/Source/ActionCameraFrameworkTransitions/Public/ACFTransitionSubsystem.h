#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "ACFTransitionSubsystem.generated.h"

class APlayerController;
class UAudioComponent;
class FACFTransitionView;
class UACFTransitionPreset;
class UTexture;
class UTexture2D;
class UWorld;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FACFOnTransitionEvent, FACFTransitionHandle, Handle, EACFTransitionEvent, Event);
DECLARE_MULTICAST_DELEGATE_TwoParams(FACFOnTransitionEventNative, FACFTransitionHandle /*Handle*/, EACFTransitionEvent /*Event*/);

/**
 * 画面とレベルの遷移（README の Transition の章）。
 *
 * GameInstance が持つので、マップのロードをまたいで生き続ける。ゲームの Viewport にオーバーレイの Widget を1つ描き（ゲームの
 * UMG より上。Viewport とその Widget はマップのロードで破棄されない）、Transition を1つずつ再生する:
 *
 *  - PlayClose / PlayOpen: 画面 → 覆った状態 / 覆った状態 → 画面（画面のフェード、ワープ、カメラのカット、Game Over など）。
 *  - PlayLevelTransition: Close → Covered（ゲームがロードする: OpenLevel、ストリーミング、ゲーム独自のステージの仕組み）→ 新しい
 *    World の準備完了 → Open。サブシステムがロードするのは、レベル名があり bManualLoad がオフのときだけ（そのときは Covered の後、
 *    Covered を受け取った側の要求を適用してから OpenLevel を呼ぶ）。ロードは PreLoadMap / PostLoadMapWithWorld で追う。
 *    bManualLoad のとき（ゲームがロードを持つ。レベル名があっても開かない）は NotifyLoadStarted / NotifyLoadCompleted で追う。
 *
 * どのハンドルも、終了イベント（Finished、Failed、Cancelled、Interrupted）でちょうど1回終わる。Started を送ったハンドルには必ず
 * 1回届く。イベントは同期的に送る（OnTransitionEventNative、次に OnTransitionEvent）。再入（README「イベントと再入」の章）:
 * イベントを送っている間の Play* の要求は、そのイベントの中では適用しない。待たせておき、イベントを送った処理が自分の状態の
 * 変更を終えたらすぐ、要求した順に、それぞれの Concurrency で適用する（キューの Transition を始める前）。Cancel / Skip /
 * ClearScreen / Notify* は、受け取る側からでもすぐに効く。ClearScreen はそれより前に要求された全て（待っている要求も）を
 * Cancel する。その Cancelled を受け取った側の要求は、画面を空けた後で始まる。画面が空いたらオーバーレイを外す
 * （Material Instance とキャプチャを解放する）。失敗・時間切れのレベル遷移は、覆ったままにせず画面を開く。
 * カメラの要求は要らず、カメラの Core も使わない。
 */
UCLASS()
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API UACFTransitionSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	UACFTransitionSubsystem();

	/** World の GameInstance のサブシステム（Editor の World・GameInstance が無いときは nullptr）。 */
	static UACFTransitionSubsystem* Get(const UObject* WorldContextObject);

	// -- Play

	/** 画面 → 覆った状態。bHoldWhenCovered（既定）なら、Finished の後も画面を覆ったままにする。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (AutoCreateRefTerm = "Options"))
	FACFTransitionHandle PlayClose(const FACFTransitionSettings& Settings, const FACFTransitionOptions& Options);

	/** 覆った状態 → 画面。何も覆っていない画面なら、完全に覆った状態から Open を始める。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (AutoCreateRefTerm = "Options"))
	FACFTransitionHandle PlayOpen(const FACFTransitionSettings& Settings, const FACFTransitionOptions& Options);

	/** プリセットの Close か Open を再生する。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (AutoCreateRefTerm = "Options"))
	FACFTransitionHandle PlayPreset(const UACFTransitionPreset* Preset, EACFTransitionPhase Phase, const FACFTransitionOptions& Options);

	/**
	 * Close → 覆った状態 → （ロード）→ World の準備完了 → Open。LevelName（任意）を指定すると、画面が覆われたら
	 * OpenLevel(LevelName, TravelOptions) を呼ぶ。指定しなければ、ゲームが Covered（OnTransitionEvent）を受けてロードする。
	 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (AutoCreateRefTerm = "Options,TravelOptions"))
	FACFTransitionHandle PlayLevelTransition(const FACFTransitionSettings& Close, const FACFTransitionSettings& Open, const FACFTransitionOptions& Options, FName LevelName, const FString& TravelOptions);

	/** プリセットの Close と Open で PlayLevelTransition する。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (AutoCreateRefTerm = "Options,TravelOptions"))
	FACFTransitionHandle PlayLevelTransitionPreset(const UACFTransitionPreset* Preset, const FACFTransitionOptions& Options, FName LevelName, const FString& TravelOptions);

	/** 1つのハンドルで Close と Open を再生する。プレビューは、Viewport が空いていて何も再生していないときだけ始まる。 */
	FACFTransitionHandle PlayPreview(const FACFTransitionSettings& Close, const FACFTransitionSettings& Open, float HoldSeconds);

	// -- Control

	/** 再生中・キューにある Transition を Cancelled で終える。bClearScreen ならすぐにオーバーレイを外す（そうでなければ画面は
	 *  今の表示のまま。覆った画面は Open か ClearScreen まで覆ったまま）。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool Cancel(FACFTransitionHandle Handle, bool bClearScreen = true);

	/** Transition の今の段階を終わりまで飛ばす（Close は覆った状態になり、Open は終わる）。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool Skip(FACFTransitionHandle Handle);

	/** 全て（再生中とキュー）を Cancel してオーバーレイを外す。画面が見える状態になる。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	void ClearScreen();

	/** bManualLoad のレベル遷移で、ゲームがロードを始めたことを伝える（LoadStarted を送る）。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool NotifyLoadStarted(FACFTransitionHandle Handle);

	/** bManualLoad のレベル遷移で、内容のロードが終わったことを伝える。World の準備ができたら Open を始める。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool NotifyLoadCompleted(FACFTransitionHandle Handle);

	/** bWaitForReadySignal のレベル遷移で、新しい World の準備ができたことを伝える（Handle が無効なら GameInstance のどの
	 *  ハンドルにも効くので、Level Script はハンドルを知らなくても呼べる）。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool NotifyWorldReady(FACFTransitionHandle Handle);

	/** ロードの失敗を伝える（Transition は画面を開き、Failed で終わる）。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition")
	bool NotifyLoadFailed(FACFTransitionHandle Handle);

	/** 演出を1つ、指定の Coverage で止めて表示する（ハンドルは無い。プレビュー・スクリーンショット・GPU の計測用）。
	 *  再生中のものは置き換えず、Transition が動いている間は false を返す。ClearScreen で消える。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition|Debug")
	bool ShowStill(const FACFTransitionSettings& Settings, EACFTransitionPhase Phase, float Coverage);

	// -- Query

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	EACFTransitionScreenState GetScreenState() const;

	/** 0 = 画面が見える 〜 1 = 完全に覆われている（今描いているもの）。 */
	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	float GetCoverage() const { return Coverage; }

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	bool IsCovered() const { return Coverage >= 1.f && bOverlayAttached; }

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	bool IsTransitionActive() const;

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	FACFTransitionHandle GetActiveHandle() const;

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	FACFTransitionInfo GetTransitionInfo(FACFTransitionHandle Handle) const;

	/** 再生中のものを待っている、キューの Transition（Concurrency が Queue のもの）。 */
	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	int32 GetQueueLength() const { return Queue.Num(); }

	/** 全てのハンドルの全てのイベント。 */
	UPROPERTY(BlueprintAssignable, Category = "ACF|Transition")
	FACFOnTransitionEvent OnTransitionEvent;

	/** 全てのハンドルの全てのイベント（C++ 用。OnTransitionEvent より先に呼ばれる）。 */
	FACFOnTransitionEventNative OnTransitionEventNative;

	// -- テスト・デバッグ用
	bool IsOverlayAttached() const { return bOverlayAttached; }
	bool HasView() const { return View.IsValid(); }
	bool HasCapture() const { return Capture != nullptr; }
	/** GPU キャプチャを要求し、Close がそれを待っているか（README「キャプチャ」の章）。 */
	bool IsCapturePending() const { return PendingCapture.IsValid(); }
	/** 直前の Close がキャプチャを待ったフレーム数と、同期の読み戻し（またはキャプチャ無し）になったか。 */
	int32 GetLastCaptureWaitFrames() const { return LastCaptureWaitFrames; }
	bool DidLastCaptureFallBack() const { return bLastCaptureFellBack; }
	/** -1 = キャプチャの要求が無い。それ以外は、待っている要求の FACFTransitionGpuCapture::EState（テスト用）。 */
	int32 GetPendingCaptureState() const;
	FACFTransitionView* GetView() const { return View.Get(); }
	/** イベントの受け取り側が出した、今の処理を待っている Play* の要求の数（クラスのコメントを参照）。 */
	int32 GetWaitingRequestCount() const { return Incoming.Num() + (Starting.IsSet() ? 1 : 0); }
	/** イベントを送っている（受け取る側が動いている）間は true。 */
	bool IsSendingEvent() const { return DispatchDepth > 0; }
	/** このサブシステムが今、移動・視点の入力を無視させている PlayerController の数。 */
	int32 GetLockedControllerCount() const { return LockedControllers.Num(); }
	/** このサブシステムが止める予定の（SoundStop が PlayToEnd 以外の）音のうち、まだ鳴っているものの数。テスト・デバッグ用。 */
	int32 GetTrackedSoundCount() const;
	/** 直前の Tick にかかった CPU の秒数（このサブシステムの分だけ）。 */
	double GetLastTickSeconds() const { return LastTickSeconds; }
	/** Transition を DeltaSeconds だけ進める（テストは時間を明示的に進める）。 */
	void AdvanceForTest(float DeltaSeconds) { TickTransitions(DeltaSeconds); }

	// USubsystem の実装
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// UObject: 再生中・開始中・待機中・キューにある要求の UObject を GC に伝える（FRequest はリフレクションされないため）。
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }
	virtual TStatId GetStatId() const override;
	virtual UWorld* GetTickableGameObjectWorld() const override;

private:
	enum class EStage : uint8
	{
		None,
		Closing,
		CoveredWait,      // 覆った状態。CoveredFrames 回の表示を待っている
		PreviewHold,      // プレビュー: 今の World で決まった時間だけ覆ったままにする
		WaitingForLoad,   // レベル遷移: 覆った状態で、ゲームがまだロードを始めていない
		Loading,          // レベル遷移: PreLoadMap / NotifyLoadStarted を受けた
		WaitingWorld,     // レベル遷移: ロード済み。BeginPlay・フレーム数・準備完了の合図を待っている
		Opening,
	};

	/** 要求された Transition 1つ分。 */
	struct FRequest
	{
		/** この要求のハンドル。 */
		FACFTransitionHandle Handle;
		/** Close・Open・レベル遷移・プレビューのどれか。 */
		EACFTransitionKind Kind = EACFTransitionKind::Close;
		/** Close の見た目。 */
		FACFTransitionSettings Close;
		/** Open の見た目。 */
		FACFTransitionSettings Open;
		/** 再生のしかた。 */
		FACFTransitionOptions Options;
		/** レベル遷移で開くレベル名（None ならゲームがロードする）。 */
		FName LevelName;
		/** OpenLevel に渡すオプション。 */
		FString TravelOptions;
		/** プレビューで覆ったままにする秒数。 */
		float PreviewHoldSeconds = 0.f;
		/** このハンドルが最後に送ったイベント。 */
		EACFTransitionEvent LastEvent = EACFTransitionEvent::Started;
	};

	FACFTransitionHandle Submit(FRequest&& Request);
	void Admit(FRequest&& Request);
	void Settle(bool bStartQueued);
	void Start(FRequest&& Request);
	void Broadcast(FACFTransitionHandle Handle, EACFTransitionEvent Event);
	void SkipPendingCapture();
	void TickTransitions(float DeltaSeconds);
	void Emit(FRequest& Request, EACFTransitionEvent Event);
	void EmitDeferred(FACFTransitionHandle Handle, EACFTransitionEvent Event);
	void EndActive(EACFTransitionEvent Terminal);
	void StartNextQueued();
	void BeginOpening(bool bFailed);
	void EnterCovered();
	void SetStage(EStage NewStage);
	void UpdateView();
	void AttachOverlay();
	void DetachOverlay();
	void ReleaseCapture();
	void StartCapture();
	bool ResolvePendingCapture();
	void ApplyInputLock(bool bLock);
	float GetTimeoutSeconds() const;
	const FACFTransitionSettings& CurrentSettings() const;
	UWorld* GetGameWorld() const;

	void HandlePreLoadMap(const FString& MapName);
	void HandlePostLoadMap(UWorld* World);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
	void HandleNetworkFailure(UWorld* World, class UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);

	/** 再生中の要求。以下の要求に含まれる UObject は全て AddReferencedObjects で GC に伝える。 */
	TOptional<FRequest> Active;
	/** 再生中のものを待っている要求（Concurrency が Queue）。 */
	TArray<FRequest> Queue;
	/** まだ適用していない Play* の要求（イベントを送っている間に出されたもの）。古い順。 */
	TArray<FRequest> Incoming;
	/** 中断されたハンドルが終了イベントを送っている間の、Interrupt の要求。 */
	TOptional<FRequest> Starting;
	/** 開始中の要求が、その間に Cancel されたか。 */
	bool bStartingCancelled = false;
	/** イベントの受け取り側が動いている入れ子の深さ（0 より大きい間は受け取り側の実行中）。 */
	int32 DispatchDepth = 0;
	/** Incoming の要求を適用している最中か。 */
	bool bSettling = false;
	/** これから送るイベント。 */
	TArray<TPair<FACFTransitionHandle, EACFTransitionEvent>> PendingEvents;
	/** 終わったハンドルの終了イベント（数に上限あり）。 */
	TMap<FACFTransitionHandle, EACFTransitionEvent> FinishedEvents;

	/** 再生中の要求の進み具合。 */
	EStage Stage = EStage::None;
	/** 今の段階に入ってからの秒数。 */
	float PhaseTime = 0.f;
	/** 今の段階が始まったときの線形の進み具合（中断の後でもつながるように）。 */
	float PhaseStartAlpha = 0.f;
	/** Transition が始まってからの秒数（アニメーションする細部に使う）。 */
	float EffectTime = 0.f;
	/** 覆ったまま待った秒数（時間切れの判定に使う）。 */
	float StageWait = 0.f;
	/** 覆った状態を最初に表示したフレームの番号（0 は未表示）。 */
	uint64 CoveredFrame = 0;
	/** ロード後に新しい World が進めたフレーム数。 */
	int32 WorldFramesSinceLoad = 0;
	/** NotifyWorldReady による準備完了の合図を受けたか。 */
	bool bReadySignal = false;
	/** ロードが失敗したか。 */
	bool bLoadFailed = false;
	/** 失敗の後で画面を開いている最中か。 */
	bool bOpeningAfterFailure = false;
	/** このサブシステムが OpenLevel を呼んだか。 */
	bool bLevelOpened = false;

	/** 今描いている Coverage（0 = 画面が見える 〜 1 = 完全に覆われている）。 */
	float Coverage = 0.f;
	/** 今描いている段階（Close か Open か）。 */
	EACFTransitionPhase DrawPhase = EACFTransitionPhase::Close;
	/** オーバーレイが描くもの（再生中の段階、覆ったまま保っているもの、静止フレーム）。オーバーレイを外すと初期化する。 */
	UPROPERTY(Transient)
	FACFTransitionSettings DrawSettings;
	/** ShowStill による静止フレームを表示しているか。 */
	bool bStill = false;

	/** オーバーレイを描く View。オーバーレイを外すと解放する。 */
	TSharedPtr<FACFTransitionView> View;
	/** オーバーレイを Viewport に付けているか。 */
	bool bOverlayAttached = false;
	/** オーバーレイを付けた Viewport。寿命は延ばさない。 */
	TWeakObjectPtr<class UGameViewportClient> AttachedViewport;

	/** 画面のキャプチャ。画面が空いたら外す（GC に任せ、MarkAsGarbage はしない）。 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture> Capture = nullptr;

	/** 準備を待っている GPU キャプチャの要求。 */
	TSharedPtr<class FACFTransitionGpuCapture> PendingCapture;
	/** 直前の Close がキャプチャを待ったフレーム数。 */
	int32 LastCaptureWaitFrames = 0;
	/** 直前の Close が同期の読み戻し（またはキャプチャ無し）になったか。 */
	bool bLastCaptureFellBack = false;

	/** このサブシステムが取ったロック（SetIgnoreMoveInput / SetIgnoreLookInput はカウンタなので、ここにあるものだけを返す）。 */
	struct FInputLock
	{
		/** ロックした PlayerController。寿命は延ばさない。 */
		TWeakObjectPtr<APlayerController> Controller;
		/** 移動の入力をロックしたか。 */
		bool bMove = false;
		/** 視点の入力をロックしたか。 */
		bool bLook = false;
	};
	/** このサブシステムがロックしている PlayerController。 */
	TArray<FInputLock> LockedControllers;
	/** 入力をロックすべき状態か。 */
	bool bInputLocked = false;

	/** ハンドルが終わったときに止める音（弱参照: Component はオーディオデバイスが持ち、鳴り終わると自動で破棄される）。 */
	struct FTransitionSound
	{
		/** 音が属するハンドル。 */
		FACFTransitionHandle Handle;
		/** 鳴っている音の Component。 */
		TWeakObjectPtr<UAudioComponent> Component;
		/** いつ止めるか。 */
		EACFTransitionSoundStop Stop = EACFTransitionSoundStop::PlayToEnd;
		/** 止めるときのフェードアウトの秒数（実時間）。 */
		float FadeOutSeconds = 0.f;
	};
	/** 止める予定の音。 */
	TArray<FTransitionSound> Sounds;
	void PlaySound(FACFTransitionHandle Handle, const FACFTransitionSettings& Settings);
	/** ハンドルが Terminal で終わった。その音を、それぞれの SoundStop に従って止める。 */
	void EndSounds(FACFTransitionHandle Handle, EACFTransitionEvent Terminal);

	/** 次に発行するハンドルの ID。 */
	int32 NextHandleId = 1;
	/** 直前の Tick の時刻（実時間・秒）。 */
	double LastTickSeconds = 0.0;
	/** Initialize が終わっているか。 */
	bool bInitialized = false;

	/** マップのロード開始を追うための登録。Deinitialize で外す。 */
	FDelegateHandle PreLoadMapHandle;
	/** マップのロード完了を追うための登録。Deinitialize で外す。 */
	FDelegateHandle PostLoadMapHandle;
	/** 遷移の失敗を受けるための登録。Deinitialize で外す。 */
	FDelegateHandle TravelFailureHandle;
	/** ネットワークの失敗を受けるための登録。Deinitialize で外す。 */
	FDelegateHandle NetworkFailureHandle;
};
