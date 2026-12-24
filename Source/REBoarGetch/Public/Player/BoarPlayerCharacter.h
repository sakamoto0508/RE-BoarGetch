#pragma once

#include "CoreMinimal.h"
#include "Audio/BoarAudioTypes.h"
#include "Gadget/GadgetBase.h"
#include "Player/PlayerStamina.h"
#include "Player/PlayerActionRules.h"
#include "Player/PlayerAirNetDropComponent.h"
#include "GameFramework/Character.h"
#include "BoarPlayerCharacter.generated.h"

class UHealthComponent;
class UGadgetComponent;
class UCaptureComponent;
class UPlayerHitReactionComponent;
class UPlayerAirNetDropComponent;
class UPlayerSwordAttackComponent;
class UFootstepDustComponent;
class UPlayerFootstepAudioComponent;
class UPlayerJumpDustComponent;
class UCameraComponent;
class USpringArmComponent;
class UPrimitiveComponent;
class UAnimSequenceBase;
class UAnimMontage;
class ABoarBase;
class ANetGadget;
struct FBoarGadgetLoadoutContext;
struct FHitResult;

/**
 * ダッシュ用スタミナの変更通知です。HUDなど表示側はこの値を表示するだけで、計算はCharacterが行います。
 * @param bDashLocked スタミナ切れでDashを禁止中（再使用しきい値まで未回復）ならtrueです。
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnPlayerStaminaChanged, float, CurrentStamina, float, MaxStamina, bool, bDashLocked);

/** ダメージが成立した被弾の情報です。Gameplay側が確定した結果だけを演出側へ渡します。無敵中・攻撃判定外・Stage停止中など、ダメージが成立しなかった接触では作られません。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarPlayerHitInfo
{
	GENERATED_BODY()

	/** 攻撃してきたActorです（突進中のBoar）。テスト等で直接Stunした場合はnullptrです。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	TObjectPtr<AActor> Attacker = nullptr;

	/** 命中時の攻撃側の位置です。Camera Impulseの発生源に使います。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	FVector AttackerLocation = FVector::ZeroVector;

	/** プレイヤー側の命中位置です（攻撃側を向いたCapsule表面・胴の高さ）。衝撃波の中心に使います。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	FVector HitLocation = FVector::ZeroVector;

	/** 攻撃側からプレイヤーへ向かう水平方向（吹き飛ぶ向き）です。不明な場合はプレイヤーの後方です。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	FVector HitDirection = FVector::ZeroVector;

	/** 命中時に空中にいたかです。空中被弾は着地してからしりもち・起き上がりへ進みます。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	bool bAirborne = false;

	/** この命中でHP0になったか（GameOverのダウン）です。trueのときStunは始まらず、演出は衝撃波と頭上の星だけです（カメラ・SE等はGameOver演出側）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Player|Hit")
	bool bLethal = false;
};

/** ダメージが成立した被弾を通知します。命中インパクト演出用です。HP0のダウンでも通知します（HitInfo.bLethal = true）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerHitReceived, const FBoarPlayerHitInfo&, HitInfo);
/** Stunが始まったことを通知します（操作不能の開始）。頭上の状態表示用です。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerStunStarted, const FBoarPlayerHitInfo&, HitInfo);
/**
 * Stunの残り時間の計測が始まったことを通知します。地上被弾では被弾直後、空中被弾では着地時です。
 * @param RecoveryDuration この通知から操作が戻るまでの秒数（しりもち→起き上がりの尺）です。
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerStunRecoveryStarted, float, RecoveryDuration);
/**
 * Stunが終わったことを通知します。
 * @param bInterrupted ダウン（HP0）・Actor破棄などで時間満了前に打ち切られた場合はtrueです。
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerStunEnded, bool, bInterrupted);

// プレイヤーキャラクターを管理するクラスです。
// 主に以下の処理を担当します。
// ・カメラ基準のキャラクター移動
// ・ジャンプと二段ジャンプ
// ・ダッシュ
// ・ガジェットの使用と切り替え
// ・イノシシの捕獲
// ・イノシシ接触時のダメージ、スタン、無敵時間
// ・プレイヤー行動状態の管理
/** プレイヤーの移動・ガジェット使用・被弾に伴う行動状態を管理する。 */
UCLASS()
class REBOARGETCH_API ABoarPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:

	/** Component、カメラ、移動設定を含むプレイヤーの初期状態を構築します。 */
	ABoarPlayerCharacter(const FObjectInitializer& ObjectInitializer);
	/** GameModeが解決した依存先を受け取り、HPと装備を一度だけ準備します。 */
	bool InitializeForPlay(const FBoarGadgetLoadoutContext& Context);

	/**
	 * Stage進行側から、Gadget使用・Dash・移動とActorの被ダメージ可否を切り替えます。
	 * 停止は使用中断→Dash停止→移動無効化の順。再開は従来どおりWalkingを設定します。
	 * 呼び出すたびに反映し、Stun・Downed・無敵の状態とTimer、Controllerの入力ロック、Cooldownは各所有者に任せます。
	 */
	void SetStageStopped(bool bStopped);
	bool IsReadyForPlay() const { return bStageInitialized; }
	/** 場所ごとのジャンプ回数の上限を適用します。0以下なら制限せず、MaxJumpCountSettingに戻します。 */
	void SetJumpCountLimit(int32 Limit);
	/** MaxJumpCountSettingと場所の上限から、実際のジャンプ可能回数を決めます（1以上）。 */
	static int32 ResolveJumpMaxCount(int32 Setting, int32 Limit);
	/**
	 * 着地1回で鳴らす着地音を選びます。鳴らさない場合はnullptrです。
	 * 空中アミの急降下からの着地は落下速度に関係なくAirNetSlamLand（未設定ならHardLand）、それ以外はMinLandSpeed未満で無音、HardLandSpeed以上でHardLandです。
	 * HardLandが未設定ならLandを使います。FallSpeedは接地直前の下向き速度（cm/s、正の値）です。
	 */
	static USoundBase* SelectLandSound(const FBoarPlayerAudioSettings& Audio, float FallSpeed, bool bAirNetDropLanding);
	/** 着地音を接地の何秒前に鳴らすか（秒）を返します。空中アミの急降下中はAirNetSlamLandLeadTime、それ以外はLandSoundLeadTimeです。 */
	static float SelectLandSoundLeadTime(const FBoarPlayerAudioSettings& Audio, bool bAirNetDropLanding);
	/** 落下中の位置・速度・重力（GravityZ、下向きが負）から、LeadTime秒後の位置を返します。着地音の先読みSweepの終点に使います。 */
	static FVector PredictFallLocation(const FVector& Location, const FVector& Velocity, float GravityZ, float LeadTime);
	/** 下向き速度VelocityZ・重力GravityZのまま、TimeToImpact秒後に接地したときの落下速度（cm/s、下向きが正）を返します。 */
	static float PredictImpactFallSpeed(float VelocityZ, float GravityZ, float TimeToImpact);

