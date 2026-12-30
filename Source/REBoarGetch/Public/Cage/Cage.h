#pragma once

#include "CoreMinimal.h"
#include "Delegates/Delegate.h"
#include "GameFramework/Actor.h"
#include "Cage.generated.h"

class ABoarBase;
class UBoxComponent;
class USceneComponent;
class UCageVisualComponent;
class USoundBase;
class USoundAttenuation;

// * 捕獲したイノシシを収容する檻を管理するActorです。
// 主に以下の処理を担当します。
// ・捕獲されたイノシシの収容
// ・収容されたイノシシの配置位置計算
// ・檻のHP管理
// ・檻の破壊と再出現
// ・檻の破壊時に収容中のイノシシを解放
// ・HP変更、破壊、再出現イベントの通知 *
// 檻は破壊時にActor自体をDestroyせず、
// 一時的にCollision無効の状態にします（破壊中の見た目はUCageVisualComponentが状態演出として描きます）。
// これにより、同じActorから一定時間後の再出現処理を実行できます。
/** 捕獲個体の収容と解放、檻の耐久値と再出現を管理する。 */
UCLASS()
class REBOARGETCH_API ACage : public AActor
{
	GENERATED_BODY()

protected:
	/** GameModeから初期化されていない配置でも、同じ初期化経路を呼びます。 */
	virtual void BeginPlay() override;
	/** レベル終了時に再出現Timerを解除し、破棄後のCallback実行を防ぎます。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 収容範囲など、檻を構成するComponentの初期状態を構築します。 */
	ACage();
	/** 初回だけHPと破壊状態を初期化して通知します。GameModeから先に呼べ、BeginPlayからの再実行では状態を維持します。 */
	void InitializeForStage();
	/** 無被弾時間と自然回復だけをゲーム時間で更新します。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 終了演出中の復活Timerと自然回復を停止します。 */
	void SetStageStopped(bool bStopped);
	/** 外部解放・Actor破棄時にも収容数を正しく減らします。 */
	void ForgetBoar(ABoarBase* Boar);

	/** 檻のHP変更を通知するデリゲートです。 */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCageHealthChanged, float, CurrentHp, float, MaxHp);

	/** 檻の破壊を通知するデリゲートです。 */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCageDestroyed);

	/** 檻の再出現を通知するデリゲートです。 */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCageRespawned);

	/** 檻のHPが変更されたときに呼ばれるイベントです。 */
	UPROPERTY(BlueprintAssignable, Category = "Cage|Events")
	FOnCageHealthChanged OnHealthChanged;

	/** 檻が破壊されたときに呼ばれるイベントです。 */
	UPROPERTY(BlueprintAssignable, Category = "Cage|Events")
	FOnCageDestroyed OnCageDestroyed;

	/** 檻が再出現したときに呼ばれるイベントです。 */
	UPROPERTY(BlueprintAssignable, Category = "Cage|Events")
	FOnCageRespawned OnRespawned;

	/** 捕獲したイノシシを檻へ収容します。 */
	UFUNCTION(BlueprintCallable, Category = "Cage")
	void CollectBoar(ABoarBase* Boar);

	/** 収容中のイノシシ数を返します。 */
	UFUNCTION(BlueprintPure, Category = "Cage")
	int32 GetCapturedBoarCount() const;

	/**
	 * 指定個体がこの檻に収容中か（GetCapturedBoarCountと同じ基準）を返します。読み取り専用です。
	 * 捕獲演出中でまだ檻へ届いていない個体と、檻の破壊で解放された個体はfalseです。
	 */
	bool IsBoarHoused(const ABoarBase* Boar) const;

	/** 現在収容中（GetCapturedBoarCountと同じ基準）の個体のBoarUniqueIdをOutへ追加します。IDの無い個体は除きます。 */
	void AppendHousedBoarUniqueIds(TArray<FName>& Out) const;

	/** 檻の現在HPを返します。 */
	UFUNCTION(BlueprintPure, Category = "Cage")
	float GetHP() const { return CurrentHp; }
	float GetMaxHP() const { return MaxHp; }

	/** 檻へダメージを与えます。HPが減ったときは檻の中心で命中VFXを出します。 */
	UFUNCTION(BlueprintCallable, Category = "Cage")
	void ApplyDamage(float Damage);

	/**
	 * Boarの突進など、命中位置が分かる攻撃でダメージを与えます（判定・HP処理はApplyDamageと同じ）。
	 * 実際にHPが減ったときだけ、HitLocationで命中VFX（プレイヤー被弾と同じ衝撃波）を出します。HitDirectionは押し込む向きです。
	 */
	void ApplyAttackDamage(float Damage, const FVector& HitLocation, const FVector& HitDirection);

	/** 檻が破壊状態かどうかを返します。 */
	UFUNCTION(BlueprintCallable, Category = "Cage")
	bool GetIsCageDestroyed() const { return bIsDestroyed; }

	/**
	 * Boarを遮る壁を囲むワールド座標のBounds。破壊中でCollisionが止まっている間も、復旧後に塞がる範囲として同じ値を返します。
	 * 壁が無い檻では無効なBoxです。
	 */
	FBox GetBoarBlockingBounds(const ABoarBase& Boar) const;

	/** 破壊から復旧までの待ち時間の設定値（秒、ゲーム時間）。0以下なら破壊と同時に復旧します。 */
	float GetRespawnDelay() const { return RespawnDelay; }

	/**
	 * 復旧までの残り時間（秒、ゲーム時間）。破壊中で復旧Timerが動いているときだけ0以上を返し、それ以外は負の値です。
	 * Pause中やStage停止中（SetStageStopped）はTimerごと止まるため減りません。見た目の再構築はこの値だけに従います。
	 */
	float GetRespawnRemainingSeconds() const;

