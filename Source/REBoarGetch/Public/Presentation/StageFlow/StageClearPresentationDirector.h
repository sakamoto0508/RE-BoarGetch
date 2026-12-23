#pragma once
#include "CoreMinimal.h"
#include "Presentation/Transfer/BoarDataSquash.h"
#include "Presentation/Common/BoarPresentationDirector.h"
#include "Presentation/StageFlow/StageClearPresentationCurves.h"
#include "Item/SpecialCoinMotion.h"
#include "StageClearPresentationDirector.generated.h"

class ACameraActor;
class UAnimMontage;
class UAnimSequenceBase;
class UCurveFloat;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMeshComponent;
class UBoarPlayerTransferProfile;
class ASpecialCoin;

/** 消失演出中に一時的に置き換えたMeshの元状態です。 */
USTRUCT()
struct FStageClearHiddenMesh
{
	GENERATED_BODY()

	/** データ化する元のメッシュを参照する。 */
	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> Source;

	/** データ化終了時に復元する元のオーバーレイ。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> OriginalOverlay;

	/** データ化中だけ表示する代理メッシュ。 */
	UPROPERTY()
	TObjectPtr<UMeshComponent> DataProxy;

	/** 演出前に元メッシュが可視だったか。 */
	bool bOriginalVisible = true;
	/** 演出前に元メッシュがゲーム中非表示だったか。 */
	bool bOriginalHiddenInGame = false;
};

/** ステージクリア演出の段取り（演出開始からの時刻と、各段階に渡す値）です。時刻はすべて演出開始からの秒数（実時間。Pause中は進まない）です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FStageClearPresentationTimeline
{
	GENERATED_BODY()

	/** 演出開始（勝利カメラへの切り替え）でステージBGMを止めるフェード時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float StageBGMFadeOutTime = .45f;

	/** 勝利ポーズ・バナー・ジングルの開始時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float VictoryPoseTime = .15f;

	/** 勝利ポーズのジャンプ音の時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float VictoryJumpSoundTime = .35f;

	/** 網の先端から星を出す時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float StarBurstTime = .55f;

	/** 体が発光し始める時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float GlowTime = 1.25f;

	/** 発光が最大になるまでの時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float GlowRampDuration = .25f;

	/** データ化（分解）の開始時刻。最後まで進んだ瞬間に転送完了の音を鳴らします。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float DissolveTime = 1.5f;

	/** データ化にかける時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float DissolveDuration = .75f;

	/** カメラが後退し始める時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float CameraRetreatTime = 2.3f;

	/** カメラの後退にかける時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float CameraRetreatDuration = 2.1f;

	/** 後退の終盤で星と粒子を消す時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float ParticleFadeDuration = .7f;

	/** 暗転の開始時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float ScreenFadeOutTime = 4.4f;

	/** 暗転にかける時間。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float ScreenFadeOutDuration = .6f;

	/** 演出を終えてResultへ進む時刻。 */
	UPROPERTY(EditAnywhere, Category = "Timeline", meta = (ClampMin = "0", Units = "s"))
	float FinishTime = 5.f;
};

