#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarGadgetUnlockRevealWidget.generated.h"

class UAudioComponent;
class UBoarCRTMenuEntry;
class UBoarGadgetPortraitImage;
class UButton;
class UImage;
class UPanelWidget;
class UProgressBar;
class USoundBase;
class UTextBlock;
class UTexture2D;

/** 解放演出に表示する、解放が成立したガジェットの情報です（表示するだけ。解放状態は持ちません）。 */
struct FBoarGadgetUnlockRevealData
{
	FName GadgetId;
	FText Name;
	FText Role;
	FText Description;
	/** 紹介画像（借用）。nullptrならWidgetのPlaceholderを使います。 */
	UTexture2D* Portrait = nullptr;
};

/** 解放演出の段階です。時間で順に進み、スキップすると確認待ちへ飛びます。 */
UENUM()
enum class EBoarUnlockRevealPhase : uint8
{
	Idle,
	/** 認証ウィンドウの出現。 */
	Opening,
	/** 下から上へ、ホログラムの形成。 */
	HologramBuild,
	/** 上から下へ、カラー画像への実体化。 */
	Materialize,
	/** 解放成功（黄色のリング・見出しの切り替え・成功SE）。 */
	Success,
	/** 画像を紹介の大きさにし、下の詳細欄へ名前と説明を出す。 */
	Introduce,
	/** 確認の入力を待つ（自動では閉じない）。 */
	AwaitConfirm,
	/** 確認後、閉じる途中。 */
	Closing,
};

DECLARE_MULTICAST_DELEGATE(FOnBoarUnlockRevealFinished);

/**
 * ガジェットギアの解放演出（認証→ホログラム形成→実体化→解放成功→ガジェット紹介→確認待ち）を出すモーダル画面です。
 * 解放と保存が成功した後に、装備画面（UBoarLoadoutWidget）が開きます。この画面は解放状態を変えず、保存もしません。
 *
 * 見た目は経過時間（実時間）だけで決まり、各段階の時間・色・強さはClass Defaultsで調整します。
 * 紹介画像は解放タブと同じ共通UI Material（UBoarGadgetPortraitImage）で、形成・実体化の範囲を動かして描きます。
 * スキップは最終状態をそのまま描くだけなので、古いアニメーションの完了通知が後から作用することはありません。
 *
 * 入力：表示中はすべてのキーをこの画面で受け、背後の画面へ流しません。演出中の決定・戻るはスキップ（確認待ちへ）、
 * 確認待ちの決定・戻る（押して離したとき）と確認ボタンで閉じます。1回の入力でスキップと終了が同時に起きることはありません。
 *
 * Widgetの名前（WBPで用意します）：Backdrop, Window, Text_Heading, Text_SubHeading, Image_Projector,
 * Image_ProjectorBeam, Progress_Build, Image_Portrait, Image_SuccessRing, SparkPanel, InfoPanel, Text_GadgetName,
 * Text_GadgetRole, Text_GadgetDescription, Text_UnlockNote, ConfirmEntry, Button_Confirm, Text_Guide。無いものは使いません（演出は最後まで進みます）。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarGadgetUnlockRevealWidget : public UUserWidget
{
	GENERATED_BODY()
	/** オフスクリーン撮影で、途中の時刻を描くため（検証用）。 */
	friend class UBoarUIAuthoringLibrary;
	friend class FBoarGadgetUnlockRevealTest;

