#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ACFTransitionSettings.generated.h"

/** Project Settings > Plugins > ACF Transitions (README 33 章「設定」). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ACF Transitions"))
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API UACFTransitionProjectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UACFTransitionProjectSettings();

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** 42 種類の演出を描く Material（UI ドメイン）。既定はプラグインの M_ACFTransition。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath TransitionMaterial;

	/** ゲームの Viewport でのオーバーレイの Z オーダー（ゲームの UMG より上）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering")
	int32 OverlayZOrder = 10000;

	/** 画面を歪める演出（Cross Dissolve、Zoom Rush など）のために画面をキャプチャするか。オフなら、それらは手続き的な見た目で
	 *  描く。キャプチャは Close の開始時に1回だけ取る（bCaptureOnGpu）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering")
	bool bCaptureScreen = true;

	/** フレームを表示するときに GPU で画面をコピーするか（CPU への読み戻しもゲームスレッドの停止も無い。Close はコピーの準備が
	 *  できる1〜2フレーム後に始まる）。オフのとき、またはコピーできないとき（HDR・BGRA 以外のバックバッファ）は、
	 *  同期の読み戻しを使う（1フレームの引っかかり。README「キャプチャ」の章）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering")
	bool bCaptureOnGpu = true;

	/** Close が GPU キャプチャを待つフレーム数。過ぎたら読み戻しを使う。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering", meta = (ClampMin = "1", ClampMax = "30"))
	int32 MaxCaptureWaitFrames = 6;

	/** 読み戻しのキャプチャは、幅がこの値以下になるまで半分にする（メモリとアップロードの負荷のため）。GPU コピーは Viewport の大きさのまま。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering", meta = (ClampMin = "256"))
	int32 MaxCaptureWidth = 1920;

	/** Covered を送る前に、完全に覆った状態で表示しなければならないフレーム数（ゲームはその後でロードする）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (ClampMin = "1", ClampMax = "10"))
	int32 CoveredFrames = 2;

	/** ロードの後、Open を始める前に、新しい World が Tick と描画をしなければならないフレーム数。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (ClampMin = "1", ClampMax = "60"))
	int32 WorldReadyFrames = 3;

	/** レベル遷移が、ロードや準備完了の合図を覆ったまま待てる秒数（ブロッキングロードの中で過ぎた時間は数えない）。
	 *  過ぎたら失敗として画面を開く。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (ClampMin = "1"))
	float LevelTimeoutSeconds = 30.f;

	/** スタンドアロン・パッケージ版のゲームで、ブロッキングのマップロード中に MoviePlayer のロード画面（覆う色とロード中の文字を、
	 *  ロード用スレッドで描く）を出すか。PIE では出さない。オフなら、最後の覆ったフレームが画面に残る。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level")
	bool bUseMoviePlayerDuringLoad = false;

	/** アニメーションが1フレームで進める最大の時間（引っかかりやロードの再開で演出が飛ばないように）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering", meta = (ClampMin = "0.01", ClampMax = "1"))
	float MaxDeltaSeconds = 0.1f;
};