/**
 * 初回Clear報酬の降下演出の調整値です。時刻は演出開始からの実時間（秒）。報酬が付与されたClearでだけ使います。
 * 降下は勝利カメラから見た向き（X：カメラ側、Y：画面の右、Z：上）で開始位置を決め、Playerの現在位置へ吸い寄せます。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FStageClearRewardCoinSettings
{
	GENERATED_BODY()

	/** 見た目に使う特別コインClass（BP_SpecialCoin）。演出用として生成し、取得判定・記録は行いません。未設定なら降下演出を省きます（報酬の付与は変わりません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	TSubclassOf<ASpecialCoin> CoinClass;

	/** コインが出現する時刻（秒）。勝利カメラへの回り込み（CameraBlendTime）が終わる頃に合わせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (ClampMin = "0", Units = "s"))
	float AppearTime = .45f;

	/** 出現時に大きさ0から等倍へ広がる時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (ClampMin = "0", Units = "s"))
	float AppearScaleDuration = .15f;

	/** 出現からPlayerへ到達して取得演出を始めるまでの時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (ClampMin = "0.05", Units = "s"))
	float DropDuration = .8f;

	/**
	 * 出現位置の、到達点からのOffset（cm）。X：勝利カメラ側、Y：画面の右、Z：上。
	 * 既定はPlayerの真上（X・Y＝0）。Zは画面の上端のすぐ外に出し、降り始めから画面へ入るようにします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	FVector StartOffset = FVector(0.f, 0.f, 120.f);

	/** 到達点にするPlayer MeshのSocket。Noneまたは見つからなければPlayerの中心（Capsule中心）を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	FName TargetSocket;

	/**
	 * 到達点のOffset（cm、ワールド）。毎フレームPlayerの現在位置から求めるので、勝利モーションの移動に付いて行きます。
	 * 既定は頭の少し上。体の中に入れると、取得の発光・拡大が体に隠れます。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	FVector TargetOffset = FVector(0.f, 0.f, 115.f);

	/** 降下の進み具合のカーブ（入力0〜1→出力0〜1）。未設定ならDropEaseExponentのEase Inで、終盤ほど速く吸い寄せられます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	TObjectPtr<UCurveFloat> DropCurve;

	/** DropCurve未設定時のEase Inの指数（1で等速、大きいほど最初はゆっくり降り、最後に吸い寄せられる）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (ClampMin = "1"))
	float DropEaseExponent = 2.f;

	/** 降下中に画面の横へふくらむ量（cm、片側）。始点と到達点では0です。既定の0は真上からまっすぐ降ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (Units = "cm"))
	float SwayAmplitude = 0.f;

	/** 降下中の回転・浮遊（コインの演出Componentの待機中の値を置き換えます）。浮遊は0にして軌道をぶらさないのが基本です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin")
	FSpecialCoinIdleMotion DropMotion;

	/** 報酬演出がある時だけ、発光（Glow）以降の段階を遅らせる時間（秒）。取得の発光・星をPlayerの消失より先に見せます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward Coin", meta = (ClampMin = "0", Units = "s"))
	float FollowingStepsDelay = .55f;

	/** 降下中は待機中より速めに回し、軌道がぶれないよう浮遊を止めた値を初期値にします。 */
	FStageClearRewardCoinSettings()
	{
		DropMotion.SpinDegreesPerSecond = 270.f;
		DropMotion.BobAmplitude = 0.f;
	}
};

