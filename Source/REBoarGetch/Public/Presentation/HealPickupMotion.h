#pragma once

#include "CoreMinimal.h"
#include "HealPickupMotion.generated.h"

/** 回復アイテムが出現するときの「ポン」と飛び出す動きの調整値です。時間はゲーム時間（秒）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FHealPickupAppearMotion
{
	GENERATED_BODY()

	/** 出現の動きにかける時間（秒）。この後に待機の浮遊へ移ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 0.45f;

	/** 飛び出し始める位置の、待機位置からの深さ（cm）。地面に埋まらないよう、Meshの半分の高さより浅くします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.0", Units = "cm"))
	float StartDepth = 30.0f;

	/** 待機位置より上へ跳ねる高さ（cm、放物線の頂点の上乗せ分）。大きく跳ねさせないよう小さめにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.0", Units = "cm"))
	float BounceHeight = 22.0f;

	/** 飛び出し始めの大きさ（等倍に対する倍率）。前半で等倍へ戻ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StartScale = 0.5f;
};

/** 待機中の回転・浮遊・発光の脈動の調整値です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FHealPickupIdleMotion
{
	GENERATED_BODY()

	/** 鉛直軸周りの回転速度（degree/秒、ゲーム時間）。90で4秒/回転。特別コイン（144）より遅くして目立たせすぎない。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (Units = "deg"))
	float SpinDegreesPerSecond = 90.0f;

	/** 待機位置からの上下の振れ幅（片側、cm）。取得判定の位置は動かしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.0", Units = "cm"))
	float BobAmplitude = 4.0f;

	/** 上下1往復の時間（秒、ゲーム時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.05", Units = "s"))
	float BobPeriod = 2.0f;

	/** 発光の脈動1回の時間（秒、ゲーム時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.05", Units = "s"))
	float GlowPulsePeriod = 1.4f;

	/** 発光の脈動の振れ幅（基準の発光に対する割合、片側）。0.3なら基準の0.7～1.3倍で脈打ちます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GlowPulseAmount = 0.3f;
};

/** 取得時にプレイヤーへ吸い込まれて消える動きの調整値です。時間は取得成立からのゲーム時間（秒）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FHealPickupCollectMotion
{
	GENERATED_BODY()

	/** 吸い込まれて消え切るまでの時間（秒）。長い停止演出にしないよう短くします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 0.16f;

	/** 取得の瞬間の発光の強さ（基準の発光に対する倍率）。吸い込まれながら基準へ戻します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup", meta = (ClampMin = "1.0"))
	float GlowBoost = 2.0f;
};

/** 待機中の位相です。基準位置への加算ではなく、位相から毎回Offsetを求めるため位置がずれません。 */
struct FHealPickupIdleState
{
	/** 現在の回転角（degree、0以上360未満）。 */
	float SpinDegrees = 0.f;
	/** 上下の位相（0以上1未満、1で1往復）。0から始めると出現の終点と浮遊の始点が一致します。 */
	float BobPhase = 0.f;
	/** 発光の脈動の位相（0以上1未満）。 */
	float GlowPhase = 0.f;
};

/** 出現の動きのある時点の見た目です。 */
struct FHealPickupAppearPose
{
	/** 出現の動きが終わったか（Duration以降はtrue）。 */
	bool bFinished = false;
	/** 待機位置からの上下Offset（cm、上が正）。 */
	float Offset = 0.f;
	/** 等倍に対する大きさの倍率。 */
	float Scale = 1.f;
};

/** 吸い込みのある時点の見た目です。 */
struct FHealPickupCollectPose
{
	/** 吸い込みが終わったか（Duration以降はtrue）。 */
	bool bFinished = false;
	/** 取得時の位置から吸い込み先までの進み具合（0～1）。 */
	float Travel = 0.f;
	/** 等倍に対する大きさの倍率。 */
	float Scale = 1.f;
	/** 基準の発光に対する倍率。 */
	float GlowScale = 1.f;
};

/** 回復アイテムの出現・待機・吸い込みの見た目を計算します。World・Actorを使わないので、調整値と時間だけで確かめられます。 */
struct REBOARGETCH_API FHealPickupMotion
{
	/** 出現からElapsed秒の見た目を返します。始点（-StartDepth）から待機位置（0）へ、BounceHeightだけ上へ弧を描きます。 */
	static FHealPickupAppearPose EvaluateAppear(float Elapsed, const FHealPickupAppearMotion& Motion);

	/** DeltaTime秒（ゲーム時間）だけ位相を進めます。角度・位相は範囲内へ折り返すので、長時間置いても精度が落ちません。 */
	static FHealPickupIdleState Advance(const FHealPickupIdleState& State, float DeltaTime, const FHealPickupIdleMotion& Motion);

	/** 位相から待機位置への上下Offset（cm、上が正）を返します。 */
	static float GetBobOffset(const FHealPickupIdleState& State, const FHealPickupIdleMotion& Motion);

	/** 位相から基準の発光に対する倍率（1±GlowPulseAmount）を返します。 */
	static float GetGlowScale(const FHealPickupIdleState& State, const FHealPickupIdleMotion& Motion);

	/** 取得成立からElapsed秒の見た目を返します。最初はゆっくり、最後に一気に吸い込まれます。 */
	static FHealPickupCollectPose EvaluateCollect(float Elapsed, const FHealPickupCollectMotion& Motion);
};
