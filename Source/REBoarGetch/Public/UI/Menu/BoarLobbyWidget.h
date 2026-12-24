#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "UI/StageSelect/BoarStageSelectTexts.h"
#include "UI/StageSelect/StageDioramaCache.h"
#include "UI/StageSelect/StageDioramaSwitch.h"
#include "BoarLobbyWidget.generated.h"

class UBoarStageSelectPresenter;
struct FBoarStageSelectViewData;
class UButton;
class UImage;
class UStageConfig;
class UTextBlock;
class UBoarLoadoutEntry;
class UScrollBox;
class UMaterialInterface;
class UMaterialInstanceDynamic;
enum class EBoarCRTSignal : uint8;

/** 開始可能な選択ステージを、遷移を担当する購読先へ渡す。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLobbyStageStartRequested, UStageConfig*, StageConfig);
/** ステージ選択を閉じ、呼び出し元へ操作を返す際の通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLobbyStageSelectionClosed);

/** Stage Selectの描画、Focus、入力、Carousel/Preview表現を担当するViewです。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarLobbyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 指定ステージの表示内容を更新し、決定操作を受け付けます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Lobby")
	void ShowStageSelection(UStageConfig* StageConfig);
	/** カタログをPresenterへ渡し、一覧またはカルーセルの表示を組み立てます。 */
	void ShowStageCatalog(const TArray<UStageConfig*>& Stages, UStageConfig* FallbackStage);
	void ShowTravelError(const FText& Message);
	bool IsStageStepInProgress() const { return bStageStepInProgress; }

	/** ステージ選択表示を閉じます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Lobby")
	void HideStageSelection();

	/** 開始要求をStageEntranceへ通知します。View自身は進捗保存やレベル遷移を行いません。 */
	UPROPERTY(BlueprintAssignable, Category = "REBoarGetch|Lobby")
	FOnLobbyStageStartRequested OnStageStartRequested;

	/** ステージ選択画面を閉じたことを呼び出し元へ通知する。 */
	UPROPERTY(BlueprintAssignable, Category = "REBoarGetch|Lobby")
	FOnLobbyStageSelectionClosed OnStageSelectionClosed;