// Stage Clear勝利演出です。順序とタイミングはTimelineの時刻でMakePresentationStepsが組み立て、実時間で進めます。
// 毎フレーム処理が必要な下位処理（勝利カメラの選定・回り込み・後退、Montageの最終ポーズ保持、データ化Proxy、粒子）と、
// Level遷移・中断時の見た目の復元もこのクラスが担当します。Player/網のActorはDestroyせず、Mesh表示とOverlayだけを一時変更します。
/** ステージクリア演出の勝利ポーズ・カメラ・データ化を制御する。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API AStageClearPresentationDirector : public ABoarPresentationDirector
{
	GENERATED_BODY()

public:
	/**
	 * HUDを隠し、注視点を固定して遮蔽の少ない正面寄りの向きを選び、通常カメラの位置から注視点の周りを回り込んで
	 * 勝利カメラの開始位置へCameraBlendTime秒で移動します（移動中もプレイヤーへ近づかず、向きは注視点へ寄せていきます）。
	 * 二度目以降の呼び出しは何もしません。
	 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginVictoryShot();

	/** Victory Montageを再生し、最終ポーズで保持します（Slot非評価ならSingle Node、Montage不可ならMeshを上下させるFallback）。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void PlayVictoryMontage();

	/** 網の先端から星VFXを色ごとに放ちます。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void SpawnStarBurst();

	/**
	 * 身体と網へシアンOverlayを掛け、RampDuration秒で最大まで強めます（分解開始まで）。
	 * TransferProfileがあれば転送の共通演出のエネルギー収束も始め、RampDuration秒後（＝分解の開始）をフラッシュの時刻にします。
	 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginGlow(float RampDuration = .25f);

	/**
	 * Playerと網を消します。TransferProfileがあれば転送の共通演出（頭から足元へのスキャンでグリッドの輪郭が形成され、
	 * 完成と同時に一気に潰れ → 圧縮されてデータの塊になり → 弾けて上空へ転送 → 残留粒子）で、長さは DA_PlayerTransfer の
	 * Departure で決まり Duration は使いません。無ければDuration秒で、同じ姿勢のProxyへデータ化Materialを掛けて下→上へ分解し、
	 * キューブ粒子を上昇させます。
	 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginDissolve(float Duration = .75f);

	/** 注視点を見たまま後退・上昇・FOV変更します。終盤ParticleFadeDuration秒で星と粒子を消します。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginCameraRetreat(float Duration = 2.1f, float ParticleFadeDuration = .7f);

	/** 残った星・粒子を片付け、画面を黒へフェードして保持します。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginScreenFadeOut(float Duration = .6f);

	/**
	 * 確定済みの初回Clear報酬ID（無ければNone）を受け取ります。StageClearPresentationComponentが段階を組む前に1回だけ呼びます。
	 * 付与・保存には関与せず、降下演出の再生だけを決めます。
	 */
	void SetFirstClearRewardCoin(FName CoinId) { FirstClearRewardCoinId = CoinId; }

	/** 初回Clear報酬の降下演出を出現させます（報酬が無い・CoinClass未設定・Player不在なら何もしません）。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Presentation")
	void BeginRewardCoinDrop();

	/** Result表示時に呼ばれます（Result BGMなど）。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Stage Clear Presentation")
	void OnResultShown();

	/** 消失地点として固定したワールド座標です。カメラ後退中も常にこの点を注視します。 */
	UFUNCTION(BlueprintPure, Category = "Stage Clear Presentation")
	FVector GetVictoryFocusPoint() const { return VictoryFocusPoint; }

	UFUNCTION(BlueprintPure, Category = "Stage Clear Presentation")
	bool IsRetreating() const { return bRetreating; }

	// ---- Camera ----
	/** 注視点をプレイヤー足元から見た位置（cm、ワールドZ）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera")
	FVector VictoryFocusOffset = FVector(0, 0, 125);

	/** 勝利カメラと注視点の初期距離（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "50"))
	float CameraDistance = 450.f;

	/** 勝利カメラの初期高さ（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera")
	float CameraHeight = 15.f;

	/** プレイヤー正面から横へずらす角度（度）。正の値はプレイヤーの右手側、負の値は左手側。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "-90", ClampMax = "90"))
	float CameraYawOffset = 28.f;

	/** 通常カメラの位置から勝利カメラの開始位置へ回り込む時間（秒、実時間）。0なら即座に切り替えます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "0", Units = "s"))
	float CameraBlendTime = .5f;

	/** 回り込みのEase In-Outの指数（1で等速、大きいほど出だしと到着がゆっくり）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "1"))
	float CameraApproachEaseExponent = 2.f;

	/** 勝利カメラ開始時のFOV（度）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "20", ClampMax = "120"))
	float VictoryFOV = 55.f;

	/** カメラ後退終了時のFOV（度）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "20", ClampMax = "120"))
	float RetreatEndFOV = 58.f;

	/** 勝利カメラが後退する距離（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "0"))
	float RetreatDistance = 400.f;

	/** カメラ後退中に加える高さ（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera")
	float RetreatHeight = 100.f;

	/** 後退の進行カーブ（0～1）。未設定はEase In/Outです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera")
	TObjectPtr<UCurveFloat> RetreatCurve;

	/** 後退カメラのイージング指数。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Camera", meta = (ClampMin = "1"))
	float RetreatEaseExponent = 2.2f;

	// ---- Animation ----
	/** 勝利ポーズを再生するMontage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation")
	TObjectPtr<UAnimMontage> VictoryMontage;

	/** 勝利Montageの基本再生速度倍率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation", meta = (ClampMin = "0.1"))
	float MontagePlayRate = 1.f;

	/** Slot非評価時のSingle Node再生用。未設定ならMontageの最初のSegment。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation")
	TObjectPtr<UAnimSequenceBase> VictoryAnimation;

	/** Montageを再生できない場合にSingle Nodeへの切り替えを許すか。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation")
	bool bAllowSingleNodeFallback = true;

	/** 代替の勝利ジャンプで上昇する高さ（cm）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation", meta = (ClampMin = "0"))
	float FallbackJumpHeight = 30.f;

	/** Fallbackの小ジャンプをMontage開始から何秒後に踏み切るか。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Animation", meta = (ClampMin = "0"))
	float FallbackJumpDelay = .2f;

	// ---- VFX ----
	/** 勝利演出で再生する星のNiagara System。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UNiagaraSystem> StarVFX;

	/** 星の演出に使う色の候補。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TArray<FLinearColor> StarColors;

	/** 星のVFXを配置する位置のオフセット。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	FVector StarOffset = FVector(0, 0, 10);

	/** 星のVFXに掛ける拡大率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX", meta = (ClampMin = "0.01"))
	float StarScale = 1.f;

	/** 代理メッシュに適用する分解用マテリアル。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UMaterialInterface> DataMaterial;

	/** 分解前に発光させるオーバーレイ用マテリアル。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UMaterialInterface> GlowMaterial;

	/** プレイヤーの分解時に再生する転送VFX。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UNiagaraSystem> TransferVFX;

	/** 勝利Montageを停止するときのブレンド時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|Animation", meta = (ClampMin = "0", Units = "s"))
	float StopMontageBlend = .1f;

	/** 転送VFXをデータ化の下端から上にずらす距離（cm）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|VFX", meta = (Units = "cm"))
	float TransferVFXLift = 2.f;

	/** 転送VFXの大きさの倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|VFX", meta = (ClampMin = "0"))
	float TransferVFXScale = .7f;

	/** 転送VFXの色パラメータに渡す不透明度（0〜1）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|VFX", meta = (ClampMin = "0", ClampMax = "1"))
	float TransferVFXAlpha = .85f;

	/** データ化と転送VFXに適用する色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	FLinearColor DataColor = FLinearColor(.02f, .8f, 1.f);

	/**
	 * 転送の共通演出（DA_PlayerTransfer：VFX・輪郭とスキャンのMaterial・色）。設定すると発光と消失をロビー到着・ステージ開始と同じ
	 * 見た目で逆向きに再生し、GlowMaterial・DataMaterial・TransferVFX・DataFragmentVFX は使いません。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UBoarPlayerTransferProfile> TransferProfile;

	/** 分解時にプレイヤーと網から舞い上がるデータ粒子。粒子数・サイズ・速度・揺らぎ・出現遅延はこのNiagara Systemで調整します。未設定なら粒子を出さずに演出を続けます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|VFX")
	TObjectPtr<UNiagaraSystem> DataFragmentVFX;

	// ---- UI ----
	/** 勝利ポーズ開始（PlayVictoryMontage）で出す「STAGE CLEAR!」バナー（WBP_StageClearBanner）。未設定なら出しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|UI")
	TSubclassOf<class UBoarStageClearBannerWidget> BannerWidgetClass;

	/** 暗転開始時にバナーを消す時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|UI", meta = (ClampMin = "0"))
	float BannerFadeOutTime = .35f;

	// ---- Reward ----
	/** 初回Clear報酬の降下演出。報酬が付与されたClearでだけ再生します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stage Clear Presentation|Reward")
	FStageClearRewardCoinSettings RewardCoin;

	// ---- Timeline ----
	/** 演出の段取り（各段階の時刻と値）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|Timeline", meta = (ShowOnlyInnerProperties))
	FStageClearPresentationTimeline Timeline;

	// ---- Audio（音量はSound Volumesで設定します。未設定の音は鳴らしません） ----
	/** 勝利ポーズの開始（Timeline.VictoryPoseTime）からBGMチャンネルで1回流すジングル。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|Audio")
	TObjectPtr<USoundBase> VictoryJingle;

	/** 勝利ポーズのジャンプ音（Timeline.VictoryJumpSoundTime）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|Audio")
	TObjectPtr<USoundBase> VictoryJumpSound;

	/** データ化が最後まで進んだ瞬間（転送完了）の音。暗転で打ち切られたときは鳴らしません。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Clear Presentation|Audio")
	TObjectPtr<USoundBase> TransferCompleteSound;

	AStageClearPresentationDirector();

	/**
	 * 勝利カメラ → ポーズとジングル → 星 → 発光 → データ化 → カメラ後退 → 暗転 → 完了 の段階を、Timelineの時刻で返します。
	 * 時刻は呼んだ時点のTimelineから取り、各段階に渡す長さなどの値は実行する時点のTimelineから読みます。
	 */
	virtual TArray<FBoarPresentationStep> MakePresentationSteps() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickPresentation(float Dt) override;

