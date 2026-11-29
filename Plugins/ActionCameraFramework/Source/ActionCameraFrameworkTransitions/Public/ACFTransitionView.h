#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.h"
#include "UObject/GCObject.h"

class SACFTransitionOverlay;
class SWidget;
class UGameViewportClient;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture;
class UTexture2D;

/**
 * Transition の1フレームを描く（README「描画」の章）。Slate の Widget（SACFTransitionOverlay）に、M_ACFTransition の Dynamic
 * Instance と任意の文字を載せる。要求や World のことは何も知らない。UACFTransitionSubsystem がゲームの Viewport に置き、
 * Transition Preview タブとテストは自分の Widget・Render Target に置く。
 * Release() は Material Instance、キャプチャ、Widget を捨てる（Transition の後に何も残さない）。
 */
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionView : public FGCObject
{
public:
	FACFTransitionView();
	virtual ~FACFTransitionView() override;

	/** Widget（最初に使うときに作る）。 */
	TSharedRef<SWidget> GetWidget();

	/** フレームを決める。Coverage（0 = 画面が見える、1 = 覆われている）での演出と、開始からの秒数 Time。 */
	void Apply(const FACFTransitionSettings& Settings, EACFTransitionPhase Phase, float Coverage, float TimeSeconds, UTexture* Snapshot, bool bBlockInput = false);

	/** Widget がまだレイアウトされていないとき（Render Target）に、縦横比に使う大きさ。 */
	void SetFallbackSize(const FVector2D& Size) { FallbackSize = Size; }

	UMaterialInstanceDynamic* GetMaterialInstance() const { return MaterialInstance; }

	void Release();

	/** プロジェクトの遷移用 Material（上書きされていなければ M_ACFTransition）。同期的に読み込む。 */
	static UMaterialInterface* LoadDefaultMaterial();

	/** ゲームの Viewport（画面と UI）を一時的なテクスチャに読み戻す。レンダラが無い（NullRHI、コマンドレット）ときや、読み取りに
	 *  失敗したときは nullptr。同期的: Slate がウィンドウをもう一度描き、GPU の結果を読み戻し、ゲームスレッドがレンダースレッドを
	 *  待つ（1フレームの引っかかり。README「キャプチャ」の章）。RequestGpuCapture の代わりと、ShowStill のキャプチャ（ツール・テスト）に使う。 */
	static UTexture2D* CaptureViewport(UGameViewportClient* ViewportClient, int32 MaxWidth);

	/** ウィンドウのバックバッファの中での、ゲームの Viewport の矩形（ピクセル）。レンダラ・ウィンドウが無ければ false。 */
	static bool GetViewportPixelRect(UGameViewportClient* ViewportClient, FIntRect& OutRect);

	/**
	 * ゲームスレッドを止めずに、ゲームの Viewport のキャプチャを始める。ウィンドウの次のフレームを表示する準備ができたら、
	 * レンダースレッドが、バックバッファのうち Viewport の部分を GPU 上の Render Target にコピーする（CPU への読み戻しも、
	 * 余分な Slate の描画も無い）。準備ができるのは1〜2フレーム後で、呼んだ側はそれを待ってから演出を描く。始められないとき
	 * （レンダラ・ウィンドウが無い）は nullptr。バックバッファの形式が 8bit BGRA でない（例: HDR 出力）ときや、ウィンドウが
	 * 変わったときは要求が失敗する（GetState）。そのとき呼んだ側は CaptureViewport を使う。
	 */
	static TSharedPtr<class FACFTransitionGpuCapture> RequestGpuCapture(UGameViewportClient* ViewportClient);

	/** 直前のキャプチャにかかった時間（README「性能」の章、Profile のテスト）。 */
	struct FCaptureTiming
	{
		/** GPU コピーで取ったか（false なら同期の読み戻し）。 */
		bool bGpuCopy = false;
		/** 呼び出しの中でゲームスレッドが使った時間（ms）。 */
		double GameThreadMs = 0.0;
		/** CPU の経路で、Slate の再描画・GPU の読み戻し・レンダースレッドの Flush にかかった時間（ms）。 */
		double ScreenshotMs = 0.0;
		/** CPU の経路で、MaxCaptureWidth まで半分にするのにかかった時間（ms）。 */
		double ResizeMs = 0.0;
		/** CPU の経路で、一時テクスチャの作成・コピー・UpdateResource にかかった時間（ms）。 */
		double UploadMs = 0.0;
		/** キャプチャの幅（ピクセル）。 */
		int32 Width = 0;
		/** キャプチャの高さ（ピクセル）。 */
		int32 Height = 0;
	};
	static const FCaptureTiming& GetLastCaptureTiming();

	/** 作り物のゲーム画面（空・地面・色の付いたブロック・太陽）。Transition Preview の背景・キャプチャと、描画のテストに使う。 */
	static UTexture2D* CreatePreviewPicture(int32 Width, int32 Height);

	/** View が作り、まだ生きているオブジェクトの数（テストで漏れが無いか確かめる）。 */
	static int32 GetLiveViewCount();

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FACFTransitionView"); }

private:
	void EnsureMaterial(const FACFTransitionSettings& Settings);

	/** オーバーレイの Widget（最初に使うときに作る）。 */
	TSharedPtr<SACFTransitionOverlay> Widget;
	/** 背景をぼかす強さ（0 はぼかさない）。 */
	float BackgroundBlurStrength = 0.f;
	/** 演出を描く Material の Dynamic Instance。Release で捨てる。 */
	TObjectPtr<UMaterialInstanceDynamic> MaterialInstance = nullptr;
	/** Material Instance の元にした Material（変わったら作り直す）。 */
	TObjectPtr<UMaterialInterface> BaseMaterial = nullptr;
	/** Widget がまだレイアウトされていないときに使う大きさ（ピクセル）。 */
	FVector2D FallbackSize = FVector2D(1920.0, 1080.0);
};

