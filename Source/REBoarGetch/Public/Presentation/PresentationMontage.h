#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class UAnimSequenceBase;
class USkeletalMeshComponent;

/**
 * 結果演出（StageClearの勝利・GameOverのダウン）がプレイヤーのMontageを再生するときの共通処理です。
 * MontageのSlotが現在のAnimGraph経路に無いと見た目に反映されないため、そのときは同じアニメをSingle Nodeで再生し直します。
 * いつ確かめるか・止めるかは各Directorが決め、ここはSlotとアニメの取り出し・切り替え・後片付けだけを行います。
 */
struct REBOARGETCH_API FPresentationMontage
{
	/** Montageが見た目に反映されているかを確かめるまで待つフレーム数（Slotの重みは1フレーム遅れて入る）。 */
	static constexpr int32 SlotCheckFrame = 2;

	/** Montageの最初のSlot名です（Slotが無ければNAME_None）。 */
	static FName GetSlotName(const UAnimMontage& Montage);

	/** Single Nodeで再生するアニメです。指定があればそれを、無ければMontageの最初のSegmentのアニメを使います。 */
	static UAnimSequenceBase* GetFallbackSequence(const UAnimMontage& Montage, UAnimSequenceBase* Preferred);

	/**
	 * MontageのSlotがAnimGraphで有効でなければ、同じ位置からSingle Nodeで再生し直します。
	 * @return 切り替えたときは再生したアニメ。切り替えなかったときはnullptr。
	 */
	static UAnimSequenceBase* SwitchToSingleNodeIfSlotInactive(USkeletalMeshComponent& Mesh, UAnimMontage& Montage,
		UAnimSequenceBase* Preferred, float PlayRate);

	/** 演出終了時の後片付けです。Single NodeならAnimBPへ戻し、Montageを再生していたら止めます。 */
	static void Stop(USkeletalMeshComponent& Mesh, UAnimMontage* Montage, bool bSingleNode, bool bMontageStarted, float BlendOutTime);
};
