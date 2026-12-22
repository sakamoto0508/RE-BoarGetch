#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Audio/BoarAudioTypes.h"
#include "BoarUIFlowComponent.generated.h"

class ABoarPlayerController;
class UUserWidget;
class UWidget;
class UBoarPauseWidget;
class UBoarLoadoutWidget;
class UBoarSettingsWidget;
class UBoarControlsWidget;
class UBoarEncyclopediaWidget;
class UBoarConfirmationWidget;
class UBoarArchiveSelectionWidget;
class UInputMappingContext;

/**
 * Gameplayを止めている理由です。WorldのPause（PlayerController::SetPause）はUIFlowが1つだけ持ち、理由が1つでも残る間は解除しません。
 * 片方の画面を閉じても、もう片方の停止まで解けないようにするためです。取得していない理由は解除しません。
 */
enum class EBoarPauseReason : uint8
{
	None = 0,
	/** 通常のPause Menu（設定・装備などの子画面を含む）。 */
	PauseMenu = 1 << 0,
	/** 停止型のTutorial説明。 */
	Tutorial = 1 << 1,
};
ENUM_CLASS_FLAGS(EBoarPauseReason);

/** ローカルメニューの生成・親子関係・フォーカス・入力切替を管理します。ステージ終了UIはControllerが担当します。 */
UCLASS()
class REBOARGETCH_API UBoarUIFlowComponent : public UActorComponent
{
	GENERATED_BODY()

  public:
	void Shutdown();
	bool IsPauseMenuOpen() const
	{
		return PauseWidget != nullptr;
	}
	bool BlocksGameplayInput() const;
	void TogglePauseMenu();
	void HandleMenuBack();
	void OpenLoadoutMenu();

	UFUNCTION()
	void CloseLoadoutMenu();

	void OpenEncyclopedia(UUserWidget *ParentMenu, UWidget *ReturnFocus);

	UFUNCTION()
	void CloseEncyclopedia();

	void CloseEncyclopediaFrom(UUserWidget *ParentMenu);
	void OpenSettingsMenu(UUserWidget *ParentMenu, UWidget *ReturnFocus);

	UFUNCTION()
	void CloseSettingsMenu();

	/**
	 * 設定画面から操作一覧を開きます。設定画面は隠して残し、閉じたらReturnFocusへFocusを戻します。
	 * Pause中ならPauseの停止理由をそのまま保ち、操作一覧のためにGameplay用Mapping Contextは有効にしません。
	 */
	void OpenControlsMenu(UUserWidget* ParentMenu, UWidget* ReturnFocus, bool bGamepad);

	/** 操作一覧だけを閉じて設定画面へ戻します（冪等）。bImmediateなら終了演出を省きます（Level終了）。 */
	void CloseControlsMenu(bool bImmediate = false);

	UFUNCTION()
	void HandleControlsClosed();

	bool IsControlsOpen() const { return ControlsWidget != nullptr; }

	void OpenPauseMenu();
	/** 時間停止が解除された場合だけ画面と入力ロックを戻す。解除できなければ再試行用に残す。 */
	void ResumeFromPause();
	void LeaveStageFromPause();
	void RemoveLobbyExitConfirmation();

	UFUNCTION()
	void ResolveLobbyExit(bool bConfirmed);

	void OpenFacilityMenu(bool bArchive);
	void OpenArchiveDisplaySelection();

	UFUNCTION()
	void CloseArchiveDisplaySelection();

	void CloseFacilityMenuInput();
	/** ステージ選択画面を開けるか。他のメニュー表示中・Level遷移中は開きません。 */
	bool CanOpenStageSelection() const;
	/**
	 * ステージ選択画面（AStageEntranceが生成したLobby Widget）の表示に伴う入力状態を引き受けます。
	 * Gameplay入力の抑制、Widgetへのフォーカス、カーソル表示をUIFlowが所有します。同じ画面なら入力状態を再適用します。
	 */
	bool OpenStageSelection(UUserWidget* Menu);
	/**
	 * ステージ選択画面の入力状態を解放します（冪等。開いた画面と一致する場合だけ処理）。子画面（図鑑）も閉じます。
	 * bLevelEndingではLevel遷移・破棄へ引き継ぐため、Input Modeとカーソルを戻さずGameplay入力を止めたままにします。
	 * 通常の終了では、他のメニューが入力を必要としていなければGame Onlyへ戻します。
	 */
	void CloseStageSelection(UUserWidget* Menu, bool bLevelEnding);
	bool IsStageSelectionOpen() const { return StageSelectionMenu != nullptr; }

