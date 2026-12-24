#pragma once

#include "CoreMinimal.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/SwordAttackDataAsset.h"
#include "SwordGadget.generated.h"

class UAnimInstance;
struct FAnimMontageInstance;

/**
 * 剣のガジェットです。攻撃の調整値を持ち、所有者のMeshで攻撃Montageを再生します。
 * どの攻撃をいつ出すか、向き・移動・キャンセルは決めません（使用者のCharacterが、再生位置を見て進めます）。
 */
UCLASS(Blueprintable)
class REBOARGETCH_API ASwordGadget : public AGadgetBase
{
	GENERATED_BODY()

public:
	/** 単発・Cooldownなし・使用中の通常移動なしを既定にします。 */
	ASwordGadget();

	/** 装備解除・Level遷移でも、再生中の攻撃Montageを残しません。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 攻撃の調整値です。未設定ならnullptrです。 */
	const USwordAttackDataAsset* GetAttackData() const { return AttackData; }

	/** 指定した攻撃を再生できるか（調整値・Montage・所有者のAnimInstanceがそろっているか）。使用を受理する前に確かめます。 */
	bool CanPlayAttack(ESwordAttack Attack) const;

	/**
	 * 攻撃のMontageを先頭から再生します。再生中の攻撃があれば置き換えます。
	 * @return 再生できたらtrue。falseなら再生中の攻撃は変わりません。
	 */
	bool PlayAttack(ESwordAttack Attack);

	/** 振り始めの位置を越えたら再生速度を切り替えます。攻撃中は毎フレーム呼びます。 */
	void UpdateAttackPlayRate();

	/** 再生中の攻撃Montageを、StopBlendOutTimeかけて止めます。再生していなければ何もしません。 */
	void StopAttack();

	/** 最後に再生した攻撃の、Montageの先頭からの位置（秒）。再生が終わった・他のMontageに置き換わったなら未設定です。 */
	TOptional<float> GetAttackPosition() const;

private:
	/** 攻撃5種類の時間・移動・入力の調整値です。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget|Sword")
	TObjectPtr<USwordAttackDataAsset> AttackData;

	/** 所有者のMeshのAnimInstanceを返します。 */
	UAnimInstance* GetOwnerAnimInstance() const;
	/** PlayAttackで始めたMontageが再生中なら、そのインスタンスを返します。BlendOut中は再生中に含めません。 */
	FAnimMontageInstance* GetAttackInstance() const;

	/** 最後に再生した攻撃です。 */
	ESwordAttack PlayingAttack = ESwordAttack::None;
	/** 最後に再生した攻撃MontageのインスタンスIDです。同じMontageの古い再生と区別します。 */
	int32 AttackMontageInstanceID = INDEX_NONE;
};