private:
	friend class FBoarGameplayRegressionTest;
	friend class FBoarNetStunInterruptTest;
	friend class FBoarPlayerStunLockTest;
	friend class FCaptureCameraInputLockTest;
	friend class FBoarRadarHoldLifecycleTest;
	/** ステージ開始時のキャラクター初期化を済ませたか。 */
	bool bStageInitialized = false;

protected:

	/** BP既定値（MaxStamina等）の適用後に、スタミナを最大値で初期化します。 */
	virtual void PostInitializeComponents() override;
	/** HPイベントと接触判定を登録し、ゲーム開始時の状態を初期化します。 */
	virtual void BeginPlay() override;
	/** ダッシュスタミナの消費・回復と、空中アミ捕獲中の急降下制御、剣の攻撃を更新します。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 地上・上昇・落下への遷移に合わせてプレイヤー行動状態を更新します。 */
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;
	/** 空中被弾のStunは着地してから残り時間の計測を始めます。着地SE・着地の土煙・剣の空中攻撃の使用権もここで1回だけ通知します。 */
	virtual void Landed(const FHitResult& Hit) override;
	/** ジャンプが実際に成立したとき（入力の受付ではなく跳躍速度の適用後）に、土煙の演出へ地上／空中ジャンプを、剣へ2段ジャンプの成立を通知します。 */
	virtual void OnJumped_Implementation() override;
	/** Level遷移・Retry・破棄でStunのTimerと状態を残さず、演出側へ終了を通知します。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** ガジェット使用開始時のアニメ通知入口です（AnimBP側で実装）。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Gadget")
	void OnGadgetUseStarted(EGadgetUseStyle UseStyle, AGadgetBase* Gadget);

	/** ガジェット使用終了時のアニメ通知入口です（AnimBP側で実装）。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Gadget")
	void OnGadgetUseStopped(EGadgetUseStyle UseStyle, AGadgetBase* Gadget);

	/** ガジェット使用アニメーションの終了時に呼び出します。 */
	UFUNCTION(BlueprintCallable, Category = "Player|Gadget")
	void FinishGadgetUseAnimation(bool bWasInterrupted);

	/** ガジェット使用アニメーションが中断されたことをAnimBPへ通知します。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Animation")
	void OnGadgetUseInterrupted();

public:

	/** 移動。 */
	void Move(const FVector2D& Input);

	/** 視点操作。 */
	void Look(const FVector2D& Input);

	/** ジャンプスタート。 */
	void StartJump();

	/** ジャンプ終了。 */
	void StopJump();

	/** ダッシュ開始。 */
	void StartDash();

	/** ダッシュ終了。 */
	void StopDash();

	/** ガジェット使用開始。剣の攻撃中は、次の段への入力として扱います。 */
	void StartGadgetUse();

	/** ガジェット使用終了。 */
	void StopGadgetUse();
	/** 装備変更・Stage終了から既存の中断経路を呼び出します。 */
	void InterruptGadgetUse() { EndGadgetUse(true); }

	/**
	 * 網の捕獲判定窓を今開いてよいかを返します。AnimNotifyとNetGadgetの両方から確認します。
	 * GadgetBase::IsUsingはOneShotで開始直後にfalseへ戻るため使わず、Character側の使用状態で判断します。
	 * @param Gadget 判定窓を開こうとしている網です。現在装備中のガジェットと一致する必要があります。
	 * @param MontageInstanceID Notify元のMontage再生インスタンスです。不明ならINDEX_NONEを渡します。
	 */
	bool CanOpenNetCaptureWindow(const ANetGadget* Gadget, int32 MontageInstanceID = INDEX_NONE) const;

	/** 指定スロットのガジェットへ切替（プレイ中のクイック切替）。Hold使用中は使用を終了してから切り替えます。 */
	void SwitchGadgetSlot(int32 SlotIndex);

	/** 捕獲開始。 */
	/**
	 * 将来の「プレイヤーが捕獲される」ルール用入口です。
	 * 現在のゲームプレイ経路からは未使用ですが、Capture状態とComponentを一式で残しています。
	 */
	void Capture();

	//-------------------------------------------------
	// Getter
	//-------------------------------------------------

	/** プレイヤーのHP管理Componentを取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	UHealthComponent* GetHealthComponent() const
	{
		return HealthComponent;
	}

	/** プレイヤーのガジェット管理Componentを取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	UGadgetComponent* GetGadgetComponent() const
	{
		return GadgetComponent;
	}

	/** プレイヤーの捕獲管理Componentを取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	UCaptureComponent* GetCaptureComponent() const
	{
		return CaptureComponent;
	}

	/** 現在のプレイヤー行動状態を取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	EPlayerActionState GetPlayerActionState() const
	{
		return bMenuOpen ? EPlayerActionState::Menu : CurrentActionState;
	}
	void SetMenuOpen(bool bOpen) { bMenuOpen = bOpen; }

	/** HP0でダウンしているかを返します。ダウン後はStun・移動・ガジェットへ戻りません。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsDowned() const { return bIsDowned; }

	/** 被弾Stun中かを返します。各行動の可否はこの状態とStage・Gadget等の条件を組み合わせて判定します。 */
	UFUNCTION(BlueprintPure, Category = "Player|Stun")
	bool IsStunned() const { return bIsStunned; }

	/** 被弾演出を担当するComponentを取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	UPlayerHitReactionComponent* GetHitReactionComponent() const { return HitReactionComponent; }

	/** 空中アミ捕獲を担当するComponentを取得します。 */
	UFUNCTION(BlueprintPure, Category = "Player")
	UPlayerAirNetDropComponent* GetAirNetDropComponent() const { return AirNetDropComponent; }

	/** ダメージが成立した被弾（HP0のダウンを除く）の通知です。演出はこの結果を受けて再生します。 */
	UPROPERTY(BlueprintAssignable, Category = "Player|Stun")
	FOnPlayerHitReceived OnPlayerHitReceived;

	/** Stun（操作不能）の開始通知です。 */
	UPROPERTY(BlueprintAssignable, Category = "Player|Stun")
	FOnPlayerStunStarted OnStunStarted;

	/** Stunの残り時間の計測開始通知です（地上被弾は即時、空中被弾は着地時）。 */
	UPROPERTY(BlueprintAssignable, Category = "Player|Stun")
	FOnPlayerStunRecoveryStarted OnStunRecoveryStarted;

	/** Stunの終了通知です。中断（ダウン・破棄）でも必ず1回届きます。 */
	UPROPERTY(BlueprintAssignable, Category = "Player|Stun")
	FOnPlayerStunEnded OnStunEnded;

	/** ガジェット使用中かを返します。 */
	UFUNCTION(BlueprintPure, Category = "Player|Gadget")
	bool IsGadgetInUse() const
	{
		return bIsGadgetInUse;
	}

	/** 現在ガジェットの使用タイプを返します。 */
	UFUNCTION(BlueprintPure, Category = "Player|Gadget")
	EGadgetUseStyle GetCurrentGadgetUseStyle() const
	{
		return CurrentGadgetUseStyle;
	}

	/** 空中アミ捕獲の進行段階を返します。使用開始時に空中だった場合だけNone以外になります。 */
	UFUNCTION(BlueprintPure, Category = "Player|Gadget|AirNetDrop")
	EAirNetDropPhase GetAirNetDropPhase() const;

	/** 空中アミ捕獲を実行中かを返します。 */
	UFUNCTION(BlueprintPure, Category = "Player|Gadget|AirNetDrop")
	bool IsAirNetDropActive() const;

	//-------------------------------------------------
	// ---- ダッシュとスタミナ ----
	//-------------------------------------------------

	/** スタミナの値またはDash禁止状態が変わったときに通知します。 */
	UPROPERTY(BlueprintAssignable, Category = "Player|Stamina")
	FOnPlayerStaminaChanged OnStaminaChanged;

	/** 現在のスタミナです。 */
	UFUNCTION(BlueprintPure, Category = "Player|Stamina")
	float GetCurrentStamina() const { return Stamina.GetCurrent(); }

	/** スタミナの最大値です。 */
	UFUNCTION(BlueprintPure, Category = "Player|Stamina")
	float GetMaxStamina() const { return MaxStamina; }

	/** スタミナ切れでDashを禁止中か（再使用しきい値まで未回復か）を返します。 */
	UFUNCTION(BlueprintPure, Category = "Player|Stamina")
	bool IsDashLockedByExhaustion() const { return Stamina.IsExhausted(); }

	/** Dash速度を適用中かを返します。Dash入力の押下状態ではありません。 */
	UFUNCTION(BlueprintPure, Category = "Player|Stamina")
	bool IsDashing() const { return bIsDashing; }

	/** Playerの移動SE設定です（足音はAnimNotify_BoarFootstepの通知を受けたUPlayerFootstepAudioComponentが参照します）。 */
	const FBoarPlayerAudioSettings& GetPlayerAudio() const { return PlayerAudio; }

	/** Player位置から位置付きSEを一度鳴らします（BoarAudioManagerSubsystem経由。未設定なら何もしません）。 */
	void PlayPlayerSound(USoundBase* Sound, float VolumeMultiplier = 1.0f) const;

