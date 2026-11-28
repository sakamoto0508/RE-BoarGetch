#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionCatalog.h"
#include "ACFTransitionTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "ACFTransitionPreviewSettings.h"

class FACFTransitionView;
class IDetailsView;
class UTexture2D;
class UACFTransitionPreset;
struct FAssetData;

/**
 * 「ACF Transition Preview」タブ（README「Editor Preview」の章）。演出を一覧に並べ、1 つ選んで Play を押すと
 * Close → Hold → Open を再生する。Details View で見た目を変えて、もう一度再生できる。プレビューは、ゲームと同じ Widget と
 * Material（FACFTransitionView）を、テスト用の画像の上に描く。この画像は、画面をキャプチャして使う演出のキャプチャ結果も兼ねる。
 * 「Play in PIE」は、実行中の PIE でこの設定を再生する。「Save as Preset」は UACFTransitionPreset に書き出す。
 * Editor 専用。プレビュー自体に PIE は要らない。
 */
class SACFTransitionPreviewPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SACFTransitionPreviewPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SACFTransitionPreviewPanel() override;

	// プレビューの操作（テストからも使う）
	void SelectEffect(EACFTransitionEffect Effect);
	void LoadPreset(const UACFTransitionPreset& Preset);
	EACFTransitionEffect GetSelectedEffect() const { return Selected; }
	void Play(bool bClose, bool bOpen);
	void PlayAll();
	void Stop();
	bool IsPlaying() const { return Mode != EMode::Idle; }
	/** プレビューを DeltaSeconds だけ進める（再生中は Active Timer が毎フレーム呼ぶ）。 */
	void Advance(float DeltaSeconds);
	float GetCoverage() const { return Coverage; }
	FACFTransitionView* GetView() const { return View.Get(); }
	UACFTransitionPreviewSettings* GetSettings() const { return Settings.Get(); }
	bool PlayInPie();

private:
	enum class EMode : uint8 { Idle, Closing, Holding, Opening };

	TSharedRef<ITableRow> MakeRow(TSharedPtr<FACFTransitionEffectInfo> Item, const TSharedRef<STableViewBase>& Owner);
	void OnPresetSelected(const FAssetData& Asset);
	void SyncEffectSelection();
	void OnListSelection(TSharedPtr<FACFTransitionEffectInfo> Item, ESelectInfo::Type Type);
	EActiveTimerReturnType OnTimer(double CurrentTime, float DeltaTime);
	void EnsureTimer();
	void ApplyFrame();
	void StartPhase(EMode NewMode);
	FReply SaveAsPreset();
	FText GetStatusText() const;

	/** 一覧に並べる演出。 */
	TArray<TSharedPtr<FACFTransitionEffectInfo>> Items;
	/** 演出の一覧。 */
	TSharedPtr<SListView<TSharedPtr<FACFTransitionEffectInfo>>> List;
	/** 演出の設定（Settings）を編集する Details View。 */
	TSharedPtr<IDetailsView> Details;
	/** プレビューで編集・再生する設定。パネルが持ち続け、GC で消えないよう強参照にする。 */
	TStrongObjectPtr<UACFTransitionPreviewSettings> Settings;
	/** 読み込んだプリセットの Asset パス（選択の表示用。読み込んでいなければ空）。 */
	FString PreviewPresetPath;
	/** 演出の下に表示するテスト用の画像。パネルが持ち続ける強参照。 */
	TStrongObjectPtr<UTexture2D> Picture;
	/** テスト用の画像を描く Brush。 */
	FSlateBrush PictureBrush;
	/** ゲームと同じ Widget と Material で演出を描く View。 */
	TSharedPtr<FACFTransitionView> View;
	/** 再生中だけ動かす Active Timer。止まったら外す。 */
	TSharedPtr<FActiveTimerHandle> Timer;

	/** 一覧で選んでいる演出。 */
	EACFTransitionEffect Selected = EACFTransitionEffect::BlackFade;
	/** 再生の段階（Idle なら再生していない）。 */
	EMode Mode = EMode::Idle;
	/** Close の後に Hold と Open も再生するか。 */
	bool bPlayOpenAfterClose = true;
	/** 全ての演出を順に再生している最中か。 */
	bool bPlayingAll = false;
	/** 今の段階に入ってからの経過秒数。 */
	float PhaseTime = 0.f;
	/** 今の演出（Close または Open）の経過秒数。 */
	float EffectTime = 0.f;
	/** 画面を覆っている割合（0 は覆っていない、1 は全て覆っている）。 */
	float Coverage = 0.f;
	/** 描いている段階（Close か Open か）。 */
	EACFTransitionPhase DrawPhase = EACFTransitionPhase::Close;
};
