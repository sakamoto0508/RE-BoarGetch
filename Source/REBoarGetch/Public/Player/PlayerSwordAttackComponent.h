#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gadget/SwordComboState.h"
#include "PlayerSwordAttackComponent.generated.h"

class ABoarPlayerCharacter;
class ASwordGadget;
class UCharacterMovementComponent;

/**
 * 剣の攻撃の実行（連撃の進行・攻撃の向き・前進と減速・空中攻撃の使用権）を担当するComponentです。
 * - 使用開始の可否・ガジェットの使用状態・行動状態はCharacterが決めます。終わりはTickAttackの戻り値で返し、Characterの終了処理がEndを呼びます。
 * - Montageの再生は剣（ASwordGadget）、連撃の判定はFSwordComboStateが行います。調整値はDA_Sword_Attacksにあり、このComponentは持ちません。
 * - 自分ではTickせず、CharacterのTickからTickAttackを呼びます（移動の計算より前に、このフレームの速度を決めるため）。
 */
UCLASS(ClassGroup=(Gameplay))
class REBOARGETCH_API UPlayerSwordAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerSwordAttackComponent();

	/** 装備中の剣で、今攻撃を始められるか。副作用はありません（空中攻撃の使用済み・Montage欠落ならfalse）。 */
	bool CanStart() const;

	/** 最初の攻撃を始めます。始められなければfalseで、状態は変わりません。 */
	bool Begin();

	/** 攻撃中に押された攻撃入力を、先行入力として覚えます。 */
	void PressAttack();

	/**
	 * 毎フレーム呼びます。攻撃中は連撃・再生速度・移動を進め、攻撃していない間は着地後の受付と構え戻りを扱います。
	 * @return 攻撃が終わり、Characterがガジェットの使用を終えるべきならtrueです。
	 */
	bool TickAttack(float DeltaSeconds);

	/** 攻撃を終えます。攻撃していなければ何もしません。bStopMontageがfalseなら、構えへ戻る残りの動きは続けます。 */
	void End(bool bStopMontage);

	/** 攻撃中かを返します。構えへ戻る動きだけが残っている間は含みません。 */
	bool IsAttacking() const { return Combo.IsAttacking(); }

	/** 今の攻撃を、ダッシュ・ジャンプ・ガジェット切替で打ち切れるかを返します。 */
	bool CanCancel() const;

	/** 空中攻撃で空中にいる間だけ、通常の空中移動の入力を受け付けます。 */
	bool AllowsMoveInput() const;

	/** 攻撃中の移動入力（World方向）を覚えます。次の段の向きに使います。 */
	void SetMoveInput(const FVector& WorldDirection) { MoveInput = WorldDirection; }

	/** 着地で空中攻撃の使用権を戻し、使った後なら2段目の受付を始めます。 */
	void HandleLanded();

	/** 2段ジャンプの成立で、空中攻撃の使用権を戻します。 */
	void HandleDoubleJumped() { bAirAttackUsed = false; }

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 再生位置までに前へ進んだ距離（cm）です。進み始めが速く、終わりに向けて緩やかに止まります。 */
	static float CalcMoveDistance(const FSwordAttackSettings& Settings, float Position);

	/** ダッシュ攻撃の、再生位置での速さ（cm/s）です。KeepTimeまで保ち、EndTimeで0になるよう減速します。 */
	static float CalcDashSpeed(float StartSpeed, float Position, float KeepTime, float EndTime);

private:
	/** 今の状況で最初に出す攻撃です。出せないならNoneです。 */
	ESwordAttack ChooseFirstAttack(const ASwordGadget& Gadget) const;
	/** 攻撃を再生し、向きと移動をその攻撃用に決め直します。 */
	bool StartAttack(ESwordAttack Attack);
	/** 今の攻撃の調整値です。無ければnullptrです。 */
	const FSwordAttackSettings* GetCurrentSettings() const;
	/** 攻撃の向き（水平）です。移動入力があればその方向、無ければカメラの正面です。 */
	FVector ResolveAttackDirection(const FVector& Input) const;

	/** 地上の攻撃の、このフレームの前進・減速を決めます。 */
	void UpdateGroundMotion(const FSwordAttackSettings& Settings, float Position, float DeltaSeconds);
	/** 攻撃の向きへ指定した速さで動かします。最初の呼び出しで通常の移動計算を上書きし始めます。 */
	void SetGroundSpeed(float Speed);
	/** 移動の上書きをやめ、通常の移動計算へ戻します。 */
	void StopGroundMotion();

	ABoarPlayerCharacter* GetPlayer() const;
	UCharacterMovementComponent* GetMovement() const;
	bool IsFalling() const;
	/** 装備中の剣です。剣以外ならnullptrです。 */
	ASwordGadget* GetEquippedSword() const;

	/** 連撃の進行です。 */
	FSwordComboState Combo;
	/** 今の攻撃を再生している剣です。攻撃後も、構えへ戻る動きを止めるために覚えておきます。 */
	TWeakObjectPtr<ASwordGadget> Sword;
	/** 今の攻撃の向き（水平の単位ベクトル）です。攻撃中は変わりません。 */
	FVector AttackDirection = FVector::ForwardVector;
	/** このフレームの移動入力（World方向）です。TickAttackで使い終えたら消します。 */
	FVector MoveInput = FVector::ZeroVector;
	/** ダッシュ攻撃を出したときの水平の速さ（cm/s）です。 */
	float DashStartSpeed = 0.0f;
	/** 今の攻撃で、これまでに進めた距離（cm）です。 */
	float MovedDistance = 0.0f;
	/** この滞空で空中攻撃を使ったかです。着地か2段ジャンプで戻ります。 */
	bool bAirAttackUsed = false;
	/** 移動を上書きしているRoot Motion Sourceの番号です。0なら上書きしていません。 */
	uint16 GroundMotionID = 0;
};