public:
	/** 演出を始めます。表示中（Idle以外）なら何もせずfalse（同じ演出を重ねて始めない）。 */
	bool StartReveal(const FBoarGadgetUnlockRevealData& Data);

	/** 演出中ならスキップして確認待ちへ（成功SEが未再生なら1回だけ鳴らす）。確認待ち・閉じる途中では何もしません。 */
	void SkipToConfirm();

	/** 確認待ちのときだけ閉じ始めます。2回目以降は何もしません。 */
	void Confirm();

	EBoarUnlockRevealPhase GetPhase() const { return Phase; }
	FName GetGadgetId() const { return GadgetId; }
	/** 演出中または確認待ち（＝背後の画面を操作させない間）。 */
	bool IsActive() const { return Phase != EBoarUnlockRevealPhase::Idle; }

	/** 閉じ終えたとき（1回だけ）。受け取った側がこの画面を外し、背後の画面へフォーカスを戻します。 */
	FOnBoarUnlockRevealFinished OnFinished;

	/** 最後まで進めたときの合計（確認待ちになるまで）の秒数。 */
	float GetRevealDuration() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	// ---- 時間（秒）。合計で約3秒。 ----
	/** 認証ウィンドウの出現。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float OpeningDuration = 0.5f;
	/** ホログラムの形成（下から上へ）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float HologramBuildDuration = 1.1f;
	/** カラー画像への実体化（上から下へ）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float MaterializeDuration = 0.6f;
	/** 解放成功のリング・粒子。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float SuccessDuration = 0.4f;
	/** 画像を紹介の位置と大きさへ動かす時間。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float PortraitMoveDuration = 0.3f;
	/** 名前・説明・確認ボタンが出る時間（画像の移動と同時に始まる）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.05"))
	float InfoRevealDuration = 0.3f;
	/** 確認後に閉じる時間。 */
	UPROPERTY(EditDefaultsOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float CloseDuration = 0.15f;

	// ---- 見た目 ----
	/** ホログラム・投影台・進捗バーのシアン。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look")
	FLinearColor HologramColor = FLinearColor(0.22f, 0.85f, 1.f, 1.f);
	/** 見出しの色（成功の前）。装備画面の見出しと同じ白。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look")
	FLinearColor HeadingColor = FLinearColor(0.94f, 0.98f, 1.f, 1.f);
	/** 解放成功と役割のアクセント。装備画面の役割と同じアンバー。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look")
	FLinearColor AccentColor = FLinearColor(1.f, 0.62f, 0.08f, 1.f);
	/** 走査線の幅（画像の高さに対する割合）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.002", ClampMax = "0.2"))
	float ScanBandWidth = 0.018f;
	/** 走査線の明るさ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0"))
	float ScanGlow = 1.f;
	/** ホログラムの発光の強さ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0"))
	float HologramGlow = 1.1f;
	/** 解放成功の瞬間に画像の輪郭を黄色く光らせる最大の強さ（画像が見えなくなるほど強くしない）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SuccessGlow = 0.9f;
	/** 背後の研究所UIを暗くする強さ（0〜1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BackdropOpacity = 0.72f;
	/** 出現時のウィンドウの大きさ（1で等倍）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float OpeningScale = 0.94f;
	/** 紹介のときに画像を動かす量（px、ウィンドウ中央から）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look")
	FVector2D PortraitIntroOffset = FVector2D(-250.f, 10.f);
	/** 紹介のときの画像の大きさ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.3", ClampMax = "1.5"))
	float PortraitIntroScale = 0.82f;
	/** 成功のリングが広がる大きさ（開始→終了）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look")
	FVector2D SuccessRingScale = FVector2D(0.55f, 1.35f);
	/** 光の粒が飛ぶ距離（px）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0"))
	float SparkDistance = 190.f;

	// ---- 文言（ガジェット固有の文言はガジェット定義から取ります） ----
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText AuthenticatingHeading;
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText UnlockedHeading;
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText UnlockedSubHeading;
	/** 役割の表記。{Role} にガジェット定義の役割が入ります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText RoleFormat;
	/** 紹介の最後に添える一文（全ガジェット共通）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText UnlockNote;
	/** 確認待ちの操作表記。{Key} に今の入力機器の決定キーが入ります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText ConfirmFormat;
	/** 演出中の操作表記。{Key} に今の入力機器の決定キーが入ります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Text")
	FText SkipFormat;

	// ---- SE（未設定なら鳴らさずに演出だけ進めます） ----
	/** ホログラム形成中だけ鳴らす音（形成の開始で鳴らし、実体化の終わり・スキップ・破棄で止めます）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> HologramBuildSound;
	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.0"))
	float HologramBuildVolume = 0.6f;
	/** 解放成功の音（カラーになった瞬間に1回だけ）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> UnlockSuccessSound;
	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.0"))
	float UnlockSuccessVolume = 0.9f;

public:
	UBoarGadgetUnlockRevealWidget(const FObjectInitializer& ObjectInitializer);

private:
	/** 経過時間から段階を決め、段階が変わったときの処理（SE）をします。 */
	void Advance(float NewElapsed);
	void EnterPhase(EBoarUnlockRevealPhase NewPhase);
	/** 経過時間の見た目を描きます（同じ時刻なら何度呼んでも同じ見た目）。 */
	void ApplyVisuals();
	void ApplyStaticContent();
	/** 確認ボタンを、枠（ConfirmEntry）があれば枠ごと出し入れします。 */
	void ShowConfirm(bool bShown, bool bClickable);
	/** 最下段の操作表記を、今の段階と入力機器に合わせます。 */
	void RefreshGuide();
	void PlaySuccessOnce();
	void StopBuildSound();
	void FinishClose();
	/** 段階の境目（秒）。 */
	float BuildStart() const;
	float MaterializeStart() const;
	float SuccessStart() const;
	float IntroduceStart() const;

	UFUNCTION()
	void HandleConfirmClicked();

	/** 演出の開始からの経過（実時間、秒）。 */
	float Elapsed = 0.f;
	/** 閉じ始めてからの経過（秒）。 */
	float CloseElapsed = 0.f;

	EBoarUnlockRevealPhase Phase = EBoarUnlockRevealPhase::Idle;
	FName GadgetId;
	FText GadgetName;
	FText GadgetRole;
	FText GadgetDescription;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> PortraitTexture;

	/** 成功SEを鳴らしたか（スキップでも1回だけ）。 */
	bool bSuccessPlayed = false;
	/** スキップ中（形成のSEを鳴らし始めない）。 */
	bool bSkipping = false;
	/** 閉じ終えた通知を送ったか。 */
	bool bFinished = false;
	/** 確認待ちで押されたキー（離したときに閉じる）。押していなければ空。 */
	FKey PendingConfirmKey;
	/** 決定キーの表記をゲームパッドで出しているか。 */
	bool bGamepadLabels = false;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BuildSoundComponent;

	UPROPERTY(Transient) TObjectPtr<UWidget> Backdrop;
	UPROPERTY(Transient) TObjectPtr<UWidget> Window;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Heading;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SubHeading;
	UPROPERTY(Transient) TObjectPtr<UImage> Projector;
	UPROPERTY(Transient) TObjectPtr<UImage> ProjectorBeam;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> BuildProgress;
	UPROPERTY(Transient) TObjectPtr<UBoarGadgetPortraitImage> Portrait;
	UPROPERTY(Transient) TObjectPtr<UImage> SuccessRing;
	UPROPERTY(Transient) TObjectPtr<UPanelWidget> SparkPanel;
	UPROPERTY(Transient) TObjectPtr<UWidget> InfoPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RoleText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DescriptionText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NoteText;
	UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(Transient) TObjectPtr<UBoarCRTMenuEntry> ConfirmFrame;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> GuideText;
};
