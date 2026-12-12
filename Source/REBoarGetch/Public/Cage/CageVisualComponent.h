#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Cage/CageStatePresentationTimeline.h"
#include "CageVisualComponent.generated.h"

class ACage;
class UStaticMesh;
class UStaticMeshComponent;
class UWidgetComponent;
class UMaterialInstanceDynamic;
class UCageHealthWidget;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;
class USoundBase;
class UACFCameraEffectPreset;

/** 破壊中だけ檻のMeshの1 Slotへ差し替える状態表示Materialの対応。復旧時に元Materialへ戻すために控える。 */
USTRUCT()
struct FCageFrameMaterialBinding
{
	GENERATED_BODY()

	/** 差し替え先のMesh（檻のComponent。寿命は所有Actorと同じ）。 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** 差し替えるMaterial Slot番号。 */
	UPROPERTY()
	int32 Slot = INDEX_NONE;

	/** 差し替え前のMaterial。復旧時に戻す。差し替え中だけ有効。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> Original;

	/** このSlot専用の状態表示MID。最初の破壊で作り、以後の破壊で使い回す。 */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> State;

	/** 機能停止中もこのMeshで残す高さ（Actor原点から上、cm）。台座以外のMeshはMeshの下端より下にして全部消す。 */
	UPROPERTY()
	float RemainHeight = 0.f;
};

