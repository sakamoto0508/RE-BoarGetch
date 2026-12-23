#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarControlsWidget.generated.h"

class ABoarPlayerController;
class UBoarCRTScreen;
class UButton;
class UInputAction;
class UInputMappingContext;
class UPanelWidget;
class UScrollBox;
class UTextBlock;

/** 操作一覧のカテゴリ。表示する列と見出しを決めます。 */
UENUM(BlueprintType)
enum class EBoarControlsCategory : uint8
{
	Movement,
	Gadget,
	System
};

/**
 * 操作一覧の1項目。操作名・カテゴリ・補足と、表記に使うInputActionだけを持ちます。
 * キーそのものは持ちません（Enhanced InputのMapping Contextが正本）。表示順は配列の順です。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarControlsEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls")
	EBoarControlsCategory Category = EBoarControlsCategory::Movement;

	/** 操作名（例「ジャンプ／二段ジャンプ」）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls")
	FText Label;

	/** 操作名の下に小さく出す補足（使える場所など）。空なら出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls", meta = (MultiLine = true))
	FText Note;

	/** 表記に使うAction。複数あれば1つの表記に並べます（装備スロット1〜4など）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls")
	TArray<TObjectPtr<UInputAction>> Actions;

	/** 押しながら使うAction（例：ガジェット切替の修飾キー）。押していないと操作が成立しないものだけに設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls")
	TObjectPtr<UInputAction> HoldAction;
};

/** 出現・終了・タブ切替の演出の調整値。閲覧中の描画は止めたまま（本文を揺らさない）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarControlsFxSettings
{
	GENERATED_BODY()

	/** 出現の長さ（秒）。線が伸び、枠が上下に開き、本文が現れる。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", Units = "s"))
	float IntroDuration = 0.22f;

	/** 終了の長さ（秒）。0なら即座に消す。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", Units = "s"))
	float OutroDuration = 0.16f;

	/** タブ切替で本文を差し替えるときの短い信号の長さ（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0", Units = "s"))
	float SwitchDuration = 0.14f;

	/** 出現時のCRT信号演出の強さ（共通のCRT Screenへ渡す倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0"))
	float SignalStrength = 0.6f;

	/** 出現・切替の水平ノイズの最大ずれ（px）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0"))
	float NoiseOffset = 6.0f;

	/** 上下キー・スティック1回分のスクロール量（px）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fx", meta = (ClampMin = "0.0"))
	float ScrollStep = 120.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBoarControlsClosed);

/**
 * 研究所マニュアル型の操作一覧（閲覧専用）。TitleとPauseで共有します。
 * 入力表記はUBoarInputDisplayLibraryでMapping Contextから求め、キーの対応表は持ちません。
 * 開いた元の画面（UIFlow・Title Controller）が親画面・Focus・入力モード・Pauseを管理し、このWidgetは表示とタブ・戻るの通知だけを持ちます。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarControlsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 戻る操作（×・Esc・戻るボタン）を受けた通知。閉じる処理は受け取った側が行います。 */
	UPROPERTY(BlueprintAssignable, Category = "Controls")
	FOnBoarControlsClosed OnClosed;

	/** 表示を始めます。bGamepadは最初に開くタブ（最後に使った入力機器）。以後は手動の切替だけでタブが変わります。 */
	void Open(bool bGamepad);

	/** タブを切り替えます（手動の選択）。同じタブなら何もしません。 */
	UFUNCTION(BlueprintCallable, Category = "Controls")
	void SelectDevice(bool bGamepad);

	/** ゲームパッドのタブを表示中か。 */
	UFUNCTION(BlueprintPure, Category = "Controls")
	bool IsShowingGamepad() const { return bShowingGamepad; }

	/** 戻る操作の通知を送ります。 */
	UFUNCTION(BlueprintCallable, Category = "Controls")
	void RequestClose();

	/**
	 * 画面から外します。入力は直ちに受けなくなり、bImmediateでなければ短い終了演出の後に外れます。
	 * 演出の完了を待つ処理は無いので、Level遷移などの中断では bImmediate で呼びます。
	 */
	void Dismiss(bool bImmediate);

	/** 掲載する項目（表示順）。 */
	const TArray<FBoarControlsEntry>& GetEntries() const { return Entries; }

	/** Index番目の項目の入力表記（bGamepadの機器）。 */
	FText GetEntryInputLabel(int32 Index, bool bGamepad) const;

	/** 入力表記に使うMapping Context（優先度順）。Gameplay用Contextが無効なTitle・Pauseでも、Controllerの設定から求めます。 */
	void GetMappingContexts(TArray<const UInputMappingContext*>& OutContexts) const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/** 掲載する操作（表示順）。キーはここに書かず、Actionの参照だけを持ちます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls")
	TArray<FBoarControlsEntry> Entries;

	/**
	 * Mapping Contextの参照元。開いたControllerがこのクラス（Gameplay用Controller）でないとき（Title）に、
	 * このクラスのClass Defaultsに設定されたContextから表記を求めます。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls")
	TSubclassOf<ABoarPlayerController> MappingSource;

	/** 1項目分の行。中のTextBlock「NameText」「NoteText」「KeyText」と、入力表記の枠「KeyChip」を名前で探します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls")
	TSubclassOf<UUserWidget> RowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Controls")
	FBoarControlsFxSettings Fx;

	/** 入力表記の文字色。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls|Style")
	FSlateColor KeyColor = FLinearColor(1.0f, 0.6f, 0.12f, 1.0f);

	/** 割り当てが無い（未設定）表記の文字色。強調しないよう暗くします。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls|Style")
	FSlateColor UnassignedColor = FLinearColor(0.3f, 0.42f, 0.5f, 1.0f);

	/** 選択中タブの文字色。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls|Style")
	FSlateColor SelectedTabColor = FLinearColor(0.012f, 0.04f, 0.08f, 1.0f);

	/** 選択していないタブの文字色。 */
	UPROPERTY(EditDefaultsOnly, Category = "Controls|Style")
	FSlateColor NormalTabColor = FLinearColor(0.38f, 0.72f, 0.82f, 1.0f);

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MovementList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GadgetList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SystemList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UScrollBox> ContentScroll;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> GamepadTab;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> KeyboardTab;

	/** 選択中タブの塗り（形で選択状態を示す）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GamepadTabSelected;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyboardTabSelected;

	/** 選択中タブの下の三角マーカー。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> GamepadTabMarker;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyboardTabMarker;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GamepadTabLabel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyboardTabLabel;

	/** 戻るボタン（マウス用。キー・ゲームパッドは戻る操作で閉じる）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> BackButton;

	/** 戻る操作のキー表記（最後に使った機器に合わせる）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> BackKeyText;

	/** 開閉の演出で上下に開く枠。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ManualBody;

	/** 出現時に遅れて現れ、タブ切替で一瞬乱れる本文。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ManualContent;

	/** 出現・終了の信号線。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ManualScanLine;

	/** 背後の画面を沈め、クリックを受け止める幕。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ManualBackdrop;

	/** 出現時の信号演出（RGB分離・水平ノイズ）を再生するCRT Screen。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBoarCRTScreen> ManualScreen;

private:
	enum class EPhase : uint8
	{
		Hidden,
		Intro,
		Stable,
		Outro
	};

	/** 1行分の表示部品。 */
	struct FRowParts
	{
		TWeakObjectPtr<UTextBlock> Key;
		TWeakObjectPtr<UWidget> Chip;
	};

	UFUNCTION()
	void HandleGamepadTabClicked();

	UFUNCTION()
	void HandleKeyboardTabClicked();

	void BuildRows();
	void RefreshLabels();
	void RefreshTabs();
	void RefreshBackHint();
	void ApplyFx();
	UPanelWidget* GetList(EBoarControlsCategory Category) const;

	TArray<FRowParts> Rows;
	EPhase Phase = EPhase::Hidden;
	float PhaseAge = 0.0f;
	/** タブ切替の演出の経過（負なら再生していない）。 */
	float SwitchAge = -1.0f;
	bool bShowingGamepad = false;
	/** 戻る操作の表記に使う、最後に使った入力機器。タブとは独立。 */
	bool bLastInputGamepad = false;
	bool bRowsBuilt = false;
};
