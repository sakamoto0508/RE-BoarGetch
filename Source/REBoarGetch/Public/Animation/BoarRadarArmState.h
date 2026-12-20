#pragma once

#include "CoreMinimal.h"

/** ボアレーダーを構える右腕の段階です。 */
enum class EBoarRadarArmPhase : uint8
{
	/** 下ろしている（装備中の持ち方。腕は移動アニメーションのまま）。 */
	Lowered,
	/** 腰の横から胸の前へ持ち上げている。 */
	Raising,
	/** 胸の前で保持している。 */
	Holding,
	/** 胸の前から腰の横へ戻している。 */
	Lowering
};

/**
 * ボアレーダーを構える右腕の見た目の進み具合（Raise → Hold → Lower）を、毎フレームの「構えたいか」から進める状態機械です。
 * 入力はGameplay側の使用状態（ABoarPlayerCharacter::IsGadgetInUse）で、探知の開始・終了やCooldownは決めません。
 * Raise・Lowerの途中で入力が変わったときは、腕の高さ（GetLift）が途切れないよう反対側の進み具合へ写して向きを変えます。
 * 値として所有する表示専用の状態で、Timer・Delegateは持ちません。
 */
struct REBOARGETCH_API FBoarRadarArmState
{
	/**
	 * 1フレーム進めます。
	 * @param bWantRaised   構えていたいか（使用中ならtrue）。
	 * @param DeltaSeconds  経過時間（秒、ゲーム時間）。0以下なら段階の切替だけ行います。
	 * @param RaiseSeconds  下ろした姿勢から構え終わるまでの時間（秒）。0以下は即時。
	 * @param LowerSeconds  構えた姿勢から下ろし終わるまでの時間（秒）。0以下は即時。
	 */
	void Update(bool bWantRaised, float DeltaSeconds, float RaiseSeconds, float LowerSeconds);

	/** 下ろした状態へ即座に戻します（Animation Instanceの初期化用）。 */
	void Reset();

	/** 現在の段階です。 */
	EBoarRadarArmPhase GetPhase() const { return Phase; }

	/** Raising・Loweringでの進み具合（0〜1）。Loweredは0、Holdingは1です。 */
	float GetPhaseProgress() const { return Progress; }

	/** 腕の高さ（0＝下ろした、1＝構えた）。Raisingは進み具合、Loweringは1から進み具合を引いた値です。 */
	float GetLift() const;

	/**
	 * 腕の高さを上半身レイヤーの重み（0〜1）へ変えます。
	 * 下ろした姿勢の付近（高さ BlendLift 未満）だけ重みを滑らかに下げ、移動アニメーションの腕へつなぎます。
	 * @param BlendLift 重みが1になる高さ（0〜1）。0以下なら高さが0より大きければ常に1です。
	 */
	static float LiftToLayerWeight(float Lift, float BlendLift);

private:
	/** 現在の段階。 */
	EBoarRadarArmPhase Phase = EBoarRadarArmPhase::Lowered;
	/** Raising・Loweringの進み具合（0〜1）。 */
	float Progress = 0.0f;
};