private:
	/** 檻の収容・被弾・破壊状態を見た目へ反映するコンポーネント。 */
	UPROPERTY(VisibleAnywhere,Category="Cage|Visual")
	TObjectPtr<UCageVisualComponent> Presentation;

	/** ステージ開始時の初期化を完了したか。 */
	bool bStageInitialized = false;
	void NotifyHousedCountChanged();

	UFUNCTION()
	void HandleHousedBoarDestroyed(AActor* Actor);

	bool CanAdvance() const;
	/** ステージ終了により檻の進行処理を停止したか。 */
	bool bStageStopped = false;
	/** 最後にダメージを受けてからの経過時間（秒）。 */
	float SecondsSinceDamage = 0.0f;
	/** 回復量は未調整です。0で無効、Editorでステージごとに設定します。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Recovery", meta = (ClampMin = "0.0"))
	float RecoveryPerSecond = 0.0f;
	/** 最後の被弾から耐久値回復を始めるまでの待機時間（秒）。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Recovery", meta = (ClampMin = "0.0"))
	float RecoveryDelay = 0.0f;
	/** 指定された収容枠に対応するイノシシの配置位置を返します。 */
	FVector GetCapturedBoarLocation(int32 SlotIndex, const ABoarBase* Boar) const;

	/** 檻のコンポーネントを接続するルートです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cage|Components",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> SceneRoot;

	/** 捕獲したイノシシを配置する範囲です。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cage|Components",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> CapturedBoarArea;

	/** 収容中のイノシシです。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cage", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<ABoarBase>> CapturedBoars;

	/** 収容範囲の前方・右方向に沿った先頭枠のオフセット（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cage|Capture Layout",
		meta = (AllowPrivateAccess = "true"))
	FVector2D CapturedBoarCenterOffset = FVector2D::ZeroVector;

	/** 収容したイノシシを並べる格子の間隔（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cage|Capture Layout",
		meta = (AllowPrivateAccess = "true", ClampMin = "1.0"))
	float CapturedBoarSpacing = 140.0f;

	/** 収容位置を一列に並べる最大数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cage|Capture Layout",
		meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	int32 CapturedBoarsPerRow = 3;

	/** 個体の足元を収容範囲の下端から持ち上げる高さ（cm）。収容範囲の上方向へ適用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cage|Capture Layout",
		meta = (AllowPrivateAccess = "true"))
	float CapturedBoarFloorOffset = 2.0f;

	/** ダメージ処理の本体です。HitLocationがnullなら命中VFXを檻の中心に出します。HPが減ったらtrueを返します。 */
	bool ApplyDamageInternal(float Damage, const FVector* HitLocation, const FVector& HitDirection);

	/** 檻を破壊状態にします。 */
	UFUNCTION(BlueprintCallable, Category = "Cage")
	void DestroyCage();

	/** 檻を再出現させます。 */
	UFUNCTION(BlueprintCallable, Category = "Cage")
	void RespawnCage();

	/** 復旧で壁が戻る前に、範囲内に残っている未捕獲のBoarを檻のすぐ外へ移します。閉じ込めて動けなくなるのを防ぎます。 */
	void MoveBoarsOutBeforeRespawn();

	/** 檻の現在HPです。変更はApplyDamage・回復・Respawnを通し、BPからは読み取りのみです。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Cage", meta = (AllowPrivateAccess = "true"))
	float CurrentHp = 100.f;

	/** 檻の最大HPです。InitializeForStageで現在HPへ反映します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cage",meta = (AllowPrivateAccess = "true", ClampMin = "1.0"))
	float MaxHp = 100.f;

	/** 檻が破壊されてから再出現するまでの時間です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cage",meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float RespawnDelay = 10.f;

	/** 檻の再出現処理に使用するタイマーハンドルです。 */
	FTimerHandle RespawnTimerHandle;

	/** 破壊処理の多重実行を防ぐためのフラグです。 */
	bool bIsDestroyed = false;

	// ---- Audio（BoarAudioManagerSubsystem経由。未設定のSEは鳴らしません。Gameplayの判定には使いません） ----

	/** Boarの攻撃が命中してHPが減ったとき、檻の位置で鳴らします。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundBase> HitSound;

	/** HPがWarningHpRatio以下へ下がった瞬間に2Dで鳴らす警告です（毎フレームではなく、しきい値をまたいだ時）。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundBase> LowHpWarningSound;

	/** 耐久値低下の警告を出すHP比率（0～1）。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarningHpRatio = 0.3f;

	/** 危険域のまま攻撃が続いた場合の再警告間隔（ゲーム時間）です。0なら危険域へ入った時の1回だけです。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio", meta = (ClampMin = "0.0", Units = "s"))
	float WarningRepeatInterval = 6.0f;

	/** 破壊が確定した瞬間に2Dで鳴らします（GameOverではありません）。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundBase> DestroyedSound;

	/** 破壊で収容中のBoarが1体以上解放されたとき、檻の位置で鳴らします。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundBase> BoarReleasedSound;

	/** 時間経過で復旧（HP全快）したときに2Dで鳴らします。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundBase> RestoredSound;

	/** 位置付きSE（Hit / BoarReleased）の距離減衰です。未設定ならProject SettingsのDefault World Attenuationです。 */
	UPROPERTY(EditAnywhere, Category = "Cage|Audio")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	/** 警告音を最後に再生した時刻（秒）。 */
	double LastWarningSoundTime = -1.0e9;

	void PlayCageSound(USoundBase* Sound, bool bAs2D) const;
};
