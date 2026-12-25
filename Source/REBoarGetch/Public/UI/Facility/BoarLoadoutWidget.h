#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Facility/BoarLoadoutTexts.h"
#include "BoarLoadoutWidget.generated.h"

class UBoarLoadoutEntry;
class UBoarLoadoutPresenter;
class UBoarGadgetPreviewImage;
struct FBoarLoadoutEntryViewData;
enum class EBoarLabMode : uint8;
class UPanelWidget;
class UTextBlock;
class UImage;
class UButton;
class UBoarGadgetUnlockRevealWidget;
/** 装備画面を閉じた際に、呼び出し元へ画面復帰の契機を伝える。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLoadoutClosed);

/**
 * 装備スロット・候補・詳細を描画するView。操作の判断とモデルへの変更要求はPresenterへ渡します。
 * Gadget Labでは上部のタブ（装備・解放・試用）で一覧を切り替えます。Pauseから開いたときはタブを出さず、装備だけを扱います。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarLoadoutWidget : public UUserWidget
{
	GENERATED_BODY()
	/** オフスクリーン撮影で、一覧の項目をフォーカス中の見た目にするため（検証用）。 */
	friend class UBoarUIAuthoringLibrary;
	friend class FBoarGadgetUnlockRevealTest;

public:
	/** ガジェット編成画面を閉じたことを親画面へ通知する。 */
	UPROPERTY(BlueprintAssignable)
	FOnLoadoutClosed OnClosed;

	/** 今のタブの最初の操作対象（装備タブは編集中のスロット、解放・試用タブは候補）へフォーカスします。 */
	void FocusInitialChoice();
	/** AddToViewport前に指定します。Pauseから開く場合は装備変更だけを使用します。 */
	void SetLabContext(bool bEnabled) { bRequestedLabContext = bEnabled; }
	/** AddToViewport前に指定します。Gadget Labで最初に開くタブ（既定は装備）。Lab以外では無視されます。 */
	void SetInitialLabMode(EBoarLabMode Mode);
	/**
	 * 候補一覧の項目を、そのGadgetIdと組で返します（Tutorialの強調で「アミの項目」だけを指すため）。
	 * 空の候補（解除）は含めません。画面の構築（AddToViewport）後に呼んでください。
	 */
	void GetCandidateEntries(TArray<TPair<FName, class UWidget*>>& OutEntries) const;
	/**
	 * 候補を先に選んで装備先のスロットを待っている間だけ、スロットの一覧とその候補のGadgetIdを返します（それ以外はnullptr）。
	 */
	class UWidget* GetPendingSlotsTarget(FName& OutGadgetId) const;
	/**
	 * Gadget Labで開いているときだけtrue。今のタブ（装備・解放・試用）と、今のタブ以外へ切り替えるタブの項目を、モードと組で返します。
	 * 候補一覧（GetCandidateEntries）は今のタブの一覧なので、強調側はこのモードで「解放する項目」と「Test対象に選ぶ項目」を見分けます。
	 */
	bool GetLabModeTargets(EBoarLabMode& OutMode, TArray<TPair<EBoarLabMode, class UWidget*>>& OutOtherModes) const;
	/** 強調対象になり得る項目（候補一覧の作り直し・タブの切り替え・装備先待ちの開始と終了）が変わったときの通知。 */
	FSimpleMulticastDelegate OnTutorialTargetsChanged;

	/**
	 * 解放演出を表示中か（確認して閉じるまで）。表示中は背後のこの画面を操作させず、Tutorialの強調対象も出しません。
	 * 戻る入力（IA_UI_Back）で画面を閉じる側も、表示中は閉じません。
	 */
	bool IsUnlockRevealActive() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/**
	 * ガジェットの解放と保存が成功した直後に呼ばれます（表示の更新後）。解放の演出はここへ付けます。
	 * 保存に失敗したときは呼ばれません。
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Loadout")
	void OnGadgetUnlockSaved(FName GadgetId);

	/**
	 * 解放と保存が成功したときに出す解放演出（全ガジェット共通）。未設定なら演出を出さず、従来どおりこの画面の発光だけにします。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout")
	TSubclassOf<UBoarGadgetUnlockRevealWidget> UnlockRevealClass;

	/** 装備枠と候補・タブに使う項目Widgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout")
	TSubclassOf<UBoarLoadoutEntry> EntryClass;

	/** この画面に出す文（見出し・案内・状態・結果）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FBoarLoadoutTexts Texts;

	/** WBPで装備枠のコンテナを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName SlotsPanelName;

	/** WBPで候補一覧のコンテナを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName CandidatesPanelName;

	/** WBPでガジェット名欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailNameWidgetName;

	/** WBPでガジェットの役割欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailRoleWidgetName;

	/** WBPでガジェットの説明欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailDescriptionWidgetName;

	/** WBPでガジェットのアイコンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailIconWidgetName;

	/** WBPで操作結果欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName StatusWidgetName;

	/** WBPで戻るボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName BackButtonName;

	/** WBPでタブの項目を並べるコンテナ（Horizontal Box）を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName TabsPanelName = TEXT("TabsList");

	/** WBPでタブの欄全体（キー表記を含む）を探すWidget名。Lab以外では非表示にします。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName TabBarWidgetName = TEXT("TabBar");

	/** WBPで「前のタブ」「次のタブ」の入力表記を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName TabPrevKeyWidgetName = TEXT("Text_TabPrevKey");

	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName TabNextKeyWidgetName = TEXT("Text_TabNextKey");

	/** WBPで見出しを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName HeadingWidgetName = TEXT("Heading");

	/** WBPで操作ガイド（決定・戻る・タブ切替の入力表記）を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName GuideWidgetName = TEXT("Guide");

	/** WBPで装備枠の列（見出しと一覧）を探すWidget名。装備タブだけ表示します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName SlotsAreaWidgetName = TEXT("SlotsArea");

	/** WBPで解放・試用タブの情報の列を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName InfoAreaWidgetName = TEXT("InfoArea");

	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName InfoTitleWidgetName = TEXT("Text_InfoTitle");

	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName InfoBodyWidgetName = TEXT("Text_InfoBody");

	/** WBPで試用プレビュー（UBoarGadgetPreviewImage）を探すWidget名。無ければ左列は従来の本文だけにします。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PreviewImageWidgetName = TEXT("Image_GadgetPreview");

	/** WBPで試用プレビューの下の案内を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PreviewCaptionWidgetName = TEXT("Text_PreviewCaption");

	/** WBPで砂嵐の上の文字（NO SIGNAL）を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PreviewNoSignalWidgetName = TEXT("Text_PreviewNoSignal");

	/** WBPで候補一覧の見出しを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName CandidatesCaptionWidgetName = TEXT("CandidatesCaption");

	/** WBPで詳細欄の状態行（解放条件・装備中のスロット）を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailStateWidgetName = TEXT("Text_DetailState");

	/** WBPで紹介画像に重ねる状態ラベルを探すWidget名（解放タブだけ表示）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PortraitBadgeWidgetName = TEXT("Text_PortraitBadge");

	/** WBPで紹介画像に重ねるLockの印を探すWidget名（未解放・条件未達成のときだけ表示）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PortraitLockWidgetName = TEXT("Image_PortraitLock");

	/** 詳細欄の状態行の色：解放済み・通常／解放できる／条件未達成。 */
	UPROPERTY(EditDefaultsOnly, Category = "Style")
	FLinearColor StateNormalColor = FLinearColor(0.6f, 0.9f, 1.f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "Style")
	FLinearColor StateUnlockableColor = FLinearColor(1.f, 0.78f, 0.2f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "Style")
	FLinearColor StateLockedColor = FLinearColor(0.55f, 0.62f, 0.68f, 1.f);

