#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SwordAttackDataAsset.generated.h"

class UAnimMontage;

/** 剣の攻撃の種類です。Noneは攻撃していない状態です。 */
UENUM(BlueprintType)
enum class ESwordAttack : uint8
{
	/** 攻撃していません。 */
	None,
	/** 通常攻撃の1段目です。 */
	Attack1,
	/** 通常攻撃の2段目です。 */
	Attack2,
	/** 通常攻撃の3段目です。 */
	Attack3,
	/** ダッシュ中に出す攻撃です。 */
	Dash,
	/** 空中で出す攻撃です。 */
	Air
};

/**
 * 剣の攻撃1種類分の調整値です。
 * 「位置」はMontageの先頭からの秒数（再生速度1のときの時刻）です。再生速度を変えると、すべての位置が同じ割合で早く・遅くなります。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FSwordAttackSettings
{
	GENERATED_BODY()

	/** 再生するMontage（Slot FullBody）。未設定ならこの攻撃は出せません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword")
	TObjectPtr<UAnimMontage> Montage;

	/** 振り始める位置（発生）。ここまではStartupPlayRate、ここからはPlayRateで再生します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float StartupTime = 0.1f;

	/** 構えから振り始めまでの再生速度の倍率。大きいほど発生が早くなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float StartupPlayRate = 1.0f;

	/** 振り始めてから最後までの再生速度の倍率。大きいほど振りと硬直が短くなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float PlayRate = 1.0f;

	/** 次の段へつなげる位置。先行入力があれば、ここで次の攻撃へ移ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float ChainTime = 0.3f;

	/** ダッシュ・ジャンプ・ガジェット切替でキャンセルできるようになる位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float CancelTime = 0.3f;

	/** 攻撃が終わり、通常の移動へ戻れる位置（全体の長さ）。Montageの残りは構えへ戻る動きです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float EndTime = 0.5f;

	/** 前の姿勢からこの攻撃へ混ぜる時間。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float BlendInTime = 0.06f;

	/** 地上で前へ進む距離。0なら進みません。ダッシュ攻撃と空中攻撃では使いません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Movement", meta = (ClampMin = "0.0", Units = "cm"))
	float MoveDistance = 0.0f;

	/** 前へ進み始める位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Movement", meta = (ClampMin = "0.0", Units = "s"))
	float MoveStartTime = 0.0f;

	/** 前へ進み終える位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Movement", meta = (ClampMin = "0.0", Units = "s"))
	float MoveEndTime = 0.0f;
};

/** 剣の攻撃5種類の時間・移動・入力の調整値です。PIE中に変えると、次に出す攻撃から反映されます。 */
UCLASS(BlueprintType)
class REBOARGETCH_API USwordAttackDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 攻撃の種類に対応する調整値を返します。Noneならnullptrです。 */
	const FSwordAttackSettings* Find(ESwordAttack Attack) const;

	/** 通常攻撃の1段目です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Attacks")
	FSwordAttackSettings Attack1;

	/** 通常攻撃の2段目です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Attacks")
	FSwordAttackSettings Attack2;

	/** 通常攻撃の3段目です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Attacks")
	FSwordAttackSettings Attack3;

	/** ダッシュ攻撃です。次は通常攻撃の2段目へつながります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Attacks")
	FSwordAttackSettings Dash;

	/** 空中攻撃です。着地後の短い間だけ、通常攻撃の2段目へつながります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Attacks")
	FSwordAttackSettings Air;

	/** 早めに押した攻撃入力を覚えておく時間（ゲーム時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Input", meta = (ClampMin = "0.0", Units = "s"))
	float InputBufferSeconds = 0.15f;

	/** 空中攻撃の着地から、通常攻撃の2段目を受け付ける時間（ゲーム時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Input", meta = (ClampMin = "0.0", Units = "s"))
	float AirLandingChainSeconds = 0.35f;

	/** ダッシュ中でも、水平の速さがこれ未満なら通常攻撃の1段目を出します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Dash", meta = (ClampMin = "0.0", Units = "cm/s"))
	float DashAttackMinSpeed = 550.0f;

	/** ダッシュ攻撃で、出したときの速さを保つ終わりの位置（Montageの先頭からの秒数）。ここから攻撃の終わりへ向けて減速します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Dash", meta = (ClampMin = "0.0", Units = "s"))
	float DashKeepSpeedTime = 0.16f;

	/** 移動入力や中断で攻撃のMontageを途中で止めるとき、移動の姿勢へ戻す時間。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Animation", meta = (ClampMin = "0.0", Units = "s"))
	float StopBlendOutTime = 0.12f;
};
