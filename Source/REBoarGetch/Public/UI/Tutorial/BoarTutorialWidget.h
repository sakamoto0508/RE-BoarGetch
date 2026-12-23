#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "BoarTutorialWidget.generated.h"

class UImage;
class UPanelWidget;
class UTextBlock;
class UTexture2D;

/** 説明がクリックされた通知（停止型で画面をクリック）。閉じてよいかの判断と終了通知は表示側（Presenter）が行います。 */
DECLARE_MULTICAST_DELEGATE(FOnBoarTutorialConfirmClicked);

/** 表示を下げるときの演出。進行（停止理由・入力・保存）は演出の前に済んでいて、演出は見た目だけです。 */
enum class EBoarTutorialHideStyle : uint8
{
	/** 正常終了：短い信号切断で背景と文字が消え、枠の残光が消える。 */
	Normal,
	/** 実践成功：枠が短く強く光り、成功のパルスの後に正常終了と同じく消える。 */
	Success,
	/** OFF・中断・Stage終了：演出を省いた短いフェード。 */
	Abort,
};

/** 表示・終了の演出の時間と強さ（実時間）。WBPのClass Defaultsで調整します。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarTutorialFxSettings
{
	GENERATED_BODY()

	/** 出現：ラインが出て、水平ノイズ・色ずれの後に枠と背景が開き、文字が安定するまで（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float IntroDuration = 0.22f;
	/** 正常終了：信号切断から枠の残光が消えるまで（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float OutroDuration = 0.16f;
	/** 中断のフェード（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float AbortDuration = 0.08f;
	/** 実践成功の発光（秒）。この後に正常終了の演出が続きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float SuccessFlashDuration = 0.3f;
	/** 出現・終了の水平ノイズの振れ幅（Slate単位）。0で揺らさない。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float NoiseOffset = 7.f;
	/** 出現でCRT Screenへ送る信号演出の強さ（水平Glitch・RGB分離。CRTの設定がOFFなら出ません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SignalStrength = 0.8f;
	/** 終了でCRT Screenへ送る信号演出の強さ。強い乱れは通信の開始だけにするため、出現より弱くします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float OutroSignalStrength = 0.35f;
	/** 表示中の枠の輝度の揺らぎ（0〜1）。本文は揺らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FrameFlicker = 0.14f;
	/** 輪郭に沿って光が流れる間隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.5", Units = "s"))
	float GlintInterval = 3.2f;
	/** 光が輪郭を流れる時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.1", Units = "s"))
	float GlintDuration = 0.7f;
	/** Bの通信波形の速さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0"))
	float WaveSpeed = 6.f;
	/** Cの強調枠の脈動の周期（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.2", Units = "s"))
	float FocusPulsePeriod = 1.6f;
	/** Cの強調枠の脈動の強さ（0〜1）。点滅にならない控えめな値にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FocusPulseAmount = 0.3f;
	/** Cの表示開始・成功時に枠から広がる発光の時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.05", Units = "s"))
	float FocusRippleDuration = 0.45f;
	/** Cの広がる発光の最終的な大きさ（枠に対する倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float FocusRippleScale = 1.18f;
};

/** 表示に渡す内容。定義の文言と、表示側がEnhanced Inputから求めた入力表記です。 */
struct FBoarTutorialWidgetContent
{
	FBoarTutorialDefinition Definition;
	/** 説明する操作の入力表記（Aの中心、Bの補足）。InputActionが無ければ空。 */
	FText InputLabel;
	/** 閉じる入力の表記（例「○」「左クリック」）。確認入力で閉じない説明では空。 */
	FText ConfirmLabel;
	/** 閉じる入力がマウスのボタン（キーボード・マウス操作の左クリック）か。表記をマウスの絵にします。 */
	bool bConfirmWithMouse = false;
	/** 確認入力・クリックで閉じられる説明か。 */
	bool bConfirmable = false;
	/** 停止型。背景を軽く暗くして、読む間は止まっていることを伝えます。 */
	bool bDimBackground = false;
	/** C：強調するMenuの項目。 */
	TWeakObjectPtr<UWidget> FocusTarget;
	/** Bの見出しの差し替え（試用完了などの達成通知）。空ならWBPの見出し（LAB SUPPORT）。 */
	FText HeaderOverride;
	/** 達成通知として、Bの見出しを成功色（アンバー）にします。 */
	bool bSuccessAccent = false;
	/** Bの見出しの左のアイコンの差し替え（例：ギアチップ）。空ならWBPの通信アイコン。 */
	TWeakObjectPtr<UTexture2D> HeaderIcon;
};

