#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerAirNetDropComponent.generated.h"

class ACharacter;
class AGadgetBase;
class ANetGadget;
class UAnimMontage;
class UAnimSequenceBase;
class UCharacterMovementComponent;

/** 空中アミ捕獲（Air Net Drop）の進行段階です。AnimBPや演出側から参照できます。 */
UENUM(BlueprintType)
enum class EAirNetDropPhase : uint8
{
	/** 空中アミ捕獲を実行していない状態です。 */
	None,
	/** 空中で一瞬ためる予備動作です。上昇を止めます。 */
	Anticipation,
	/** アミを前下へ振り下ろしながら急降下を開始する段階です。 */
	Swing,
	/** アミを前下へ構えたまま急降下している段階です。 */
	Drop,
	/** アミを引き戻して通常落下へ戻る段階です。急降下は終了済みです。 */
	Recovery,
	/** 着地の衝撃を受け止めて地上へ復帰する段階です。 */
	Landing
};

/**
 * 空中アミ捕獲の終わりをCharacterへ知らせます。
 * @param bAborted 再生失敗・外部Montageの割り込み・地上/空中以外への移行ならtrue（中断終了）、引き戻し・着地の完了ならfalseです。
 */
DECLARE_DELEGATE_OneParam(FOnAirNetDropFinished, bool /*bAborted*/);

/**
 * 空中アミ捕獲（予備動作→振り下ろし→急降下→引き戻し／着地）の実行を担当するComponentです。
 * - 使用開始の可否・ガジェットの使用状態・行動状態はCharacterが決め、このComponentは段階の進行・急降下の速度制御・Animationの再生だけを行います。
 * - 終わりはOnFinishedで返すだけで、ガジェット使用の終了処理はCharacterが行います（Characterの終了処理は必ずEndを呼びます）。
 * - 自分ではTickせず、CharacterのTickからTickDropを呼びます（スタミナと同じフレーム順を保つため）。
 * - 調整値はBP_PlayerCharacterのAirNetDropComponent（Details）から変更できます。
 */
UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UPlayerAirNetDropComponent : public UActorComponent
{
	GENERATED_BODY()

	friend class FBoarGameplayRegressionTest;
	friend class FBoarNetStunInterruptTest;
	friend class FBoarPlayerJumpDustTest;

public:
	UPlayerAirNetDropComponent();

	/** 引き戻し・着地の完了（false）または中断（true）の通知です。Characterが束縛します。 */
	FOnAirNetDropFinished OnFinished;

	/** 進行段階を返します。使用開始時に空中だった場合だけNone以外になります。 */
	UFUNCTION(BlueprintPure, Category = "AirNetDrop")
	EAirNetDropPhase GetPhase() const { return Phase; }

	/** 空中アミ捕獲を実行中かを返します。 */
	UFUNCTION(BlueprintPure, Category = "AirNetDrop")
	bool IsDropActive() const { return Phase != EAirNetDropPhase::None; }

	/** CharacterMovementの重力・AirControlを上書き中かを返します（ジャンプの短縮を止める判定に使います）。 */
	bool IsMovementOverridden() const { return bMovementOverridden; }

	/** 空中段階で、倍率を掛けたAirControlによる操舵を受け付けるかを返します（倍率0なら受け付けません）。 */
	bool AllowsAirSteering() const;

	/** 装備と移動状態だけから使用方式を決定します。演出欠落で地上用へ切り替えません。 */
	bool ShouldStart(const AGadgetBase* Gadget) const;

	/** 使用開始前にNotifyを持つ必須Animationと再生先を検証します。副作用はありません。 */
	bool HasPresentation() const;

	/**
	 * 移動制御を開始し、予備動作を再生します。
	 * 再生できない場合は変更した移動値を戻し、段階をNoneへ戻してからfalseを返します（呼び出し側がEndを呼ばなくても状態は残りません）。
	 */
	bool Begin();

	/** 予備動作→振り下ろし→急降下→引き戻しの時間経過による段階遷移と、急降下の速度制御を行います。実行中だけ呼びます。 */
	void TickDrop(float DeltaSeconds);

	/** 着地時に急降下を止め、着地Animationへ切り替えます。 */
	void HandleLanded();

	/** 終了します（移動値の復元・Montage停止）。ガジェット使用の終了処理の全経路から呼ばれ、複数回呼んでも安全です。 */
	void End();

	/** 実行中に破棄された（Level遷移・Characterの破棄など）ときも、移動値とMontageの終了通知を残しません。終了通知（OnFinished）は送りません。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 段階を切り替え、その段階のAnimationを再生します。再生できない場合はfalseです。 */
	bool EnterPhase(EAirNetDropPhase NewPhase);

	/** 急降下を開始します（上昇速度を打ち消し、初速を下向きに与えます）。 */
	void BeginDive();

	/** 急降下の時間上限で判定窓を閉じ、移動設定を戻して引き戻しへ進みます。 */
	void BeginRecovery();

	/** 変更したCharacterMovementの値を元に戻します。複数回呼んでも安全です。 */
	void RestoreMovement();

	/** AnimationをFullBodyスロットで再生し、終了通知を登録します。 */
	bool PlayAnimation(UAnimSequenceBase* Animation, float PlayRate, int32 LoopCount, float StartTime);

	/** 再生中のMontageの終了通知を外します。段階切替時の割り込みを中断扱いにしないためです。 */
	void ClearMontageDelegate();

	/** Montageの終了通知です。引き戻し・着地の完了で終了を通知し、外部からの割り込みでは中断を通知します。 */
	void OnMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	/** 中断終了をCharacterへ通知します。 */
	void Abort();

	ACharacter* GetOwnerCharacter() const;
	UCharacterMovementComponent* GetOwnerMovement() const;
	class UAnimInstance* GetOwnerAnimInstance() const;

	/** 現在装備中の網ガジェットを返します。網以外ならnullptrです。 */
	ANetGadget* GetEquippedNetGadget() const;

	/** 予備動作のAnimationです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimSequenceBase> AnticipationAnimation;

	/** 前下への振り下ろしAnimationです。Capture ON NotifyはこのAnimation上にあります。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimSequenceBase> SwingAnimation;

	/** 急降下中にループする構えAnimationです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimSequenceBase> LoopAnimation;

	/** アミを引き戻して通常落下へ戻るAnimationです。Capture OFF Notifyを含みます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimSequenceBase> RecoveryAnimation;

	/** 着地Animationです。冒頭にアミを地面へ叩き付けるCapture ON/OFF Notifyを含みます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimSequenceBase> LandAnimation;

	/** Animationを再生するスロット名です（ABP_PlayerのSlotノード）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true"))
	FName SlotName = TEXT("FullBody");

	/** 段階間・開始終了時のブレンド秒数です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float BlendTime = 0.08f;

	/** 予備動作の秒数です。予備動作Animationはこの秒数に合わせて再生速度を変えます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Timing", meta = (AllowPrivateAccess = "true", ClampMin = "0.02", Units = "s"))
	float AnticipationDuration = 0.12f;

	/** 予備動作中の上昇速度の上限(cm/s)です。ジャンプ上昇中に発動しても上昇が続かないようにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float AnticipationMaxRiseSpeed = 120.0f;

	/** 予備動作中の重力倍率（元のGravityScaleに乗算）です。小さいほど一瞬ためる感じが強くなります。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float AnticipationGravityMultiplier = 0.35f;

	/** 振り下ろしAnimationの再生速度です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Animation", meta = (AllowPrivateAccess = "true", ClampMin = "0.1"))
	float SwingPlayRate = 1.15f;

	/** 急降下開始時の下向き初速(cm/s)です。すでにこれより速く落下している場合はその速度を維持します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float InitialDownSpeed = 450.0f;

	/** 急降下中の下向き加速度(cm/s^2)です。急降下中は通常重力の代わりにこの値で加速します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s^2"))
	float DownAcceleration = 1800.0f;

	/** 急降下中の最大落下速度(cm/s)です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm/s"))
	float MaxFallSpeed = 1200.0f;

	/** 急降下を続ける最大秒数（振り下ろし開始から）です。高所では経過後に引き戻して通常落下へ戻ります。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Timing", meta = (AllowPrivateAccess = "true", ClampMin = "0.05", Units = "s"))
	float MaxDiveDuration = 0.65f;

	/** 空中アミ捕獲中のAirControl倍率です（元のAirControlに乗算）。0で空中の操作入力を受け付けません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float HorizontalControlMultiplier = 0.4f;

	/** 急降下開始時に水平速度へ掛ける倍率です。1で発動時の水平移動をそのまま維持します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Movement", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "1.0"))
	float HorizontalVelocityScale = 0.75f;

	/** 着地Animationを何秒で終えるかです。着地Animationはこの秒数に合わせて再生速度を変えます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Timing", meta = (AllowPrivateAccess = "true", ClampMin = "0.05", Units = "s"))
	float LandingRecoveryDuration = 0.35f;

	/** 捕獲判定窓が閉じた後（引き戻し中）に着地した場合の、着地Animationの開始位置（秒）です。冒頭の叩き付けNotify(ON/OFF)より後ろから始め、閉じた判定窓を再び開かないようにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AirNetDrop|Timing", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float LandingSkipCaptureTime = 0.15f;

	/** 現在の段階です。 */
	EAirNetDropPhase Phase = EAirNetDropPhase::None;
	/** 現在の段階に入ってからの経過秒数です。 */
	float PhaseElapsed = 0.0f;
	/** 急降下（振り下ろし開始）からの経過秒数です。 */
	float DiveElapsed = 0.0f;
	/** CharacterMovementの値を上書き中かです。 */
	bool bMovementOverridden = false;
	/** 開始前のGravityScaleです。 */
	float SavedGravityScale = 1.0f;
	/** 開始前のAirControlです。 */
	float SavedAirControl = 0.0f;
	/** 現在の段階で再生しているMontageです。段階切替や外部の割り込みを識別します。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> Montage;
};