protected:
	/** WBPで図鑑ボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "REBoarGetch|Lobby Widget References")
	FName EncyclopediaButtonName;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

	/** この画面に出す文（状態・一覧・進捗）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FBoarStageSelectTexts Texts;

	/** ステージ一覧に使う項目Widgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select")
	TSubclassOf<UBoarLoadoutEntry> StageEntryClass;

	/** ステージ候補をカルーセル形式で表示するか。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select")
	bool bUseCarousel = false;

	/** ミニチュアの描画結果をカードへ反映するマテリアル。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Preview")
	TObjectPtr<UMaterialInterface> PreviewMaterial;

	/** 左右入力で、表示中のジオラマが縮小しながら消えるまでの時間（秒）。入力への反応を優先して短くします。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Preview", meta = (ClampMin = "0", ClampMax = "0.5", Units = "s"))
	float DioramaFadeOutDuration = .12f;

	/** 入れ替えた次のジオラマが元の大きさで表示しきるまでの時間（秒）。表示しきってから自動回転を再開します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Preview", meta = (ClampMin = "0", ClampMax = "0.5", Units = "s"))
	float DioramaFadeInDuration = .2f;

	/** 入れ替えの瞬間のジオラマの大きさ（通常表示に対する倍率、0～1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Preview", meta = (ClampMin = "0.1", ClampMax = "1"))
	float DioramaSwitchScale = .85f;

	/** 前のステージへ移動する入力キーの一覧。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select")
	TArray<FKey> PreviousStageKeys = { EKeys::Left, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftShoulder };

	/** 次のステージへ移動する入力キーの一覧。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select")
	TArray<FKey> NextStageKeys = { EKeys::Right, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_RightShoulder };

	/** 前のステージカードの通常不透明度（0～1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviousCardOpacity = .58f;

	/** 一覧でロック中のステージ項目に設定する不透明度（0〜1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Cards", meta = (ClampMin = "0", ClampMax = "1"))
	float LockedStageEntryOpacity = 0.45f;

	/** カルーセルの左右のカードの大きさ。中央のカードに対する倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Cards", meta = (ClampMin = "0"))
	float CarouselSideCardScale = .72f;

	/** ロック中または次のステージカードに使う彩度倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Cards", meta = (ClampMin = "0"))
	float DimmedCardSaturation = .18f;

	/** 前のステージカードに使う彩度倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Cards", meta = (ClampMin = "0"))
	float PreviousCardSaturation = .5f;

	/** 次のステージカードの通常不透明度（0～1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select", meta = (ClampMin = "0", ClampMax = "1"))
	float NextCardOpacity = .38f;

	/** 特別コイン・図鑑登録の「取得数 / 総数」を表示するTextBlockと、クリア済みのときだけ出すCLEAR表示。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName CoinProgressTextWidgetName;

	/** WBPで図鑑進捗欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName EncyclopediaProgressTextWidgetName;

	/** WBPでクリア済みバッジを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName ClearBadgeWidgetName;

	/** 開始／戻るボタン背面の枠Image。フォーカス中の方を選択テクスチャにします。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName StartButtonFrameImageName;

	/** WBPでキャンセルボタンの枠画像を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName CancelButtonFrameImageName;

	/** 選択中の操作ボタンに表示する画像。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	TObjectPtr<class UTexture2D> ButtonSelectedTexture;

	/** 通常時の操作ボタンに表示する画像。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	TObjectPtr<class UTexture2D> ButtonNormalTexture;

	/** WBPでステージ一覧を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName StageListWidgetName;

	/** WBPで選択ステージの状態欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName StageStatusWidgetName;

	/** WBPで選択ステージの進捗欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName StageProgressWidgetName;

	/** WBPで前へ送るボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName PreviousButtonName;

	/** WBPで次へ送るボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|Bindings")
	FName NextButtonName;

	/** ステージ名を表示する任意名のTextBlockです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName StageNameTextWidgetName;

	/** ステージ説明を表示する任意名のTextBlockです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName StageDescriptionTextWidgetName;

	/** 捕獲目標数を表示する任意名のTextBlockです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName TargetCaptureCountTextWidgetName;

	/** ステージサムネイルを表示する任意名のImageです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName StageThumbnailImageWidgetName;

	/** ステージ写真（StageConfig.Photo）を表示する任意名のImageです。写真がないステージでは畳みます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName StagePhotoImageWidgetName;

	/** ステージ開始用の任意名Buttonです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName StartStageButtonWidgetName;

	/** 選択を閉じる任意名Buttonです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Lobby Widget References")
	FName CancelButtonWidgetName;

	// ---- CRT演出（表示専用。選択・出発の処理や表示値には関わりません。名前が空・未配置なら演出しません） ----

	/** 画面を開いたときに受信演出（Transition）を再生するUBoarCRTScreenの名前。ACFの遷移が終わってから再生します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	TArray<FName> ShowSignalScreenNames;

	/** 左右でステージを切り替えたときに「チャンネル切替」の信号演出を再生するUBoarCRTScreenの名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	TArray<FName> ChannelSignalScreenNames;

	/** 左右でステージを切り替えたときに光の走査を出す発光用UBoarCRTImageの名前（情報パネルなど）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	TArray<FName> ChannelGlowNames;

	/** 前のステージへ切り替えたときに光らせる矢印の発光用UBoarCRTImageの名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	FName PreviousArrowGlowName;

	/** 次のステージへ切り替えたときに光らせる矢印の発光用UBoarCRTImageの名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	FName NextArrowGlowName;

	/** 出発を決定した瞬間に光らせる発光用UBoarCRTImageの名前（出発ボタン・ジオラマ周りなど）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Select|CRT")
	TArray<FName> DepartGlowNames;

private:
	/** カードからジオラマの描画参照を外し、画面外のプレビューを破棄します。 */
	void ReleasePreviews();
	/** この画面の表示期間だけ保持するジオラマ。編集用設定はWidgetのClass Defaultsに残します。 */
	UPROPERTY(Transient)
	FStageDioramaCache Previews;

	UFUNCTION()
	void RefreshSelectedStage();

	/** 名前で指定したCRT Screenへ信号演出を送ります。bWaitVisibleなら画面遷移（ACF）の終了を待ちます。 */
	void PlayCRTSignals(const TArray<FName>& ScreenNames, EBoarCRTSignal Signal, bool bWaitVisible) const;

	/** 名前で指定した発光Imageを、Presetに従って光らせます。 */
	void PlayCRTGlows(const TArray<FName>& GlowNames, EBoarCRTSignal Signal) const;

	/** 画面を閉じるとき、再生中・待機中のCRT演出を止めます（次に開いたときへ残さないため）。 */
	void StopCRTPresentation() const;

	void FocusSelection();
	void StepStage(int32 Direction);
	void RefreshCarousel();
	/** 切り替えを進め、見えなくなった瞬間に選択を確定して表示を入れ替えます。 */
	void AnimateDioramaSwitch(float DeltaTime);
	/** 切り替えの見え方を中央カードの大きさと不透明度へ反映します。 */
	void ApplyDioramaSwitchLook();
	/** 表示中で切り替え中でないステージのジオラマだけを回し、他は止めます。 */
	void UpdatePreviewTurntables();
	/** 左右入力によるジオラマの縮小・フェードアウト → 入れ替え → フェードインの進行。 */
	FStageDioramaSwitch DioramaSwitch;

	UFUNCTION()
	void SelectStage(int32 Index);

	UFUNCTION()
	void ChooseStage(int32 Index);

	UFUNCTION()
	void PreviousStage();

	UFUNCTION()
	void NextStage();

	/** ステージ選択・解放・進捗の表示データを管理するPresenter。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarStageSelectPresenter> Presenter;

	/** リスト表示でステージ選択に使う項目一覧。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarLoadoutEntry>> StageEntries;

	/** ステージ候補を一覧表示するコンテナ。 */
	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> StageList;

	/** 選択中のステージの解放やクリア状態を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StageStatus;

	/** 選択中のステージの収集進捗を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StageProgress;

	/** 前のステージへ移動するボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> PreviousButton;

	/** 次のステージへ移動するボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> NextButton;

	/** 表示直後のフォーカス設定を次のTickに持ち越すか。 */
	bool bInitialFocusPending = false;
	/** ステージ送りが自前でSEを鳴らす間、フォーカス変更側の共通SEを抑止する。 */
	bool bStageStepInProgress = false;

	UFUNCTION()
	void OpenEncyclopedia();

	UFUNCTION()
	void FocusEncyclopedia();

	/** 図鑑画面を開くボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> EncyclopediaButton;

	void ResolveWidgetReferences();
	void UpdateActionHighlight();
	void RefreshStatusBadge(bool bCleared);
	/** 開始ボタンが直近にホバー状態だったか。 */
	bool bStartHovered = false;
	/** キャンセルボタンが直近にホバー状態だったか。 */
	bool bCancelHovered = false;
	/** 現在強調している画面操作。 */
	int32 HighlightedAction = INDEX_NONE - 1;

	UFUNCTION()
	void HandleStartStageClicked();

	UFUNCTION()
	void HandleCancelClicked();

	/** 選択中のステージ名を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StageNameText;

	/** 選択中のステージの説明を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StageDescriptionText;

	/** クリアに必要な捕獲目標数を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TargetCaptureCountText;

	/** 選択中のステージのサムネイルを表示する画像。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> StageThumbnailImage;

	/** 選択中のステージの写真を表示する画像。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> StagePhotoImage;

	/** 選択中のステージへ出発するボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> StartStageButton;

	/** ステージ選択を閉じるボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> CancelButton;
};