private:
	/** ジャンプ・着地・ダッシュ・足音のSEです。Gameplayの判定には使いません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Audio", meta = (AllowPrivateAccess = "true"))
	FBoarPlayerAudioSettings PlayerAudio;

	/** 落下中に足元を先読みし、接地のLandSoundLeadTime秒前に着地音を鳴らします。Tickから呼びます。 */
	void TickLandSoundPrediction();
	/** 今回の落下で、先読みにより着地音を鳴らし済みならtrueです。Landedで二重に鳴らさないために使います。 */
	bool bLandSoundPlayedThisFall = false;

	/** UIFlowが設定するメニュー表示状態。行動表示とDash消費判定で参照し、入力ロックはControllerが管理します。 */
	bool bMenuOpen = false;
	/** 被弾判定用。イノシシ接触時にダメージ/スタン/無敵を開始します。 */
	UFUNCTION()
	void OnCapsuleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** PlayerとBoarのCapsuleは互いにPawnをBlockするためOverlapが発生しません。Blocking Hitも同じ接触判定へ渡します。 */
	UFUNCTION()
	void OnCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

	/** Boarとの接触でダメージ/スタン/無敵（HP0ではダウン）を開始します。 */
	void HandleBoarContact(AActor* OtherActor);

	/** 死亡イベント受信時にGameModeへ通知します。 */
	UFUNCTION()
	void OnDeath();

	/**
	 * 操作不能のスタン状態を開始します。
	 * 入力はIsGameplayActionBlockedで一元的に拒否し、CharacterMovementは止めずに重力・ノックバック・着地を処理させます
	 * （DisableMovementは空中で静止してしまい、Stage停止など他の所有者の移動停止と区別できないため使いません）。
	 */
	void BeginStun(const FBoarPlayerHitInfo& HitInfo);
	/** 攻撃元のない直接のStun開始です（テスト・既存呼び出し用）。 */
	void BeginStun();

	/** Stunの残り時間（StunDuration）の計測を始めます。空中被弾では着地時、または着地待ちの上限で呼ばれます。 */
	void StartStunRecovery();

	/** Stun本体と着地待ちのTimerを解除します。初回開始・再開始・終了で古い通知を持ち越さないために使います。 */
	void ClearStunTimers();

	/** HP0時にStunの代わりに呼び、行動を止めてダウン状態にします（ダウンアニメはGameOver演出が再生）。 */
	void EnterDowned();

	/** スタン時間の満了で通常移動へ復帰します。 */
	void EndStun();

	/**
	 * Stunを終了します。正常終了・中断のどちらからも呼ばれ、何度呼んでも安全です。
	 * 自分が変更した回転設定だけを戻し、Stage停止など他の所有者による移動停止・入力停止は解除しません。
	 */
	void FinishStun(bool bInterrupted);

	/**
	 * CharacterMovementのbOrientRotationToMovement（移動方向への自動回転）を、現在の状態から決めて適用します。
	 * この値を書く唯一の経路です。Stun中と、移動を止めるガジェット使用中（空中アミを含む）はfalse、それ以外はtrueです。
	 * Stun・ガジェット使用の状態を変えた直後に呼びます。新しく向きを固定する状態を増やすときは、ここに条件を足します。
	 */
	void RefreshOrientRotationToMovement();

	/** 接触ダメージを拒否するか。被弾後の無敵時間に加え、操作できない捕獲カメラ中も拒否します。 */
	bool IsInvincible() const;

	/** 無敵状態を有効にし、終了Timerをゲーム時間の秒数で設定または置き換えます。呼び出し側で期間を決定します。 */
	void StartInvincibility(float DurationSeconds);

	/** 無敵時間の満了時に接触被弾のガードを解除します。 */
	void EndInvincible();

	/** ガジェット使用終了処理。 */
	void EndGadgetUse(bool bWasInterrupted);

	/**  地上での入力状態に応じてIdle・Walk・Runを設定します。 */
	void UpdateGroundActionState(bool bHasMoveInput);

	/** プレイヤーの現在行動状態を変更します。 */
	void SetPlayerActionState(EPlayerActionState NewState);

	/**
	 * Stage停止・Stun・Downedで通常のGameplay行動が止まっているか返します。
	 * Gadgetの使用状態やControllerの入力ロックは、それぞれの用途で別に確認します。
	 */
	bool IsGameplayActionBlocked() const;

	/** 移動・ジャンプ・ダッシュを受け付けられるか確認します。使用中は開始時に保存したCanMoveWhileUsingに従います。 */
	bool CanUseMovementActions() const;

	/**
	 * プレイ中のクイックSlot切替を受け付けられるか確認します。
	 * Hold使用中と剣の攻撃の後半は終了してから切り替え、それ以外のOneShot使用中（アミ等）は拒否します。
	 * Pause Menuの装備変更（UGadgetComponent::SetGadgetSlot）はこの判定を通りません。
	 */
	bool CanSwitchGadgetSlot() const;

	/** ジャンプ・ダッシュのために、今のガジェットの使用（剣の攻撃の後半）を打ち切れるか確認します。 */
	bool CanCancelGadgetUse() const;

	/** 剣の攻撃中かを返します。 */
	bool IsSwordAttacking() const;

	/** Gadget使用開始などGadget使用中は受け付けない行動入力を禁止する状態か確認します。 */
	bool IsActionLocked() const;

	/** 行動の可否・行動状態の判定に渡す、現在の状態を集めます。 */
	FPlayerActionStatus MakeActionStatus() const;

	/** 空中アミ捕獲の終わりを受け、完了ならAnimation完了として、中断なら中断としてガジェット使用を終了します。 */
	void HandleAirNetDropFinished(bool bAborted);

	/** 地上のガジェット使用でBP（OnGadgetUseStarted）が開始したMontageです。中断時に止める対象を限定します。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> GadgetUseMontage;
	/** GadgetUseMontageの再生インスタンスIDです。古いインスタンスのNotify・終了通知を今回の使用と区別します。 */
	int32 GadgetUseMontageInstanceID = INDEX_NONE;

	/** 今回の使用で開始した地上Montageだけを停止し、記録を消します。 */
	void StopGadgetUseMontage();

	//-------------------------------------------------
	// Components
	//-------------------------------------------------

	/** プレイヤーのHPと死亡通知を管理するComponentです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UHealthComponent> HealthComponent;

	/** ガジェットのスロット、装備、使用状態を管理するComponentです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UGadgetComponent> GadgetComponent;

	/** プレイヤー自身の捕獲状態を管理するComponentです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCaptureComponent> CaptureComponent;

	/** 被弾・Stunの演出（衝撃波・Hit Flash・SE・Camera・しりもちAnimation・頭上VFX）を担当するComponentです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerHitReactionComponent> HitReactionComponent;

	/** 空中アミ捕獲（予備動作→振り下ろし→急降下→引き戻し／着地）の実行を担当するComponentです。調整値はこのComponentのDetailsで変更します。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerAirNetDropComponent> AirNetDropComponent;

	/** 剣の攻撃（連撃・向き・前進・空中攻撃の使用権）の実行を担当するComponentです。調整値はDA_Sword_Attacksで変更します。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerSwordAttackComponent> SwordAttackComponent;

	/** 走行中の接地で足元に出す土煙（演出のみ）。量・勢い・色はこのComponentのDetailsで調整します。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFootstepDustComponent> FootstepDustComponent;

	/** 接地面に応じた足音の選択・再生要求（演出のみ）。音源・調整値はPlayer Audioで設定し、このComponentは状態だけを持ちます。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerFootstepAudioComponent> FootstepAudioComponent;

	/** ジャンプ・二段ジャンプ・着地で足元に出す土煙（演出のみ）。量・広がり・色はこのComponentのDetailsで調整します。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerJumpDustComponent> JumpDustComponent;

	/** 独自のカメラ制御用Component。（Aim・LockOnなどを担当） */
	//UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components",meta = (AllowPrivateAccess = "true"))
	//TObjectPtr<UCameraComponent> CameraComponentEx;

	//-------------------------------------------------
	// ---- 移動の設定 ----
	//-------------------------------------------------

	/** Yaw回転速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement",meta = (AllowPrivateAccess = "true"))
	float RotationRate = 720.f;

	/**
	 * 移動可能なHold型ガジェット（ボアレーダー等）を静止して構えている間、カメラの左右へ身体を向ける補間速度です。
	 * 大きいほど速く追従します。0では旋回しません。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Gadget", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float HoldUseStationaryTurnInterpSpeed = 8.0f;

	/** 水平速度がこの値（cm/s）未満で移動入力がないとき、Hold使用中の静止として扱います。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Gadget", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float HoldUseStationarySpeedThreshold = 20.0f;

	/** 移動可能なHold型ガジェットを静止して構えている間、身体のYawをカメラのYawへ滑らかに合わせます。 */
	void TickHoldUseFacing(float DeltaSeconds);

	/** ジャンプ速度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement",meta = (AllowPrivateAccess = "true"))
	float JumpVelocity = 700.f;
	
	/** 上昇中にジャンプボタンを離したとき、上向き速度に掛ける倍率です（1で無効）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float JumpCutMultiplier = 0.5f;

	/** ジャンプ可能回数です（2で二段ジャンプ）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement",meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	int32 MaxJumpCountSetting = 2;

	/** 空中での操作性。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement"
		,meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float AirControl = 0.35f;

	/** 通常時の移動速度です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement",meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float WalkSpeed = 500.0f;

	/** ダッシュ時の移動速度です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement",meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float DashSpeed = 900.0f;

	/** スタミナの最大値です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "1.0"))
	float MaxStamina = 100.0f;

	/** 地上で実際にDash移動している間の消費量(/秒)です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float DashDrainPerSecond = 25.0f;

	/** 回復開始後の回復量(/秒)です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float StaminaRegenPerSecond = 20.0f;

	/** 最後に実際に消費してから回復を始めるまでの秒数です。Pause中は進みません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float StaminaRegenDelay = 0.7f;

	/** スタミナ切れ後、Dashを再使用できるようになる残量（最大値に対する割合）です。再使用にはDash入力の押し直しも必要です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float DashRestartThresholdRatio = 0.25f;

	/** 消費対象とみなす最低の水平速度(cm/s)です。壁に向かって押し付けているだけ・停止中は実速度がこれを下回り、消費しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Stamina", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float DashDrainMinSpeed = 50.0f;

	/** 被弾時のスタン秒数です（地上被弾は被弾から、空中被弾は着地から数えます）。しりもち→起き上がりのAnimationはこの秒数に合わせて再生速度を変えるため、起き上がり完了と操作復帰が一致します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stun",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float StunDuration = 1.6f;

	/** 空中被弾で着地を待つ最大秒数です。高所・落下継続でもこの秒数を過ぎたらスタンの残り時間を数え始めます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stun",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float StunAirborneMaxWait = 1.5f;

	/** 地上被弾で攻撃方向へ押し出す初速(cm/s)です。入力なしの通常の減速で止まります。0でその場に止まります。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stun",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float StunKnockbackSpeed = 380.0f;

	/** 空中被弾で攻撃方向へ流す水平速度(cm/s)です。縦の速度（落下）はそのまま維持します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stun",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float StunAirborneKnockbackSpeed = 220.0f;

	/** 被弾時に攻撃してきた方向へ体を向けます。後ろへ倒れるリアクションで攻撃方向が伝わるようにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Stun",meta = (AllowPrivateAccess = "true"))
	bool bFaceAttackerOnStun = true;

	/** 被弾から数える無敵秒数の下限です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float InvincibleDuration = 1.0f;

	/** スタン終了（起き上がり）後に続ける無敵秒数です。起き上がった瞬間の再被弾を防ぎます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat",meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float PostStunInvincibleDuration = 0.6f;

	/** 被弾時に減るHP量です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat",meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float ContactDamage = 1.0f;

	/** TPS用のカメラブームです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** TPS用の追従カメラです。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	/** BPで調整しやすいカメラ距離です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Camera", meta=(AllowPrivateAccess="true"))
	float CameraArmLength = 350.0f;

	// 一時状態フラグ。入力・被弾処理のガード条件として使う。
	/** 現在ダッシュ速度を適用しているかを表します（Dash入力の押下状態とは別）。スタミナ切れではキーを押したままでもfalseへ戻り、押し直し（StartDash）以外では再びtrueになりません。 */
	bool bIsDashing = false;

	/** スタミナ（消費・回復・枯渇とDashの再使用禁止）です。PostInitializeComponentsで満タンにします。経過時間はTickで進むためPause中は止まります。 */
	FPlayerStamina Stamina;
	/** 最後に通知した値です。変化したときだけOnStaminaChangedを発火します。 */
	float LastBroadcastStamina = -1.0f;
	/** 通知の重複を避けるために保持する直近のダッシュロック状態。 */
	bool bLastBroadcastDashLocked = false;

	/** Dash移動が成立しているかを見て、スタミナを1フレーム分進めます（計算はFPlayerStamina）。 */
	void TickStamina(float DeltaSeconds);
	/** BP既定値（Movement|Stamina）からスタミナの調整値を作ります。 */
	FPlayerStaminaSettings MakeStaminaSettings() const;
	/** 地上で移動入力があり、実際にDash移動が成立しているときだけtrueを返します。 */
	bool ShouldDrainDashStamina() const;
	/** スタミナ切れによる禁止中でなく、残量があればDashを開始できます。 */
	bool CanStartDash() const;
	/** Dash状態に応じたWalk/Dash速度をMaxWalkSpeedへ適用する唯一の経路です。 */
	void ApplyGroundMoveSpeed();
	/** 値または禁止状態が変化した場合（bForceなら常に）OnStaminaChangedを発火します。 */
	void BroadcastStaminaChanged(bool bForce = false);
	/** 被弾による操作制限の正本。着地待ちと回復時間の計測中を含み、FinishStunで解除します。 */
	bool bIsStunned = false;
	/** 被弾後・起き上がり後の無敵時間の正本。Stunと独立し、対応する終了Timerで解除します。 */
	bool bIsInvincible = false;
	/** HP0でダウンした状態です。Stun終了Timer等で通常状態へ戻さないためのガードです。 */
	bool bIsDowned = false;
	/** 入力制限と捕獲Notifyの対象となる使用区間。Gadget本体の起動・Cooldownとは寿命が異なります。 */
	bool bIsGadgetInUse = false;
	/** 直前の移動更新で入力が存在したかを保持し、状態更新の重複を抑えます。 */
	bool bHadMoveInput = false;
	/** 現在使用しているガジェットの使用形式です。 */
	EGadgetUseStyle CurrentGadgetUseStyle = EGadgetUseStyle::OneShot;
	// 使用開始時にAGadgetBase::CanMoveWhileUsingから確定し、使用中に装備が入れ替わっても判定が変わらないようCharacter側へ保存します。空中アミでは常にfalseです。
	/** 今回の使用が移動・ジャンプ・ダッシュを許可するかです。 */
	bool bGadgetUseAllowsMovement = false;
	/** 移動・Gadget等から決まる行動表示。被弾や入力可否は個別のGameplay状態から判定します。 */
	EPlayerActionState CurrentActionState = EPlayerActionState::Idle;
	/** スタン終了処理を実行するTimerの識別子です。 */
	FTimerHandle StunTimerHandle;
	/** 空中被弾で着地を待つ上限のTimerです。 */
	FTimerHandle StunAirborneWaitTimerHandle;
	/** 空中被弾で、着地（残り時間の計測開始）を待っている間trueです。 */
	bool bStunAwaitingLanding = false;
	/** 無敵時間終了処理を実行するTimerの識別子です。 */
	FTimerHandle InvincibleTimerHandle;
};
