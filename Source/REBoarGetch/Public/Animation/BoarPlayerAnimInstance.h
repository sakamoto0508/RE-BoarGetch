#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/BoarRadarArmState.h"
#include "BoarPlayerAnimInstance.generated.h"

class UAnimSequenceBase;

/**
 * PlayerのAnimation Blueprint（ABP_Player）の親クラスです。
 * Gameplayの正本（装備中のガジェット・使用中か）を毎フレーム読み、ボアレーダーと剣の右腕レイヤーの重みと再生位置を
 * AnimGraphへ渡します。使用の開始・終了、探知、Cooldown、入力はここでは決めず、Notify・Montageの終了も使いません。
 * 使うアニメーションと時間の調整値は ABP_Player の Class Defaults で編集します。
 */
UCLASS()
class REBOARGETCH_API UBoarPlayerAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	/** 装備中の握り（hand_r と指だけを使う静止姿勢）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Animation")
	TObjectPtr<UAnimSequenceBase> RadarGripAnimation;

	/**
	 * 空中でレーダーを体の右前・腰の高さで持つ右腕（clavicle_r 以下の静止姿勢）。
	 * 地上の右腕は AnimGraph の BlendSpace（BS_Player_Locomotion_RadarArm。止まれば腰の横で提げ、歩き・走りでは足と同じ周期で振る）が作ります。
	 * 未設定なら空中は空中アニメーションの腕のまま（握りだけ）です。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Animation")
	TObjectPtr<UAnimSequenceBase> RadarCarryMoveAnimation;

	/** 腰の横から胸の前へ持ち上げる動き。長さ÷RadarRaisePlayRate が構えにかかる時間です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Animation")
	TObjectPtr<UAnimSequenceBase> RadarRaiseAnimation;

	/** 胸の前で保持するループ。先頭フレームは RadarRaiseAnimation の最終フレームと同じ姿勢です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Animation")
	TObjectPtr<UAnimSequenceBase> RadarHoldAnimation;

	/** 胸の前から腰の横へ戻す動き。長さ÷RadarLowerPlayRate が下ろすのにかかる時間です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Animation")
	TObjectPtr<UAnimSequenceBase> RadarLowerAnimation;

	/** Raiseの再生速度の倍率。1で0.18秒（制作時の長さ）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Timing", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float RadarRaisePlayRate = 1.0f;

	/** Lowerの再生速度の倍率。1で0.22秒（制作時の長さ）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Timing", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float RadarLowerPlayRate = 1.0f;

	/**
	 * 右腕レイヤーの重みが1になる腕の高さ（0〜1）。
	 * これより低い間だけ重みを下げ、Raiseの出だし・Lowerの終わりを移動アニメーションの腕へなじませます。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Timing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RadarArmBlendLift = 0.35f;

	/** 地上の右腕と空中の姿勢（CarryMove）の切り替え（RadarCarryMoveAlpha）にかける時間（秒）。踏み切り・着地で腕が飛ばないようにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float RadarCarryBlendSeconds = 0.15f;

	/** 装備・装備解除で握り（と右腕レイヤー全体）の重みを切り替える時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float RadarEquipBlendSeconds = 0.1f;

	/** ボアレーダーを装備しているか（現在のガジェットがボアレーダー）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	bool bRadarEquipped = false;

	/** 握り（hand_r と指）のレイヤーの重み（0〜1）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarGripWeight = 0.0f;

	/** 構えていない間の右腕（地上の BlendSpace・空中の CarryMove）のレイヤーの重み（0〜1）。装備中は1です。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarCarryWeight = 0.0f;

	/** 地上の右腕（0）と空中の CarryMove（1）の混ぜ具合。CarryMove が未設定なら常に0です。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarCarryMoveAlpha = 0.0f;

	/** 右腕（clavicle_r 以下）のレイヤーの重み（0〜1）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarArmWeight = 0.0f;

	/** 胸の前で保持しているか（Holdのループを使う）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	bool bRadarArmHolding = false;

	/** 持ち上げている途中か（falseかつ保持していなければLowerを使う）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	bool bRadarArmRaising = false;

	/** Raiseを評価する時刻（秒、アニメーションの時間軸）。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarRaiseTime = 0.0f;

	/** Lowerを評価する時刻（秒、アニメーションの時間軸）。下ろし終えた後は最終フレームです。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Radar|State")
	float RadarLowerTime = 0.0f;

	/**
	 * 空中で剣を持つ右腕（clavicle_r 以下の静止姿勢）。踏み切り・落下・二段ジャンプ・着地で共通です。
	 * 地上の右腕は AnimGraph の BlendSpace（BS_Player_Locomotion_SwordArm）が作ります。未設定なら空中も地上の腕のままです。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sword|Animation")
	TObjectPtr<UAnimSequenceBase> SwordCarryAirAnimation;

	/** 剣を持つ右腕の、地上と空中の姿勢の切り替えにかける時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float SwordCarryBlendSeconds = 0.15f;

	/** 剣の装備・装備解除で、右腕レイヤーの重みを切り替える時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float SwordEquipBlendSeconds = 0.1f;

	/** 剣を持つ右腕のレイヤーの重み（0〜1）。攻撃中も1のままで、FullBodyのMontageが上から置き換えます。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Sword|State")
	float SwordCarryWeight = 0.0f;

	/** 剣を持つ右腕の、地上（0）と空中（1）の混ぜ具合。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Sword|State")
	float SwordCarryAirAlpha = 0.0f;

private:
	friend class FBoarPlayerAnimInstanceRadarTest;
	friend class FBoarPlayerAnimInstanceSwordTest;

	/**
	 * 装備・使用状態からレイヤーの値を更新します。Characterが無いEditorのプレビューでは両方falseで呼びます。
	 * @param bEquipped     現在のガジェットがボアレーダーか。
	 * @param bInUse        ガジェットを使用中か（ABoarPlayerCharacter::IsGadgetInUse）。
	 * @param bInAir        空中か（ジャンプ・落下中は CarryMove を使う）。
	 * @param DeltaSeconds  経過時間（秒、ゲーム時間）。
	 */
	void UpdateRadarArm(bool bEquipped, bool bInUse, bool bInAir, float DeltaSeconds);

	/**
	 * 装備状態から、剣を持つ右腕のレイヤーの値を更新します。
	 * @param bEquipped     現在のガジェットが剣か。
	 * @param bInAir        空中か。
	 * @param DeltaSeconds  経過時間（秒、ゲーム時間）。
	 */
	void UpdateSwordArm(bool bEquipped, bool bInAir, float DeltaSeconds);

	/** 右腕の進み具合（表示専用）。 */
	FBoarRadarArmState RadarArm;
};