/** 待っている、Viewport の GPU コピー（FACFTransitionView::RequestGpuCapture）。ゲームスレッドのオブジェクトで、破棄されると自分で取り消す。 */
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionGpuCapture : public FGCObject
{
public:
	enum class EState : int32 { Pending, Ready, Failed };

	virtual ~FACFTransitionGpuCapture() override;
	EState GetState() const;
	/** フレームのコピー先の Render Target（待っている間は有効で、Ready になるとフレームを持つ）。 */
	UTexture* GetTexture() const;
	/** 要求してからのフレーム数。 */
	uint64 GetFramesWaited() const;
	/** フレームの受け取りをやめる（Render Target は呼んだ側・GC に任せる）。何度呼んでも安全。 */
	void Cancel();
	/** Viewport が、コピーを要求したときの矩形のまま（その後大きさも位置も変わっていない）で、コピーを使えるか。 */
	bool MatchesViewport(UGameViewportClient* ViewportClient) const;

	/** 生きている要求と、登録されたレンダースレッドの受け取り側の数（テストで何も残っていないか確かめる）。 */
	static int32 GetLiveCount();
	static int32 GetListenerCount();

	FACFTransitionGpuCapture();

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FACFTransitionGpuCapture"); }

private:
	friend class FACFTransitionView;
	struct FShared;
	/** レンダースレッドの受け取り側と共有する状態。受け取り側は弱参照しか持たない。 */
	TSharedPtr<FShared, ESPMode::ThreadSafe> Shared;
	/** コピー先の Render Target。受け取り側を外すまで参照し、解放のコマンドが描画より後になるようにする。 */
	TObjectPtr<class UTextureRenderTarget2D> Target = nullptr;
	/** レンダースレッドの受け取り側の登録。Cancel で外す。 */
	FDelegateHandle Handle;
	/** 要求したときのフレーム番号。 */
	uint64 RequestFrame = 0;
	/** 要求したときの、バックバッファの中での Viewport の矩形。 */
	FIntRect RequestRect;
};
