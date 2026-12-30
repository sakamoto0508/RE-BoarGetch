#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineBaseTypes.h"
#include "Rendering/RetroRenderTypes.h"
#include "RetroCompareActor.generated.h"
class URetroRenderComponent;
class URetroDebugWidget;
class URetroStatusWidget;
class APlayerController;

/**
 * プリセットを切り替えて見比べるための検証用Actor。Levelに置いたときだけ働く。
 * デバッグUI（Ctrl+Alt+F7）と、全プリセットのスクリーンショット撮影を持つ。既存のGameMode・Controller・Camera・Mapは変更しない。
 */
UCLASS(NotBlueprintable)
class RETRORENDER_API ARetroCompareActor : public AActor
{
 GENERATED_BODY()
public:
 ARetroCompareActor();
 /** このActorのWorldにプリセットを適用する描画Component。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Retro") TObjectPtr<URetroRenderComponent> Renderer;
 /** デバッグUIとプリセット表示を出すか。Shippingでは常に出さない。 */
 UPROPERTY(EditAnywhere, Category="Retro|Debug") bool bEnableDebugUI = true;
 /**
  * 撮影の間だけ、ゲームをPauseしてカメラを固定するか。プリセット同士を同じ画面で比べるため。終わったら元の状態に戻す。
  * オフにすると、Pause・カメラ・View Targetには一切触れず、動いているゲームをそのまま撮る。
  */
 UPROPERTY(EditAnywhere, Category="Retro|Debug") bool bFreezeGameDuringCapture = true;
 /** デバッグUIを開閉する。メニュー表示中・Pause中・撮影中は開かない（既存メニューの入力モードを奪わないため）。 */
 UFUNCTION(BlueprintCallable, Category="Retro|Debug") void ToggleDebugUI();
 /** 今のプリセットで1枚撮影する。撮影中のPauseとカメラの固定はbFreezeGameDuringCaptureで決まる。 */
 UFUNCTION(BlueprintCallable, Category="Retro|Debug") void CaptureCurrent();
 /** OFF・PS1・N64・PS2・CRTの順に撮影し、終わったら元のプリセット・カメラ・Pause状態に戻す。 */
 UFUNCTION(BlueprintCallable, Category="Retro|Debug") void CaptureAll();
 UFUNCTION(BlueprintPure, Category="Retro|Debug") bool IsCapturing() const { return CaptureIndex >= 0; }
 /** 次に描画するフレームを Saved/Screenshots/Retro/<Label>.png に保存する。カメラとPauseは変えない（自動テスト用）。別の撮影が進行中ならfalse。 */
 UFUNCTION(BlueprintCallable, Category="Retro|Debug") bool RequestLabeledScreenshot(const FString& Label);
 UFUNCTION(BlueprintPure, Category="Retro|Debug") bool IsScreenshotPending() const;
 /** GPUの1フレーム全体の時間（ms）。このポストプロセスだけの計測値ではない。 */
 UFUNCTION(BlueprintPure, Category="Retro|Debug") float GetGPUFrameMilliseconds() const;
 /** ゲームのViewportを指定サイズ（64〜4096px）に固定する。0以下で固定を解除する。Shippingでは何もしない。 */
 UFUNCTION(BlueprintCallable, Category="Retro|Debug") void SetDebugViewportSize(int32 Width, int32 Height);
 UFUNCTION(BlueprintPure, Category="Retro|Debug") FIntPoint GetDebugViewportSize() const;
 virtual void Tick(float DeltaSeconds) override;
protected:
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
 void CloseDebugUI();
 void FreezeGame();
 void ScreenshotProcessed();
 void FinishCapture();
 void RequestImage();
 /** プリセットとパラメータを操作するデバッグUI。初めて開いたときに作る。 */
 UPROPERTY(Transient) TObjectPtr<URetroDebugWidget> DebugUI;
 /** 画面左下に今のプリセット名を出す表示。デバッグUIを開いている間は隠す。 */
 UPROPERTY(Transient) TObjectPtr<URetroStatusWidget> StatusUI;
 /** デバッグUIの入力と撮影の視点に使うローカルPlayer。EndPlayで外す。 */
 UPROPERTY(Transient) TObjectPtr<APlayerController> Player;
 /** 撮影中だけ置く固定カメラ。撮影の終了時に破棄する。 */
 UPROPERTY(Transient) TObjectPtr<AActor> FixedCamera;
 /** 撮影前のView Target。撮影の終了時に戻す。 */
 UPROPERTY(Transient) TObjectPtr<AActor> PreviousViewTarget;
 /** 撮影前のプリセット。撮影の終了時に戻す。 */
 ERetroRenderPreset PreviousPreset = ERetroRenderPreset::OFF;
 /** 撮影中のプリセット番号（0〜4は全プリセット撮影、5は1枚だけの撮影、-1は撮影していない）。 */
 int32 CaptureIndex=-1;
 /** プリセットを切り替えてから撮影するまでに待つ残りフレーム数。描画とシェーダーが落ち着くのを待つ。 */
 int32 WarmupFrames=0;
 /** スクリーンショットを要求し、保存完了の通知を待っているか。 */
 bool bAwaitingScreenshot=false;
 /** 撮影前にゲームがPauseしていたか。撮影の終了時に戻す。 */
 bool bWasPaused=false;
 /** 撮影前にデバッグUIを開いていたか。撮影の終了時に開き直す。 */
 bool bWasUIOpen=false;
 /** デバッグUIを開く前の、マウスカーソルとViewportの入力の状態。閉じるときに、そのまま戻す。 */
 struct FInputState
 {
  bool bCursor=false;
  bool bIgnoreInput=false;
  bool bHideCursorDuringCapture=false;
  EMouseCaptureMode Capture=EMouseCaptureMode::CapturePermanently;
  EMouseLockMode Lock=EMouseLockMode::DoNotLock;
 };
 FInputState PreviousInput;
 /** この撮影で、Pauseとカメラの固定を行ったか。 */
 bool bFrozeGame=false;
 /** 今回の撮影のファイル名に付ける日時と識別子。 */
 FString CaptureStamp;
 /** 撮影を打ち切る実時間の期限（秒、FPlatformTime基準）。保存の通知が来ないときに撮影状態から抜けるため。 */
 double CaptureDeadline=0;
 /** 次にプリセット表示を更新する実時間（秒、FPlatformTime基準）。 */
 double NextStatusTime=0;
 /** このActorがViewportのサイズを固定しているか。EndPlayで固定を解除する。 */
 bool bOwnViewportSize=false;
 /** スクリーンショット保存完了の通知への登録。撮影の終了時に外す。 */
 FDelegateHandle ScreenshotHandle;
};