/** 檻の見た目（専用Mesh・HPランプ・頭上のHPゲージ・破壊／機能停止／復旧の状態演出）を担当します。HPや破壊・復旧の成立はACage側が持ちます。 */
UCLASS(ClassGroup=(Visual), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UCageVisualComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UCageVisualComponent();

	/** 檻の見た目に使う専用Mesh（SM_Cage、元データはSourceArt/Cage）。未設定時はErrorを出して見た目だけを無効化します（代替表示なし）。Collisionは持たせません。 */
	UPROPERTY(EditAnywhere, Category="Visual")
	TObjectPtr<UStaticMesh> CageMesh;

	/** CageMeshの位置・回転・Scale調整です。Gameplay用のCollisionや収容範囲は動かしません。 */
	UPROPERTY(EditAnywhere, Category="Visual")
	FTransform CageMeshTransform;

	/** HPに応じて色を変えるランプのMaterial Slot番号です（CageMesh使用時）。Materialには"Tint"と"Intensity"が必要です。 */
	UPROPERTY(EditAnywhere, Category="Visual")
	TArray<int32> LampMaterialSlots;

	/** HPゲージに使うWidget（WBP_CageHealth）。見た目はこのWBPで編集します。未設定・必須Binding不足ではErrorを出してゲージだけを無効化します（HP・破壊処理は継続）。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	TSubclassOf<UCageHealthWidget> GaugeWidgetClass;

	/**
	 * ゲージの描画先（Render Target）を貼るMaterialです。SlateUI（Texture）を受け取るMaterialを指定します。
	 * 未設定ならWidgetComponentの既定（Widget3DPassThrough_Masked）を使います。
	 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	TObjectPtr<UMaterialInterface> GaugeMaterial;

	/** World Space WidgetComponentの描画解像度です。WBPのレイアウト基準サイズと合わせます。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	FVector2D GaugeDrawSize = FVector2D(640, 100);

	/** カメラからこの距離（cm）以内のときだけゲージを表示します。0以下なら常に表示します。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0"))
	float DisplayDistance = 12000.f;

	/** ゲージを置く高さ（このComponentからの相対Z、cm）。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	float GaugeHeight = 650.f;

	/** ゲージWidgetのWorld上のScaleです。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	float GaugeWorldScale = .9f;

	/** HP比率がこの値以下で「中」の色、LowThreshold以下で「低」の色（点滅あり）になります。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0", ClampMax="1"))
	float MediumThreshold = .6f;

	/** 耐久値表示を低残量の色に切り替えるしきい値（0～1）。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0", ClampMax="1"))
	float LowThreshold = .25f;

	/** ゲージのFill色（HP比率がMediumThresholdより上／以下／LowThreshold以下）。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	FLinearColor GaugeHighColor = FLinearColor(.015f, .75f, 1);

	/** 耐久値が中残量のときに使うゲージ色。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	FLinearColor GaugeMediumColor = FLinearColor(1, .72f, .025f);

	/** 耐久値が低残量のときに使うゲージ色。 */
	UPROPERTY(EditAnywhere, Category="Gauge")
	FLinearColor GaugeLowColor = FLinearColor(1, .035f, .02f);

	/** 被弾時にゲージ・ランプを白く光らせる長さ（秒）。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0.01", Units="s"))
	float DamageFlashDuration = .18f;

	/** 減ったHPの残像（Trail）が実際のHPへ追いつく速さ（HP比率/秒）。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0"))
	float TrailCatchUpSpeed = .75f;

	/** 低HP時のゲージ・ランプの点滅の速さ（Sinの角速度、rad/秒）。 */
	UPROPERTY(EditAnywhere, Category="Gauge", meta=(ClampMin="0"))
	float LowHealthPulseSpeed = 4.f;

	/** ランプMaterialの"Tint"へ渡す色（通常／低HP）。被弾時は白へ寄せます。 */
	UPROPERTY(EditAnywhere, Category="Visual")
	FLinearColor LampNormalTint = FLinearColor(.01f, .65f, 1);

	/** 耐久値が低残量のときの警告灯の色。 */
	UPROPERTY(EditAnywhere, Category="Visual")
	FLinearColor LampLowTint = FLinearColor(1, .04f, .015f);

	/** ランプMaterialの"Intensity"（通常時）と、低HP時の基準値・点滅で足す最大値。 */
	UPROPERTY(EditAnywhere, Category="Visual", meta=(ClampMin="0"))
	float LampNormalIntensity = 1.2f;

	/** 低残量時の警告灯の基本照度。 */
	UPROPERTY(EditAnywhere, Category="Visual", meta=(ClampMin="0"))
	float LampLowIntensity = .5f;

	/** 低残量時の警告灯に脈動で加える照度。 */
	UPROPERTY(EditAnywhere, Category="Visual", meta=(ClampMin="0"))
	float LampLowPulseIntensity = .3f;

	//-------------------------------------------------
	// VFX（演出のみ。未設定なら出しません。HP・破壊処理には影響しません）
	//-------------------------------------------------

	/** Boarの攻撃が通った瞬間の衝撃波です。既定はプレイヤー被弾と同じNS_PlayerHitImpact（同じ世界の同系統の衝撃波として共有）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit")
	TObjectPtr<UNiagaraSystem> HitVFX;

	/** 衝撃波全体の大きさ（User.Scale）です。檻は少し離れて見ることが多いので、プレイヤー被弾より少し大きめです。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0"))
	float HitVFXScale = 1.15f;

	/** 衝撃リング・放射線の色（User.Color）。プレイヤー被弾（淡い黄色）より少しだけ白寄りです。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit")
	FLinearColor HitVFXColor = FLinearColor(1, .96f, .80f);

	/** 小さな火花の色（User.SparkColor）。檻の金属・ランプに合わせた薄いシアンです。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit")
	FLinearColor HitVFXSparkColor = FLinearColor(.55f, .9f, 1);

	/** 放射線の本数・火花の数（負ならNiagara既定値）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit")
	int32 HitVFXStreakCount = 8;

	/** 被弾1回で生成するVFX粒子数。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit")
	int32 HitVFXParticleCount = 8;

	/** リングの最終半径（cm）・寿命（秒）（負ならNiagara既定値）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(Units="cm"))
	float HitVFXMaxRadius = 140.f;

	/** 被弾VFXを表示する時間（秒）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(Units="s"))
	float HitVFXLifetime = .28f;

	/** リング面をカメラへ傾ける割合（0 = 突進方向に垂直）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0", ClampMax="1"))
	float HitVFXRingCameraBias = .5f;

	/** 命中位置を攻撃側へ寄せる距離（cm）。檻の柵の内側に隠れないようにします。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(Units="cm"))
	float HitVFXSurfaceOffset = 15.f;

	/** 命中VFXを出す最低の高さ（檻の床から、cm）。突進したBoarの体で隠れないよう、背中より上に出します。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(Units="cm"))
	float HitVFXMinHeight = 120.f;

	/** 命中VFXをカメラ側へ寄せる距離（cm）。柵やBoarの体に埋もれないようにします。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(Units="cm"))
	float HitVFXCameraPull = 40.f;

	/** 攻撃が通ったときに檻の見た目（Mesh・ゲージ）を押し込む向きに揺らす量（cm）・秒数・往復回数です。0で揺らしません。Collisionは動かしません。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0", Units="cm"))
	float HitShakeAmplitude = 9.f;

	/** 被弾で檻を揺らす時間（秒）。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0.01", Units="s"))
	float HitShakeDuration = .28f;

	/** 被弾時の揺れの振動回数。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0.5"))
	float HitShakeOscillations = 3.f;

	/** 命中VFXを再生してから次を許可する最短秒数。同時に複数のBoarが当たっても重なりすぎないようにします。 */
	UPROPERTY(EditAnywhere, Category="VFX|Hit", meta=(ClampMin="0", Units="s"))
	float MinHitVFXInterval = .1f;

	//-------------------------------------------------
	// 破壊・機能停止・復旧の状態演出（演出のみ。ACageの破壊・復旧通知とRespawn Timerの残り時間に従い、Gameplayを決めません）
	//-------------------------------------------------

	/**
	 * 破壊中に檻のMeshへ一時的に差し替える状態表示Material（BP_Cageの既定はMI_CageFrameState）。
	 * 高さで柵・上部構造を切り取り、電気ショートの発光・赤い警告灯・ホログラム再構築を描きます。色・強さ・点滅周期はこのMIで調整します。
	 * 未設定なら破壊中は檻のMeshを丸ごと非表示にします（台座も残りません）。
	 */
	UPROPERTY(EditAnywhere, Category="State|Frame")
	TObjectPtr<UMaterialInterface> FrameStateMaterial;

	/** 状態表示Materialへ引き継ぐ元Materialの色Parameter名（先に見つかったもの）。SM_CageはTint、旧格子MeshはDiffuseColor。 */
	UPROPERTY(EditAnywhere, Category="State|Frame")
	TArray<FName> SourceColorParameterNames;

	/** 元Materialから色を取れなかったSlotに使う色。 */
	UPROPERTY(EditAnywhere, Category="State|Frame")
	FLinearColor FallbackFrameTint = FLinearColor(.5f, .5f, .5f);

	/** 機能停止中に赤い警告灯として点滅させるCageMeshのMaterial Slot番号（既定はSM_Cageの黄色いキャップ）。 */
	UPROPERTY(EditAnywhere, Category="State|Frame")
	TArray<int32> WarningLampMaterialSlots;

	/** 機能停止中もCageMeshで残す台座の高さ（Actor原点から上、cm）。これより上の柵・上部構造は消えます。 */
	UPROPERTY(EditAnywhere, Category="State|Frame", meta=(ClampMin="0", Units="cm"))
	float DisabledBaseHeight = 64.f;

	/** このTagを持つ檻のStaticMeshComponentは状態演出の対象外にし、破壊中もそのまま表示します。CageMesh以外の対象Meshは破壊中すべて消えます。 */
	UPROPERTY(EditAnywhere, Category="State|Frame")
	FName KeepVisibleWhenBrokenTag = TEXT("CageKeepWhenBroken");

	/** 破壊・復旧演出の時間配分（秒）。復旧待ち時間はACageのRespawnDelayが正本で、短いときはこの配分ごと縮めます。 */
	UPROPERTY(EditAnywhere, Category="State|Timing")
	FCageStatePresentationTimings Timings;

	/** 破壊成立時の電気ショート（Arc・火花・短い発光・柵の消失に合わせたデータ粒子）。既定はNS_CageShortCircuit。未設定なら出しません。 */
	UPROPERTY(EditAnywhere, Category="State|VFX")
	TObjectPtr<UNiagaraSystem> ShortCircuitVFX;

	/** 再構築中に実体化ラインに沿って昇るシアンのデータ粒子。既定はNS_CageReconstruct。未設定なら出しません。 */
	UPROPERTY(EditAnywhere, Category="State|VFX")
	TObjectPtr<UNiagaraSystem> ReconstructVFX;

	/** 復旧成立時に台座から広がる青白いリング。既定はNS_CageRestoreRing。未設定なら出しません。 */
	UPROPERTY(EditAnywhere, Category="State|VFX")
	TObjectPtr<UNiagaraSystem> RestoreRingVFX;

	/** 状態演出VFX全体の大きさ（User.Scale）。発生範囲は檻のMeshの大きさから自動で決めます。 */
	UPROPERTY(EditAnywhere, Category="State|VFX", meta=(ClampMin="0.01"))
	float StateVFXScale = 1.f;

	/** 再構築（台座の再起動）が始まった瞬間に檻の位置で鳴らすSEです。未設定なら鳴らしません。破壊・復旧完了のSEはACage側です。 */
	UPROPERTY(EditAnywhere, Category="State|Audio")
	TObjectPtr<USoundBase> ReconstructSound;

	// 未設定・ACFカメラなしでは再生しません。強さはBreakCameraEffectScaleを最大に、檻からの距離がBreakCameraEffectRadiusに近づくほど弱くなります。
	/** 破壊の瞬間にACFカメラへ重ねる揺れです（既定はプレイヤー被弾と同じDA_PlayerHitCameraEffect）。 */
	UPROPERTY(EditAnywhere, Category="State|VFX")
	TObjectPtr<UACFCameraEffectPreset> BreakCameraEffect;

	/** 破壊時のカメラ効果の強度倍率。 */
	UPROPERTY(EditAnywhere, Category="State|VFX", meta=(ClampMin="0"))
	float BreakCameraEffectScale = .5f;

	/** 破壊時のカメラ効果が届く距離（cm）。 */
	UPROPERTY(EditAnywhere, Category="State|VFX", meta=(ClampMin="1", Units="cm"))
	float BreakCameraEffectRadius = 3000.f;

	/** 攻撃命中の衝撃波を出します（ACageがHPを減らしたときだけ呼びます）。 */
	void PlayHitVFX(const FVector& Location, const FVector& Direction);

	/** 見た目のMeshの中心（Meshが無ければActorの位置＋1m）です。命中位置が分からないダメージの命中VFXに使います。 */
	FVector GetCageCenter() const;

	/** 命中VFX・電気ショートVFX・復旧リングVFXを出した回数（テスト・デバッグ用）。 */
	int32 GetHitVFXSpawnCount() const { return HitVFXSpawnCount; }
	int32 GetBreakVFXSpawnCount() const { return BreakVFXSpawnCount; }
	int32 GetRestoreVFXSpawnCount() const { return RestoreVFXSpawnCount; }

	/** 破壊中の状態表示（Materialの差し替え、または未設定時の非表示）を檻のMeshへ適用中か（テスト・デバッグ用）。 */
	bool IsShowingBrokenFrame() const { return bFramePresentationApplied; }

	/** 直近に檻のMeshへ反映した状態演出量（テスト・デバッグ用）。 */
	const FCageStatePresentationFrame& GetLastStateFrame() const { return LastStateFrame; }

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	/** 現在HPと被弾表示を受け取るゲージ。 */
	UPROPERTY()
	TObjectPtr<UWidgetComponent> Gauge;

	/** 被弾で揺らす檻のメッシュ参照。 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CageMeshComponent;

	void ApplyVisualSource();

	/** ゲージWidgetを生成し、必須Bindingを検証します。使えない場合はErrorを1回出してゲージを無効化します。 */
	void InitGauge();

	/** 残り耐久値に応じて点灯するライト。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Lamps;

	/** 表示状態の取得元となる所有檻。 */
	UPROPERTY(Transient)
	TObjectPtr<ACage> Cage;

	UFUNCTION()
	void HealthChanged(float Hp, float MaxHp);

	UFUNCTION()
	void Destroyed();

	UFUNCTION()
	void Respawned();

	/** 現在のHP比率と、遅れて追いつく残像の比率、被弾フラッシュの残り時間（秒）。 */
	float Fraction = 1;
	/** HPゲージ上で実値を遅れて追う残像の比率（0～1）。 */
	float Trail = 1;
	/** 被弾フラッシュが消えるまでの残り時間（秒）。 */
	float FlashRemaining = 0;

	/** ACageの破壊通知を受けてから復旧通知を受けるまでの間か（表示の切替用の写し。破壊状態の正本はACage）。 */
	bool bDestroyed = false;

	/** 次のTickで表示を更新するか。アニメーションしていない間は描画し直しません。 */
	bool bRedraw = true;

	/** ゲージWidgetが正しく構築できたか。falseの間はゲージを表示・更新しません。 */
	bool bGaugeAvailable = false;

	/** 被弾VFXの連続生成を抑える最終再生時刻（秒）。 */
	double LastHitVFXTime = -1.0e9;

	/** 命中の揺れ：残り秒数・揺らす向き（このComponentのローカル）・揺れていないときの相対位置。 */
	float ShakeRemaining = 0;
	/** 被弾の揺れを加える相対座標系での方向。 */
	FVector ShakeLocalDirection = FVector::ForwardVector;
	/** 揺れを打ち消すときに復元するメッシュの相対位置。 */
	FVector RestRelativeLocation = FVector::ZeroVector;

	void StartHitShake(const FVector& WorldDirection);
	void UpdateHitShake(float Dt);
	/** 生成した被弾VFXの回数を数える検証用カウンタ。 */
	int32 HitVFXSpawnCount = 0;
	/** 生成した電気ショートVFXの回数を数える検証用カウンタ。 */
	int32 BreakVFXSpawnCount = 0;
	/** 生成した復旧リングVFXの回数を数える検証用カウンタ。 */
	int32 RestoreVFXSpawnCount = 0;

	//---- 破壊・復旧の状態演出 ----

	/** 破壊中だけ檻のMeshの1 Slotへ差し替える状態表示Materialと、復旧時に戻す元Material。 */
	UPROPERTY(Transient)
	TArray<FCageFrameMaterialBinding> FrameBindings;

	/** 状態表示Materialが未設定のため、破壊中に非表示にした檻のMesh（復旧時に表示を戻す）。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FallbackHiddenMeshes;

	/** 再構築VFXへの弱参照。復旧・再破壊・EndPlayで停止するためだけに持つ。VFXは再生が終わると自動で破棄される（Poolしない）。 */
	TWeakObjectPtr<UNiagaraComponent> ReconstructVFXComponent;

	/** 破壊中の状態表示を檻のMeshへ適用中か。 */
	bool bFramePresentationApplied = false;

	/** 今回の破壊で再構築（台座の再起動）の演出を開始したか。再構築VFX・SEの二重再生を防ぐ。 */
	bool bReconstructStarted = false;

	/** 破壊の通知からの経過（秒、ゲーム時間。Pause中はTickしないため進まない）。破壊側の演出の進行にだけ使う。 */
	float BreakElapsed = 0.f;

	/** 今回の破壊での演出時間の倍率（FCageStatePresentationTimeline::ComputeTimeScale、0で演出省略）。 */
	float StateTimeScale = 1.f;

	/** 檻のMeshの最上部の高さ（Actor原点から上、cm）。柵が全部見えるときの切断高さ。 */
	float FrameTopHeight = 0.f;

	/** 檻のMesh全体の水平方向の半分の大きさ（cm）。VFXの発生範囲に使う。 */
	float FrameHalfExtent = 0.f;

	/** 直近に檻のMeshへ反映した状態演出量。同じ値の再設定を省く。 */
	FCageStatePresentationFrame LastStateFrame;

	/** 状態演出の対象となる檻のMeshを集め、元Materialを控えて状態表示Materialへ差し替える。適用済みなら何もしない。 */
	void ApplyFramePresentation();

	/** 差し替え・非表示にした檻のMeshを元のMaterial・表示へ戻す。未適用なら何もしない。 */
	void RestoreFramePresentation();

	/** 破壊中の演出をBreakElapsedとRespawn Timerの残り時間から進め、Material・VFX・SEへ反映する。 */
	void UpdateBrokenPresentation(float Dt);

	/** 演出量を状態表示MaterialのParameterへ反映する。 */
	void ApplyStateFrame(const FCageStatePresentationFrame& Frame);

	/** 破壊成立時の電気ショートVFXとカメラの揺れを出す。 */
	void PlayShortCircuitVFX();

	/** 再構築VFXとSEを出す。RespawnRemainingはRespawn Timerの残り（秒）。 */
	void PlayReconstructPresentation(float RespawnRemaining);

	/** 復旧成立時のリングVFXを出す。 */
	void PlayRestoreRingVFX();

	/** 再構築VFXが残っていれば止める。 */
	void StopReconstructVFX();

	/** 状態演出VFXを檻の足元に出し、檻の大きさ（User.Scale／FrameHalfExtent／FrameHeight／BaseHeight）を渡す。Activateは呼び出し側。 */
	UNiagaraComponent* SpawnStateVFX(UNiagaraSystem* System) const;

	/** 檻のMeshの大きさ（FrameTopHeight・FrameHalfExtent）をBoundsから測り直す。 */
	void MeasureFrame();

	/** 揺れ・状態演出の進行中は毎フレーム、それ以外は通常の間隔でTickする。 */
	void RefreshTickInterval(bool bAnimating);
};