private:
	UFUNCTION()
	void RebuildCandidates();

	UFUNCTION()
	void RefreshSlots();

	/** 候補一覧の「決定済み」の印とラベルだけを、作り直さずに更新します。 */
	void RefreshCandidateMarkers();

	/** タブの印・左列（装備枠か情報か）・見出し・操作ガイドを今のタブに合わせます。 */
	void RefreshTabView();

	/** 左列の見出しと本文を、試用プレビューの有無と今のタブに合わせます。 */
	void RefreshInfoArea();

	/** 操作ガイドとタブのキー表記を、最後に使った入力機器に合わせて作り直します。 */
	void RefreshInputLabels();

	UFUNCTION()
	void ChooseSlot(int32 Index);

	UFUNCTION()
	void ChooseCandidate(int32 Index);

	UFUNCTION()
	void ChooseLabMode(int32 Index);

	/** タブを1つ隣へ切り替えます（Direction：+1で次、-1で前。端は反対側へ回ります）。 */
	void CycleLabMode(int32 Direction);

	/** タブを切り替え、一覧と表示を作り直します。bFocusList なら新しい一覧の最初の対象へフォーカスします。 */
	void SwitchLabMode(int32 Index, bool bFocusList);

	UFUNCTION()
	void PreviewSlot(int32 Index);

	UFUNCTION()
	void PreviewCandidate(int32 Index);

	UFUNCTION()
	void Close();

	UFUNCTION()
	void FocusBack();

	/** 戻る入力を画面の中で受けたらtrue（候補一覧→スロット一覧、装備先待ちの取り消し）。falseなら画面を閉じる側へ渡します。 */
	bool HandleBackInside();

	/** 項目へフォーカスします。Widgetが作られたばかりでフォーカスできないときは次のTickで入れ直します。 */
	void FocusEntrySafely(UBoarLoadoutEntry* Entry);

	/** フォーカスを持つ候補の添字。候補一覧の外なら INDEX_NONE。 */
	int32 GetFocusedCandidate() const;

	void ShowDetails(const FBoarLoadoutEntryViewData& Data);

	/** 解放が成立したガジェット（候補の添字）の解放演出を開きます。開けなければfalse（演出なしで続ける）。 */
	bool StartUnlockReveal(FName GadgetId, int32 CandidateIndex);
	/** 解放演出を閉じ終えたとき：演出を外し、解放したガジェットを選んだまま解放タブへ戻します。 */
	void HandleUnlockRevealFinished();
	/** 解放演出を外します（通知は送りません）。 */
	void RemoveUnlockReveal();

	/** 表示中の解放演出。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarGadgetUnlockRevealWidget> UnlockReveal;
	/** 解放演出を開いた回数（検証用）。 */
	int32 UnlockRevealStarts = 0;
	void SetStatus(const FText& Text, bool bError = false);

	/** 装備枠・候補・解放操作の状態を管理するPresenter。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarLoadoutPresenter> Presenter;

	/** 現在の装備枠を並べるコンテナ。 */
	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> SlotsPanel;

	/** 選べるガジェットを並べるコンテナ。 */
	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> CandidatesPanel;

	/** タブの項目を並べるコンテナ。 */
	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> TabsPanel;

	/** タブの欄全体。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> TabBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TabPrevKey;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TabNextKey;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Heading;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Guide;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> SlotsArea;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> InfoArea;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InfoTitle;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InfoBody;

	/** 試用タブで実演を流す欄。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarGadgetPreviewImage> PreviewImage;

	/** 試用プレビューの下の案内。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PreviewCaption;

	/** 砂嵐の上の文字。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PreviewNoSignal;

	/** 左列に試用プレビューを出しているか。 */
	bool bPreviewShown = false;
	/** プレビューの欄に、映像の代わりに砂嵐を出しているか。 */
	bool bPreviewNoSignal = false;
	/** プレビュー中の見出しと、映像の下の1行（表示データの値）。 */
	FText PreviewTitleText;
	FText PreviewCaptionText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CandidatesCaption;

	/** フォーカスしたガジェット名の表示欄。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailName;

	/** フォーカスしたガジェットの役割の表示欄。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailRole;

	/** フォーカスしたガジェットの状態（解放条件など）の表示欄。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailState;

	/** フォーカスしたガジェットの説明の表示欄。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailDescription;

	/** フォーカスしたガジェットのアイコン（紹介画像）。UBoarGadgetPortraitImageなら解放状態の見え方で描きます。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> DetailIcon;

	/** 紹介画像に重ねる状態ラベル。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PortraitBadge;

	/** 紹介画像に重ねるLockの印。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> PortraitLock;

	/** 装備・解放操作の結果を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Status;

	/** 編成画面を閉じるボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> BackButton;

	/** 選択と表示更新に使う装備枠の項目一覧。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarLoadoutEntry>> SlotEntries;

	/** 選択と表示更新に使う候補の項目一覧。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarLoadoutEntry>> CandidateEntries;

	/** 画面構築時に研究所用の操作を表示する要求があるか。 */
	bool bRequestedLabContext = false;

	/** Gadget Labで最初に開くタブ（EBoarLabModeの値）。 */
	int32 InitialLabMode = 0;

	/** 研究所の装備・解放・試用を切り替えるタブの項目一覧（並びはEBoarLabModeの値の順）。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarLoadoutEntry>> LabModeEntries;

	/** 次のTickでフォーカスを入れ直す項目（作り直した直後の一覧など）。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<UBoarLoadoutEntry> PendingFocusEntry;

	/** 画面を開いた後に初期フォーカスを設定する必要があるか。 */
	bool bInitialFocusPending = true;

	/** 操作ガイドをゲームパッドの表記で出しているか。 */
	bool bGamepadLabels = false;
};
