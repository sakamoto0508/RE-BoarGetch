#include "Animation/BoarPlayerAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "Gadget/BoarRadarGadget.h"
#include "Gadget/GadgetComponent.h"
#include "Gadget/SwordGadget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BoarPlayerCharacter.h"

void UBoarPlayerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	RadarArm.Reset();
	RadarGripWeight = 0.0f;
	RadarArmWeight = 0.0f;
	RadarCarryWeight = 0.0f;
	RadarCarryMoveAlpha = 0.0f;
	SwordCarryWeight = 0.0f;
	SwordCarryAirAlpha = 0.0f;
}

void UBoarPlayerAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const ABoarPlayerCharacter* Character = Cast<ABoarPlayerCharacter>(TryGetPawnOwner());
	const UGadgetComponent* Gadgets = Character ? Character->GetGadgetComponent() : nullptr;
	const AGadgetBase* Gadget = Gadgets ? Gadgets->GetCurrentGadget() : nullptr;
	const bool bEquipped = Gadget && Gadget->IsA<ABoarRadarGadget>();
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const bool bInAir = Movement && Movement->IsFalling();
	UpdateRadarArm(bEquipped, bEquipped && Character->IsGadgetInUse(), bInAir, DeltaSeconds);
	UpdateSwordArm(Gadget && Gadget->IsA<ASwordGadget>(), bInAir, DeltaSeconds);
}

void UBoarPlayerAnimInstance::UpdateSwordArm(bool bEquipped, bool bInAir, float DeltaSeconds)
{
	const auto StepToward = [Delta = FMath::Max(0.0f, DeltaSeconds)](float Current, float Target, float Seconds)
	{
		return Seconds > UE_KINDA_SMALL_NUMBER ? FMath::FInterpConstantTo(Current, Target, Delta, 1.0f / Seconds) : Target;
	};

	// 剣の握りは右腕の姿勢に含まれるため、レーダーのような握りだけのレイヤーは持たない。
	SwordCarryWeight = StepToward(SwordCarryWeight, bEquipped ? 1.0f : 0.0f, SwordEquipBlendSeconds);
	SwordCarryAirAlpha = StepToward(SwordCarryAirAlpha, bInAir && SwordCarryAirAnimation ? 1.0f : 0.0f, SwordCarryBlendSeconds);
}

void UBoarPlayerAnimInstance::UpdateRadarArm(bool bEquipped, bool bInUse, bool bInAir, float DeltaSeconds)
{
	bRadarEquipped = bEquipped;

	const float RaiseLength = RadarRaiseAnimation ? RadarRaiseAnimation->GetPlayLength() : 0.0f;
	const float LowerLength = RadarLowerAnimation ? RadarLowerAnimation->GetPlayLength() : 0.0f;
	// アニメーションが欠けている間は腕のレイヤーを出さない（参照姿勢が混ざるのを防ぐ）。使用状態には影響しない。
	const bool bArmAnimationsReady = RaiseLength > 0.0f && LowerLength > 0.0f && RadarHoldAnimation != nullptr;

	RadarArm.Update(bInUse, DeltaSeconds, RaiseLength / FMath::Max(RadarRaisePlayRate, 0.1f),
		LowerLength / FMath::Max(RadarLowerPlayRate, 0.1f));

	// 装備解除（スロット切替など）ではレーダーのMeshがすぐ消えるので、腕の段階に関わらずレイヤー全体を短く消す。
	const float EquipTarget = bEquipped && RadarGripAnimation ? 1.0f : 0.0f;
	RadarGripWeight = RadarEquipBlendSeconds > UE_KINDA_SMALL_NUMBER
		? FMath::FInterpConstantTo(RadarGripWeight, EquipTarget, FMath::Max(0.0f, DeltaSeconds), 1.0f / RadarEquipBlendSeconds)
		: EquipTarget;

	const EBoarRadarArmPhase Phase = RadarArm.GetPhase();
	bRadarArmHolding = Phase == EBoarRadarArmPhase::Holding;
	bRadarArmRaising = Phase == EBoarRadarArmPhase::Raising;
	RadarRaiseTime = bRadarArmRaising ? RadarArm.GetPhaseProgress() * RaiseLength : RaiseLength;
	RadarLowerTime = Phase == EBoarRadarArmPhase::Lowering ? RadarArm.GetPhaseProgress() * LowerLength : LowerLength;

	const float LiftWeight = FBoarRadarArmState::LiftToLayerWeight(RadarArm.GetLift(), RadarArmBlendLift);
	RadarArmWeight = bArmAnimationsReady ? LiftWeight * RadarGripWeight : 0.0f;

	// 地上の右腕は AnimGraph の BlendSpace が作る（止まれば腰の横で提げ、歩き・走りでは足と同じ周期で振る。同期グループで足とそろえる）。
	// 網を持った移動アニメーションの腕は手を胸の前に置くので、レーダー装備中は使わない。空中は CarryMove で体の右前に持つ。
	// 構えている間は右腕レイヤーが上に重なるので、この重みはそのままでよい（Lower の最後が止まったときの姿勢と同じ）。
	const float BlendStep = FMath::Max(0.0f, DeltaSeconds);
	const float MoveTarget = bInAir && RadarCarryMoveAnimation ? 1.0f : 0.0f;
	RadarCarryMoveAlpha = RadarCarryBlendSeconds > UE_KINDA_SMALL_NUMBER
		? FMath::FInterpConstantTo(RadarCarryMoveAlpha, MoveTarget, BlendStep, 1.0f / RadarCarryBlendSeconds)
		: MoveTarget;
	RadarCarryWeight = bEquipped ? 1.0f : 0.0f;
	// 装備解除ではレーダーの Mesh がすぐ消えるので、握りより遅く残らないよう握りの重みで頭打ちにする。
	RadarCarryWeight = FMath::Min(RadarCarryWeight, RadarGripWeight);
}