	/** 入力・画面を持つMenu（Pause・設定・装備・図鑑・施設メニュー・確認・ステージ選択）のどれかが開いているか。 */
	bool HasOpenMenu() const;
	/** この理由でGameplayを止めているか。 */
	bool HoldsPause(EBoarPauseReason Reason) const { return EnumHasAnyFlags(HeldPauseReasons, Reason); }
	/** 停止型のTutorial説明がGameplayを止めているか。 */
	bool IsTutorialPausing() const { return TutorialWidget != nullptr && bTutorialPauses; }
	/**
	 * Tutorialの表示に伴う停止・入力状態を引き受けます（Widgetの生成・表示・閉じる判断は表示側）。
	 * bPauseGameplayなら停止理由Tutorialを取得し、Gameplay入力を止めて説明へ入力を向けます。取得できなければ何も変えずにfalse。
	 * 非停止型では入力モード・Gameplay Mappingを変えず、ConfirmContext（確認入力）だけを高い優先度で足します。
	 */
	bool BeginTutorialPresentation(UUserWidget* Widget, bool bPauseGameplay, UInputMappingContext* ConfirmContext);
	/** BeginTutorialPresentationで引き受けた状態を戻します（冪等）。自分の停止理由だけを解放し、他のMenu・Stage終了の入力状態は変えません。 */
	void EndTutorialPresentation(UUserWidget* Widget);
	/**
	 * 停止型Tutorialの表示中に、停止を途切れさせずに通常Pauseを開きます（必要ならLoadoutも）。
	 * Pause Menuの停止理由を先に取得するので、呼び出し側がこの後Tutorialを閉じてもGameplayは再開しません。
	 */
	bool OpenPauseMenuFromTutorial(bool bOpenLoadout);

  private:
	friend class FBoarTutorialPauseTest;
	friend class FBoarTutorialPresenterTest;
	friend class FBoarStage01TutorialTest;
	friend class FBoarObjectiveGuideTest;
	friend class FBoarControlsMenuFlowTest;

	/** 現在取得している停止理由。 */
	EBoarPauseReason HeldPauseReasons = EBoarPauseReason::None;
	/**
	 * 停止理由を取得します。最初の理由でWorldをPauseします。UIFlow以外の停止（取得していないPause）中は重ねずにfalse。
	 */
	bool AcquirePause(EBoarPauseReason Reason);
	/**
	 * 停止理由を解放し、最後の理由ならWorldのPauseを解除します。取得していない理由なら何もしません。
	 * 解除できなかった（別の停止が残る）とき、bKeepOnFailureなら理由を持ち続けてfalse（Pause Menuを残して再試行させる）。
	 */
	bool ReleasePause(EBoarPauseReason Reason, bool bKeepOnFailure);
	/** Menuの開閉を表示側（Tutorial）へ知らせます。表示中の説明の継続・表示待ちの再開を判断させるためです。 */
	void NotifyTutorialMenuChanged();
	/**
	 * 装備画面全体と、その時点で選ぶべき項目（候補一覧のガジェットごとの項目、または装備先待ちのスロット一覧）を強調対象として登録・解除します
	 * （Pause・Gadget Labの両経路で共通）。画面側の項目が入れ替わるたびに登録し直します。
	 */
	void SetLoadoutFocusTargets(bool bRegister);
	void RefreshLoadoutFocusTargets() { SetLoadoutFocusTargets(true); }

	/** 表示中のTutorial（停止・入力を引き受けた画面）。表示と破棄は表示側が持ちます。 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> TutorialWidget;
	/** Tutorialの確認入力用に追加したMapping Context。 */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> TutorialConfirmContext;
	/** 表示中のTutorialが停止型か。 */
	bool bTutorialPauses = false;
	/** OpenPauseMenuFromTutorialの処理中。Tutorial表示中でも通常Pauseを開いてよい唯一の経路です。 */
	bool bTutorialHandOff = false;
	/** Pause解除のコールバックから同じ画面を二重に閉じないための処理中フラグ。 */
	bool bResumingPause = false;

	ABoarPlayerController *GetController() const;

