#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Containers/Ticker.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "UI/Tutorial/BoarTutorialWidget.h"
#include "BoarTutorialPresenterComponent.generated.h"

class ABoarPlayerController;
class UBoarTutorialComponent;
class UBoarTutorialWidget;
class UBoarUIFlowComponent;
class UInputAction;
class UInputMappingContext;
class USoundBase;
class UWidget;

/** Menu強調（C）の対象の名前。Menuを開く側がこの名前で対象Widgetを登録し、定義のFocusTargetIdで指します。 */
namespace BoarTutorialFocusTarget
{
	/** Pause Menuの［装備］Button。 */
	inline const FName PauseLoadout(TEXT("Pause.Loadout"));
	/** Pause Menuの［設定］Button。 */
	inline const FName PauseSettings(TEXT("Pause.Settings"));
	/** 装備画面（Pause・Gadget Labのどちらから開いた場合も）。 */
	inline const FName LoadoutMenu(TEXT("Loadout.Menu"));

	/** 装備画面の候補一覧で、GadgetIdのガジェットを選ぶ項目（例：Loadout.Gadget.Net）。画面全体ではなく、選ぶべき1項目だけを指すためです。 */
	inline FName LoadoutGadget(FName GadgetId)
	{
		return GadgetId.IsNone() ? NAME_None : FName(*(TEXT("Loadout.Gadget.") + GadgetId.ToString()));
	}

	/** 装備画面で、GadgetIdのガジェットを先に選んで装備先を待っている間のスロット一覧（例：Loadout.Slots.Net）。 */
	inline FName LoadoutSlotsFor(FName GadgetId)
	{
		return GadgetId.IsNone() ? NAME_None : FName(*(TEXT("Loadout.Slots.") + GadgetId.ToString()));
	}

	/** Gadget Labの装備画面のモード名。装備の変更・解放・Test対象の選択を見分けるために、強調対象の名前へ入れます。 */
	inline const FName LabModeEquip(TEXT("Equip"));
	inline const FName LabModeUnlock(TEXT("Unlock"));
	inline const FName LabModeTest(TEXT("Test"));

	/** Gadget Labの装備画面で、そのモードへ切り替える項目（例：Loadout.Mode.Unlock）。今のモードの項目は登録しません。 */
	inline FName LoadoutLabMode(FName Mode)
	{
		return Mode.IsNone() ? NAME_None : FName(*(TEXT("Loadout.Mode.") + Mode.ToString()));
	}

	/**
	 * Gadget Labの装備画面で、そのモードの候補一覧にあるGadgetIdの項目（例：Loadout.Unlock.BoarRadar、Loadout.Test.BoarRadar）。
	 * 同じガジェットでも「解放する」「Test対象に選ぶ」は別の操作なので、モードごとに別の名前にします。装備の変更はLoadoutGadgetと同じ名前です。
	 */
	inline FName LoadoutLabGadget(FName Mode, FName GadgetId)
	{
		if (Mode.IsNone() || Mode == LabModeEquip)
			return LoadoutGadget(GadgetId);
		return GadgetId.IsNone() ? NAME_None : FName(*FString::Printf(TEXT("Loadout.%s.%s"), *Mode.ToString(), *GadgetId.ToString()));
	}
}

/**
 * チュートリアルの表示側です。UBoarTutorialComponentの表示要求を受けて共通Widgetを出し、確認入力・時間経過で正常終了を返します。
 * 停止型ならUIFlowへ停止理由（Tutorial）を要求し、閉じたら自分の理由だけを解放します。Widget自身は保存・停止を決めません。
 * 開始演出・捕獲演出・終了演出・Menu・Level遷移の間はGameplay向けの説明を出さず、要求は表示待ちのまま残します（無関係な古い要求を一斉再生しない）。
 * 表示待ちがある・表示中の間だけ実時間のTickerで状態を見直し、それ以外の時間は何もしません。
 */