private:
	void CollectMeshes();
	void FinishDissolve();
	/** 分解の範囲（Playerと装備のBoundsの合計）を求め、DissolveMinZ・DissolveHeightへ記録します。 */
	FBox ComputeDissolveBounds();
	/** 元Meshと同じ姿勢の代理Meshを作り、Materialを掛けます（HiddenMeshesのDataProxyへ記録）。 */
	void CreateDataProxies(UMaterialInterface* Material);
	/** 転送の共通演出を使うか（TransferProfileが設定されているか）。 */
	bool UsesSharedTransfer() const;
	/** 転送の共通VFXを足元に生成します。GatherDurationは収束の長さ（＝フラッシュまでの秒数）。 */
	void SpawnSharedTransferVFX(float GatherDuration);
	/** 転送の共通Overlay（スキャン）を元Meshへ掛けます。既に掛けていれば何もしません。 */
	void ApplySharedOverlay();
	/** 転送の共通演出のフラッシュ・スキャンの時刻を、VFXの生成からScanStart秒後のスキャン開始に合わせて渡します。 */
	void SetSharedTransferTimes(float ScanStart);
	/** 転送の共通演出の消失を、分解の経過に合わせて進めます。 */
	void UpdateSharedDissolve();
	/** スキャンを終えた：元Meshを隠し、同じ姿勢のグリッドの輪郭（代理Mesh）へ切り替えます。 */
	void BeginSharedGridOutline();
	/** 代理Meshを潰れる中心の親へ付け替え、圧縮のVFXを出します。 */
	void BeginSharedSquash();
	void DestroySquashRoot();
	FVector ComputeCameraLocation(float RetreatAlpha) const;
	float EvaluateRetreat(float T) const;
	void UpdateCamera(float RetreatAlpha);
	/** 通常カメラの位置（Start）から勝利カメラの開始位置へ回り込む円弧が、遮蔽物に当たらず通るかを調べます。 */
	bool IsApproachPathBlocked(const FVector& Start, const FVector& End, const FCollisionQueryParams& Params) const;
	/** 回り込みを経過時間（実時間）だけ進め、終わったら開始位置・注視の向き・VictoryFOVで止めます。 */
	void UpdateApproach(float Dt);
	void UpdateMontage();
	void DestroyParticles();
	void RestoreVisuals();
	void RestoreCamera();
	void ShowBanner();
	void HideBanner(float Duration);
	/** 降下演出を再生するか（報酬IDがあり、CoinClassが設定されている）。 */
	bool ShouldPlayRewardCoin() const;
	/** 報酬コインの到達点（Playerの現在位置＋Offset）。Playerがいなければfalse。 */
	bool GetRewardCoinTarget(FVector& OutTarget) const;
	/** 報酬コインの降下・取得演出を進めます。 */
	void UpdateRewardCoin(float Dt);
	/** 降下中なら到達させ、取得演出を始めます（発光の開始時に未到達でも、Playerの消失前に取得を見せる）。 */
	void CollectRewardCoin();
	/** 報酬コインを破棄します（取得演出の後・中断・Level遷移）。 */
	void DestroyRewardCoin();

	/** 勝利カメラへ切り替え済みか。 */
	bool bVictoryShot = false;
	/** 勝利Montageの再生中か。 */
	bool bMontagePlaying = false;
	/** 勝利Montageの最終姿勢を保持中か。 */
	bool bMontageHeld = false;
	/** 代替の勝利ジャンプを再生中か。 */
	bool bFallbackJump = false;
	/** 勝利ポーズをSingle Nodeで再生中か。 */
	bool bSingleNodePlayback = false;
	/** 分解前の発光を更新中か。 */
	bool bGlowing = false;
	/** メッシュをデータ化している途中か。 */
	bool bDissolving = false;
	/** メッシュのデータ化が完了したか。 */
	bool bDissolveFinished = false;
	/** 勝利カメラが後退中か。 */
	bool bRetreating = false;
	/** 勝利カメラが通常カメラの位置から開始位置へ回り込んでいる途中か。 */
	bool bApproaching = false;
	/** 回り込みの開始からの実時間（秒）。 */
	float ApproachAge = 0.f;
	/** 回り込みの円弧（注視点と、開始・終了のオフセット）。 */
	FStageClearCameraApproach Approach;
	/** 回り込み開始時のカメラの向き（通常カメラの向き）。この向きで見ていた点から、到着までに注視点へ見る点を寄せる。 */
	FQuat ApproachStartRotation = FQuat::Identity;
	/** Cameraチャンネルでは当たらない遮蔽物（檻）の範囲（ワールド座標の箱、cm）。勝利カメラの向きを選ぶときだけ使う。 */
	TArray<FBox> CameraBlockerBoxes;
	/** 回り込み開始時のFOV（度、通常カメラのFOV）。到着までにVictoryFOVへ寄せる。 */
	float ApproachStartFOV = 90.f;
	/** 勝利Montageの再生確認に使う残りフレーム数。 */
	int32 MontageCheckFrames = 0;
	/** 勝利Montage開始からの実時間（秒）。 */
	float MontageAge = 0.f;
	/** 発光の開始からの実時間（秒）。 */
	float GlowAge = 0.f;
	/** 発光が目標の強さに達する実時間（秒）。 */
	float GlowRamp = .25f;
	/** 代理メッシュの分解開始からの実時間（秒）。 */
	float DissolveAge = 0.f;
	/** 代理メッシュの分解にかける実時間（秒）。 */
	float DissolveDuration = .75f;
	/** 勝利カメラの後退開始からの実時間（秒）。 */
	float RetreatAge = 0.f;
	/** 勝利カメラの後退にかける実時間（秒）。 */
	float RetreatDuration = 2.1f;
	/** 粒子が消えるまでの実時間（秒）。 */
	float ParticleFadeDuration = .7f;
	/** 勝利カメラが追うワールド座標。 */
	FVector VictoryFocusPoint = FVector::ZeroVector;
	/** 注視点から勝利カメラへ向くワールド方向。 */
	FVector CameraDirection = FVector::ForwardVector;
	/** 衝突を考慮して確保したカメラ後退距離の上限（cm）。 */
	float MaxRetreatDistance = 0.f;
	/** 衝突を考慮して確保したカメラ上昇量の上限（cm）。 */
	float MaxRetreatHeight = 0.f;
	/** 代替ジャンプ終了時に復元するメッシュの相対位置。 */
	FVector MeshOriginalRelativeLocation = FVector::ZeroVector;
	/** 転送の共通演出で、スキャンを終えて代理Mesh（グリッドの輪郭）へ切り替えたか。 */
	bool bSharedProxiesCreated = false;
	/** 転送の共通演出で、輪郭が潰れ始めたか。 */
	bool bSquashStarted = false;
	/** 分解の進行計算に使う代理メッシュの下端Z（cm）。 */
	float DissolveMinZ = 0.f;
	/** 分解の進行範囲に使う代理メッシュの高さ（cm）。 */
	float DissolveHeight = 150.f;

	/** この演出中に生成した勝利カメラ。 */
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> VictoryCamera;

	/** 演出終了時に戻す元のView Target。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> OriginalViewTarget;

	/** 非表示・表示状態の復元が必要なメッシュ一覧。 */
	UPROPERTY(Transient)
	TArray<FStageClearHiddenMesh> HiddenMeshes;

	/** 演出終了時に停止・破棄する星のNiagaraコンポーネント一覧。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> StarComponents;

	/** プレイヤーの転送VFXを制御するNiagaraコンポーネント。 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> TransferComponent;

	/** 勝利演出中の発光量を更新する動的マテリアル。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	/** データ化の高さや色を更新する動的マテリアル。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DataMID;

	/** 転送の共通演出で代理Meshをまとめて潰す親（潰れる中心に置く）。 */
	UPROPERTY(Transient)
	FBoarDataSquashRig SquashRig;

	/** 転送の共通演出の圧縮・データ転送のVFX（Departure.CompressVFX）。自動破棄せず、DestroyParticles()でだけ破棄します。 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> CompressComponent;

	/** DataFragmentVFXの生成物。自動破棄せず、DestroyParticles()でだけ破棄します。 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> FragmentComponent;

	/** 確定済みの初回Clear報酬ID（無ければNone）。 */
	FName FirstClearRewardCoinId;
	/** 報酬コインの降下開始位置（ワールド、cm）と、画面の横方向（ふくらみの向き）。 */
	FVector RewardCoinStart = FVector::ZeroVector;
	FVector RewardCoinSwayAxis = FVector::RightVector;
	/** 報酬コインの出現からの実時間（秒）。 */
	float RewardCoinAge = 0.f;
	/** 報酬コインが降下中か／取得演出に入ったか。 */
	bool bRewardCoinDropping = false;
	bool bRewardCoinCollected = false;

	/** 降下演出で生成した見た目だけの特別コイン。 */
	UPROPERTY(Transient)
	TObjectPtr<ASpecialCoin> RewardCoinActor;

	/** 勝利演出中に表示するステージクリアバナー。 */
	UPROPERTY(Transient)
	TObjectPtr<class UBoarStageClearBannerWidget> BannerWidget;
};