	/** 現在開いている展示枠選択画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarArchiveSelectionWidget> ArchiveSelectionWidget;

	/** 現在開いている図鑑画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarEncyclopediaWidget> EncyclopediaWidget;

	/** 図鑑を閉じたときに表示を復元する親画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> EncyclopediaParent;

	/** 図鑑を閉じたときにフォーカスを戻すWidget。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> EncyclopediaReturnFocus;

	/** 現在開いているロビー退出確認画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarConfirmationWidget> LobbyExitConfirmation;

	/** 現在開いている操作一覧。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarControlsWidget> ControlsWidget;

	/** 操作一覧を閉じたときに表示を復元する親画面（設定画面）。 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ControlsParent;

	/** 操作一覧を閉じたときにフォーカスを戻すWidget。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> ControlsReturnFocus;

	/** 操作一覧を閉じるときに戻す親画面の表示状態。 */
	ESlateVisibility ControlsParentVisibility = ESlateVisibility::SelfHitTestInvisible;

	/** 設定画面の「操作一覧」から開く要求。 */
	void HandleControlsRequested(UWidget* ReturnFocus, bool bGamepad);

	/** 現在開いている設定画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarSettingsWidget> SettingsWidget;

	/** 設定を閉じたときに表示を復元する親画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SettingsParent;

	/** 設定を閉じたときにフォーカスを戻すWidget。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> SettingsReturnFocus;

	/** 現在開いているガジェット編成画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarLoadoutWidget> LoadoutWidget;
	/** 装備画面の項目として強調対象へ登録中のもの（作り直された古い項目を確実に外すため）。 */
	TArray<TPair<FName, TWeakObjectPtr<UWidget>>> LoadoutItemTargets;
	/** 解放演出の表示中で、装備画面を強調対象から外しているか。 */
	bool bLoadoutRevealHidden = false;

	/** 現在開いているポーズ画面。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarPauseWidget> PauseWidget;

	/** 表示中のステージ選択画面。Widgetの生成・破棄はAStageEntrance、入力状態はUIFlowが所有します。 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> StageSelectionMenu;

	/** 図鑑を閉じるときに戻す親画面の表示状態。 */
	ESlateVisibility EncyclopediaParentVisibility = ESlateVisibility::Visible;
	/** 設定を閉じるときに戻す親画面の表示状態。 */
	ESlateVisibility SettingsParentVisibility = ESlateVisibility::SelfHitTestInvisible;
	/** Pauseから装備・Lobbyへ戻る確認を開いてPauseを隠したときの、元の表示状態。閉じたときにこれへ戻します。 */
	ESlateVisibility PauseChildVisibility = ESlateVisibility::Visible;
	/** 施設のメニューが入力モードを管理しているか。 */
	bool bFacilityMenuOpen = false;
	/** 施設メニューが閉じる際に解除すべきUI入力Contextを追加したか。 */
	bool bFacilityAddedUIContext = false;
	/** 図鑑の表示中にGame and UI入力モードを使うか。 */
	bool bEncyclopediaGameAndUI = false;
	/** 図鑑が閉じる際に解除すべきUI入力Contextを追加したか。 */
	bool bEncyclopediaAddedUIContext = false;

	/** 0より大きい間はUI SEを鳴らしません。親画面を閉じる処理が子画面を連鎖して閉じる間・Shutdown中に使います。 */
	int32 UISoundMute = 0;
	/** UI共通SE（Project Settings）を鳴らします。 */
	void PlayFlowSound(EBoarUISound Sound);

	/**
	 * メニューを開くときに、進行中のアクション（Dash・Jump・Gadget使用・Gadget修飾キー）を止め、押下状態を捨て、移動・視点入力を無視させます。
	 * 指を離した入力はメニュー表示中にGameplay側で捨てられるため、ここで止めないとアクションが閉じた後まで残ります。
	 * 移動・視点の無視は加算式なので、同じ画面の寿命の間に1回だけ呼び、閉じるときに RestoreGameplayInput と対にします。
	 * @param bMarkMenuOpen キャラクターをメニュー中の状態にするか（Stage Selectは見た目を変えないためfalse）。
	 * @param bStopMovement 慣性の移動も止めるか（Pauseは時間が止まるのでfalse）。
	 */
	void SuspendGameplayForMenu(bool bMarkMenuOpen, bool bStopMovement);

	/** SuspendGameplayForMenu の対です。移動・視点入力を戻し、押下状態を捨てます。入力モードは変えません。 */
	void RestoreGameplayInput(bool bClearMenuOpen);

	/**
	 * メニュー用の入力モードにして、カーソルを出し、Widgetへフォーカスを渡します。
	 * @param bUIOnly trueならUI Only（ゲーム側の入力を通さない）、falseならGame and UI（IMC_UIの「戻る」などを通す）。
	 */
	void ApplyMenuInputMode(UUserWidget* Focus, bool bUIOnly);

	/** ゲームプレイ用の入力モードへ戻し、カーソルを消します。 */
	void ApplyGameInputMode();
};