UCLASS(ClassGroup = (REBoarGetch), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarTutorialPresenterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoarTutorialPresenterComponent();

	/**
	 * 表示中の停止型の説明を閉じ（確認済み）、停止を途切れさせずに通常Pauseを開きます（bOpenLoadoutなら装備画面も）。
	 * 「Pauseを開いて装備しよう」の説明から、Pause → Loadout → Gameplay復帰へつなぐための入口です。開けなければ何もせずfalse。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Tutorial")
	bool FinishAndOpenPauseMenu(bool bOpenLoadout);

	/** 停止型の確認入力（○・左クリック）で、表示中の説明を正常終了させます。閉じられない説明・表示直後・終了処理中は無視します。 */
	void ConfirmActive();

	/** Menu強調の対象を登録します（Menuを開いたとき）。表示待ちのMenu強調があれば表示を試みます。 */
	void RegisterFocusTarget(FName TargetId, UWidget* Target);
	/** Menu強調の対象の登録を外します（Menuを閉じたとき）。登録が別のWidgetに替わっていれば外しません。 */
	void UnregisterFocusTarget(FName TargetId, UWidget* Target);
	/** 登録中で画面に出ている対象。 */
	UWidget* FindFocusTarget(FName TargetId) const;

	/** UIFlowのMenuの開閉通知。表示中の説明を続けられるか、表示待ちを出せるかを見直します。 */
	void HandleMenuStateChanged();

	/**
	 * Gameplayを出せる状況が変わった通知（Stage開始演出の終了・Playing開始・操作の解放）。表示待ちがあれば、その時点で表示を試みます。
	 * 通知の無い変化は表示待ちの見直し（Ticker）が拾うので、ここは「操作できるようになった瞬間に出す」ための近道です。
	 */
	void HandleGameplayStateChanged();

	/**
	 * Pause入力（通常のPauseと同じAction）を受けたときに、PlayerControllerが通常のPause処理より先に呼びます。
	 * 「Pauseを開こう」の停止型実践を表示中なら、通常Pauseの停止理由を先に取得してPause Menuを開き、開けたら実践完了にして説明を閉じます
	 * （Gameplayを一瞬も再開させない）。開けなければ完了にせず説明を閉じ、Gameplayへ戻します（永久停止にしない）。
	 * この説明を表示中でなければ何もせずfalse（通常のPause処理へ）。表示中なら入力を消費してtrue。
	 */
	bool HandlePauseInput();

	/**
	 * 実際のPause入力でPause Menuが開いた通知。「Pauseを開こう」の実践（表示中・表示待ち）を完了にします。
	 * 説明が出る前に自分で開いた場合も、操作は成功しているので完了です。確認入力からの引継ぎ（FinishAndOpenPauseMenu）では呼びません。
	 */
	void HandlePauseMenuOpened();

	/** Level終了・Controller破棄で、表示中の説明・停止理由・確認入力・Tickerを残さず片付けます（冪等）。 */
	void Shutdown();

	/**
	 * 達成通知（試用完了など）を、説明と同じCRT通信（B）の見た目で短く出します。見出しは成功色（アンバー）。
	 * Tutorialの説明ではないので、自動表示OFFでも出し、確認済みの保存・表示待ち・Gameplayの停止・入力の取得を一切しません。
	 * 表示中の説明とは別のWidgetで重ねて出し、Seconds（実時間）経過で成功の演出とともに下げます。新しい通知は前の通知を置き換えます。
	 */
	bool PresentNotice(const FText& Header, const FText& Message, float Seconds, USoundBase* Sound);
	/** 表示中の達成通知（テスト・確認用）。 */
	UBoarTutorialWidget* GetNoticeWidget() const { return NoticeWidget; }

	/** 表示中か。 */
	bool IsPresenting() const { return ActiveHandle != 0; }
	/** 表示中のWidget。 */
	UBoarTutorialWidget* GetActiveWidget() const { return Widget; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FBoarTutorialPresenterTest;
	friend class FBoarStage01TutorialTest;

	/** 共通の説明Widget（A・B・Cの見せ方を中で切り替えます）。未設定なら説明を出さず、要求は表示待ちのまま残します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	TSubclassOf<UBoarTutorialWidget> WidgetClass;

	/** CRT通信（B）の開始時に鳴らす短い通信SE。未設定ならUI共通の「開く」SEを使います。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	TObjectPtr<USoundBase> CommunicationSound;

	/**
	 * 表示してから確認入力を受け付けるまでの時間（秒、実時間）。連打の補助的な保護です。
	 * 押しっぱなしの保護は、確認入力のMapping Contextを追加する時点で押されていたキーを「一度離すまで無視する」Enhanced Inputの設定で行います。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float ConfirmAcceptDelay = 0.2f;

	/**
	 * 非停止型・時間経過型で表示時間を本文の長さから決めるときの基本の時間（秒）。定義のDisplayDurationが0のときに使います。
	 * 表示時間 = 基本 + 文字数 × 1文字あたり、を最短・最長の間に収めます。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Reading", meta = (ClampMin = "0.0", Units = "s"))
	float ReadingBaseSeconds = 1.5f;
	/** 1文字あたりの読む時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Reading", meta = (ClampMin = "0.0", Units = "s"))
	float ReadingSecondsPerCharacter = 0.11f;
	/** 本文の長さから決める表示時間の最短（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Reading", meta = (ClampMin = "0.5", Units = "s"))
	float ReadingMinSeconds = 3.5f;
	/** 本文の長さから決める表示時間の最長（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Reading", meta = (ClampMin = "0.5", Units = "s"))
	float ReadingMaxSeconds = 12.f;

	/**
	 * 時間で閉じる説明を、この時間（秒、実時間）以上表示していれば、最後まで表示する前にLevelを移動しても確認済みにします。
	 * 読んで次の場所へ向かった人に、戻るたびに同じ説明を出さないためです。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Reading", meta = (ClampMin = "0.5", Units = "s"))
	float LeaveAcknowledgeSeconds = 2.f;

	/** 表示待ちがあるときに、表示できる状態へ戻ったかを見直す間隔（秒、実時間）。演出の終了などを待つためです。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.05", ClampMax = "1.0", Units = "s"))
	float PendingCheckInterval = 0.2f;

	/** 表示中のWidget。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarTutorialWidget> Widget;

	/** 表示中の達成通知（説明とは別のWidget）。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarTutorialWidget> NoticeWidget;
	/** 達成通知を下げる予約（実時間）。 */
	FTSTicker::FDelegateHandle NoticeTickerHandle;
	/** 達成通知を下げます。bImmediateなら演出を省いて外します（Level終了）。 */
	void HideNotice(bool bImmediate);

	/** 説明を閉じる確認入力（停止中も受け付ける）。 */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ConfirmAction;

	/** 確認入力の割り当て：ゲームパッドは○、キーボード・マウス操作では左クリック。停止型の確認型を表示している間だけ追加します。 */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ConfirmMappingContext;

	/** Menu強調の対象（Menu側が登録）。 */
	TMap<FName, TWeakObjectPtr<UWidget>> FocusTargets;

	/** 表示中の定義と表示Handle。表示していなければHandleは0。Messageは差し込み済みの文言です。 */
	FBoarTutorialDefinition ActiveDefinition;
	/** 表示中の定義の差し込み前の文言。使用デバイスが変わったときに入力表記を差し込み直します。 */
	FText ActiveRawMessage;
	int32 ActiveHandle = 0;
	/** 表示中の説明を閉じる処理を始めた（二重の確認・Button・時間経過を受け付けない）。 */
	bool bClosing = false;
	/** 表示してからの経過（秒、実時間）。時間経過型の判定・確認入力の受付開始に使います。 */
	float ShownElapsed = 0.f;
	/** 途中で中断したが、LeaveAcknowledgeSeconds以上は表示した説明。このLevelを出るときに確認済みとして保存します。 */
	TSet<FName> SeenTutorialIds;
	/** 表示待ちの見直しまでの経過（秒、実時間）。 */
	float PendingCheckElapsed = 0.f;

	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle DeviceChangedHandle;
	/** 確認入力をBindしたInput Componentと、そのBinding。 */
	TWeakObjectPtr<class UEnhancedInputComponent> BoundInput;
	uint32 ConfirmBindingHandle = 0;

	/** 自動テスト用：Viewportの無いWorldでWidgetを生成・表示する（Viewportへの追加を省きます）。 */
	bool bCreateWidgetWithoutViewport = false;

	ABoarPlayerController* GetController() const;
	UBoarTutorialComponent* GetTutorial() const;
	UBoarUIFlowComponent* GetUIFlow() const;

	/** TutorialComponentの問い合わせ：この説明を今出せるか。 */
	bool CanPresent(const FBoarTutorialDefinition& Definition) const;
	/** 表示中の説明を表示し続けてよいか。 */
	bool CanContinue(const FBoarTutorialDefinition& Definition) const;
	/** Gameplay向け（A・B）の説明を出せる状況か（演出・Menu・停止・遷移・Stage終了でない）。 */
	bool IsGameplayPresentable() const;
	/** 停止型として扱うか（Menu強調は既存Menuの状態を使い、自分では止めない）。 */
	static bool PausesGameplay(const FBoarTutorialDefinition& Definition);
	/** 確認入力・クリックで閉じる説明か。停止型の確認型だけ（非停止型・時間経過型・実践型・Menu強調は閉じる入力を持たない）。 */
	static bool IsConfirmable(const FBoarTutorialDefinition& Definition);
	/** 実際のPause入力でPause Menuを開けたら完了する停止型の実践か。 */
	static bool CompletesOnPauseMenu(const FBoarTutorialDefinition& Definition);
	/**
	 * 表示を時間で下げるまでの秒数（0なら時間では下げない）。
	 * 時間経過型（0なら本文の長さから）と、閉じる入力の無い非停止型の確認型は正常終了、実践型（DisplayDurationが正のとき）は完了にせず下げます。
	 */
	float GetAutoCloseSeconds(const FBoarTutorialDefinition& Definition) const;
	/** 本文の長さから決めた表示時間（秒）。 */
	float GetReadingSeconds(const FText& Message) const;

	void HandlePresentationRequested(const FBoarTutorialDefinition& Definition, int32 PresentationHandle);
	void HandlePresentationEnded(FName TutorialId, int32 PresentationHandle, EBoarTutorialEndReason Reason);
	/** 表示を始められなかった。途中まで用意したWidget・停止・入力を戻し、確認済みにせずTutorialへ中断を返します。 */
	void AbortActive(bool bRequeue);
	/** 表示中の説明を十分に見せていれば覚えておきます（時間で閉じる確認済みの対象だけ。実践型・閉じる入力のある説明は含めない）。 */
	void RememberSeenActive();
	/** 表示中の状態を片付けます。bImmediateなら演出せずに外し、それ以外はStyleの終了演出を表示側で再生します（演出の完了は待たない）。 */
	void ClearActive(bool bImmediate, EBoarTutorialHideStyle Style = EBoarTutorialHideStyle::Abort);
	void HandleInputDeviceChanged(bool bGamepad);
	void RefreshInputLabels();
	FText ResolveInputLabel(const UInputAction* Action, bool bGamepad) const;
	/**
	 * 文言中の {TargetCaptureCount} を今のStageの目標捕獲数（StageConfig）で、{Input} を説明する操作の現在の入力表記で置き換えます。
	 * Stage以外では目標捕獲数を置き換えません。
	 */
	FText FormatMessage(const FText& Message, const FText& InputLabel) const;
	/** 本文に入力表記（{Input}）を埋め込む定義か。埋め込むときは本文の横の入力チップを出しません。 */
	static bool EmbedsInputLabel(const FBoarTutorialDefinition& Definition);
	/** 閉じる入力の表記。bOutMouseはマウスのボタン（左クリック）で閉じるか。 */
	FText ResolveConfirmLabel(bool bGamepad, bool& bOutMouse) const;

	UBoarTutorialWidget* CreatePresentationWidget();
	void CreateConfirmInput();
	void BindConfirmInput();
	void UnbindConfirmInput();

	/** 表示待ち・表示中の間だけTickerを動かします。 */
	void UpdateTicker();
	bool TickPresentation(float DeltaTime);
};