/**
 * チュートリアルA（操作ガイド）・B（研究所からのCRT通信）・C（Menu対象の強調）の共通表示です。
 * 1つのWidgetの中で見せ方を切り替え、見た目（CRTの枠・色・書体・信号演出）はWBPで作ります。
 * 表示・入力表記の差し替え・停止型のクリックの通知・出現/終了の演出だけを担当し、
 * 確認済みの保存、Gameplayの停止、入力モード、次の説明の表示は持ちません（Presenter・UIFlowの担当）。
 * Bind先が無い部品は使わずに表示するので、C++だけでも生成できます（自動テスト用）。
 */
UCLASS(Blueprintable)
class REBOARGETCH_API UBoarTutorialWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 内容を差し込み、フェードインで表示します。 */
	void ShowPresentation(const FBoarTutorialWidgetContent& Content);
	/** 入力機器の切り替えで、入力表記だけを差し替えます。 */
	void SetInputLabels(const FText& InputLabel, const FText& ConfirmLabel, bool bConfirmWithMouse);
	/** 表示中の本文だけを差し替えます（本文中の入力表記を、使用デバイスの切替に合わせるため）。演出はやり直しません。 */
	void SetMessage(const FText& Message);
	/** 終了演出を再生してからViewportから外します（実時間）。以後このWidgetからは通知しません。 */
	void HidePresentation(EBoarTutorialHideStyle Style = EBoarTutorialHideStyle::Normal);
	/** 停止型でクリックされた通知。 */
	FOnBoarTutorialConfirmClicked OnConfirmClicked;

	/** 強調の対象が今も画面に出ているか（破棄・非表示・Menuを閉じた後はfalse）。 */
	bool IsFocusTargetDisplayed() const;
	/**
	 * Widgetが画面に出ているか（自身と親がすべて表示中で、属する画面がViewportにある）。
	 * bRequireViewportがfalseなら、Viewportの無い自動テスト用に表示状態だけを見ます。
	 */
	static bool IsWidgetDisplayed(const UWidget* Target, bool bRequireViewport = true);
	/** 表示している見せ方。 */
	EBoarTutorialPresentation GetPresentation() const { return Presentation; }
	/** 現在の入力表記（テスト・確認用）。 */
	const FText& GetInputLabel() const { return InputLabel; }
	const FText& GetConfirmLabel() const { return ConfirmLabel; }
	bool IsHiding() const { return bHiding; }
	/** Bの見出しのアイコンを知らせの絵に差し替えているか（テスト・確認用）。 */
	bool IsHeaderIconReplaced() const { return bHeaderIconReplaced; }
	/** 強調の対象の表示判定で、Viewportにあることを求めるか（Viewportの無いオフスクリーン撮影・自動テストではfalse）。 */
	void SetFocusRequiresViewport(bool bRequire) { bFocusRequiresViewport = bRequire; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	/** 停止型の表示中は、画面のどこを左クリックしても閉じる（カーソルが出ている間のマウス操作）。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// ---- A：操作ガイド ----
	/** Aの外枠。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GuidePanel;
	/** Aの入力チップ（入力表記の枠）。説明する入力が無ければ隠します。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GuideInputChip;
	/** Aの入力チップと説明の間の区切り線。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GuideDivider;
	/** Aの入力表記（キーの枠の中の文字）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GuideKeyText;
	/** Aの短い操作名・説明。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GuideMessageText;
	/** Aの閉じる操作の行（入力の枠＋「閉じる」）。閉じられない説明では隠します。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GuideConfirmRow;
	/** Aの閉じる入力のキー表記（ゲームパッドの○など）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GuideConfirmKeyText;
	/** Aの閉じる入力のマウスの絵（左ボタンを強調）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GuideConfirmMouseIcon;
	/** Aの「閉じる」「クリックで閉じる」。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GuideConfirmText;

	// ---- B：CRT通信 ----
	/** Bの外枠。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CommunicationPanel;
	/** Bの見出し（LAB SUPPORT）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CommunicationHeaderText;
	/** Bの見出しの左のアイコン。変数でない部品なら CommunicationHeaderIconName の名前で探します。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CommunicationHeaderIcon;
	/** CommunicationHeaderIconを変数にしていないWBPで、見出しの左のアイコンを探す名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FName CommunicationHeaderIconName = TEXT("CommSignalIcon");
	/** Bの本文。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CommunicationMessageText;
	/** Bの本文の横の操作チップ（説明する入力Actionがある通信だけ表示。閉じる操作とは別）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CommunicationInputChip;
	/** Bの下段（閉じる操作）。閉じる操作が無い通信では段ごと隠します。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CommunicationFooterRow;
	/** Bの入力表記（操作チップの中の文字）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CommunicationKeyText;
	/** Bの閉じる操作の行。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CommunicationConfirmRow;
	/** Bの閉じる入力のキー表記。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CommunicationConfirmKeyText;
	/** Bの閉じる入力のマウスの絵。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CommunicationConfirmMouseIcon;
	/** Bの「閉じる」「クリックで閉じる」。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CommunicationConfirmText;

	// ---- C：Menu強調 ----
	/** Cの部品を置くCanvas。対象の位置へ枠と吹き出しを動かします。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusPanel;
	/** 対象を囲む枠（FocusPanelのCanvasの子）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusFrame;
	/** 補足の吹き出し（FocusPanelのCanvasの子）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusCallout;
	/** 吹き出しの文。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FocusMessageText;
	/** 表示開始・成功時に枠から広がる発光（FocusPanelのCanvasの子、枠と同じ位置）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusRipple;
	/** 対象を指す短い三角形（FocusPanelのCanvasの子）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusMarker;
	/** 吹き出しから対象への接続ライン（FocusPanelのCanvasの子）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> FocusLink;

	/** 停止型の背景の暗転。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Dimmer;

	/** Bの見出し。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FText CommunicationHeader = NSLOCTEXT("BoarTutorial", "LabSupport", "LAB SUPPORT");
	/** 達成通知（試用完了など）の見出しの色。成功・解放はアンバーで、通常のシアンと区別します（UI仕様の達成色 #FFCC60）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FSlateColor SuccessHeaderColor = FSlateColor(FLinearColor(FColor(255, 204, 96)));
	/** ゲームパッドのキーで閉じるときの文（キーの枠の横に出します）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FText ConfirmActionText = NSLOCTEXT("BoarTutorial", "ConfirmAction", "閉じる");
	/** マウスの左クリックで閉じるときの文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FText MouseConfirmActionText = NSLOCTEXT("BoarTutorial", "MouseConfirmAction", "クリックで閉じる");
	/** 表示・終了の演出の時間と強さ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FBoarTutorialFxSettings Fx;
	/** 非停止型のB：移動中に視界を塞がないよう、本文を折り返す幅（Slate単位）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "200.0"))
	float CompactMessageWrap = 620.f;
	/** 非停止型のB：本文の文字の大きさ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "10"))
	int32 CompactMessageSize = 20;
	/** 強調の枠を対象の外側へ広げる量（Slate単位）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0"))
	float FocusFramePadding = 10.f;
	/** 吹き出しと対象の間隔（Slate単位）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0"))
	float FocusCalloutGap = 14.f;
	/** 表示開始・終了時に信号演出を送るCRT Screenのきっかけ名（UBoarCRTScreen::FeedbackTags）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	FName SignalFeedbackTag = CRTFeedbackTags::TutorialSignal;

private:
	/** A・B・Cの吹き出しで共通の枠の部品（WBPの名前で探します。無い部品は演出しません）。 */
	struct FFrameParts
	{
		/** 開閉する本体（枠・背景・内容）。 */
		TWeakObjectPtr<UWidget> Body;
		/** シアンの輪郭（輝度を揺らす）。 */
		TWeakObjectPtr<UWidget> Line;
		/** 輪郭に沿って流れる光。 */
		TWeakObjectPtr<UWidget> Glint;
		/** 出現・終了の細いライン（本体の外側に置く）。 */
		TWeakObjectPtr<UWidget> ScanLine;
		/** 文字・入力表示。 */
		TWeakObjectPtr<UWidget> Content;
		/** 実践成功の発光。 */
		TWeakObjectPtr<UWidget> Flash;
	};
	enum class EPhase : uint8 { Hidden, Intro, Stable, Outro };

	/** 枠と吹き出しを、対象の現在の位置へ合わせます。対象が見えなければ隠します。 */
	void UpdateFocusLayout(const FGeometry& MyGeometry);
	void ApplyLabels();
	/** Bの見出しの左のアイコンを差し替えます（nullptrならWBPの絵・色に戻す）。 */
	void ApplyHeaderIcon(UTexture2D* Icon);
	/** 見せ方に合わせて、非停止型のBを小さくします。 */
	void ApplyCompactLayout(bool bCompact);
	FFrameParts FindFrameParts(const TCHAR* Prefix) const;
	/** 出現・表示中・終了の演出を1フレーム分進めます。終了演出を終えたらtrue。 */
	bool TickFx(float DeltaTime);
	void ApplyFrameFx(const FFrameParts& Parts, float DeltaTime) const;
	void ApplyFocusFx();
	float GetHideDuration() const;
	/** 出現・終了の短い信号演出（水平Glitch・RGB分離）をCRT Screenへ送ります。 */
	void PlaySignal(float Strength);

	EBoarTutorialPresentation Presentation = EBoarTutorialPresentation::Communication;
	FText InputLabel;
	FText ConfirmLabel;
	bool bConfirmWithMouse = false;
	bool bConfirmable = false;
	/** 停止型：画面全体でクリックを受けて閉じる。 */
	bool bCloseOnClick = false;
	TWeakObjectPtr<UWidget> FocusTarget;
	EPhase Phase = EPhase::Hidden;
	EBoarTutorialHideStyle HideStyle = EBoarTutorialHideStyle::Normal;
	/** 今の段階の経過と、表示してからの経過（秒、実時間）。 */
	float PhaseAge = 0.f;
	float TotalAge = 0.f;
	/** Cの広がる発光の経過（表示開始・成功時に0から）。 */
	float RippleAge = 0.f;
	/** Cの三角形のマーカーの向き（吹き出しの側から対象へ）。 */
	FVector2D MarkerDirection = FVector2D(-1.f, 0.f);
	/** WBPで設定した本文の折り返し幅・文字の大きさ（非停止型で小さくした後に戻すため）。 */
	float DefaultMessageWrap = -1.f;
	int32 DefaultMessageSize = -1;
	bool bShown = false;
	/** WBPで設定したBの見出しの色（達成通知で成功色にした後、通常の通信で戻すため）。 */
	TOptional<FSlateColor> DefaultHeaderColor;
	/** WBPの見出しの左のアイコンの絵と色（知らせのアイコンにした後、通常の通信で戻すため）。 */
	TOptional<FSlateBrush> DefaultHeaderIconBrush;
	FLinearColor DefaultHeaderIconColor = FLinearColor::White;
	bool bHeaderIconReplaced = false;
	bool bHiding = false;
	bool bFocusRequiresViewport = true;
};
