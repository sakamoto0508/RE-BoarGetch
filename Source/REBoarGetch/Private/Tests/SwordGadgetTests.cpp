#include "Animation/AnimSequenceBase.h"
#include "Animation/BoarPlayerAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Gadget/SwordAttackDataAsset.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerAnimInstanceSwordTest, "REBoarGetch.Spec.Sword.AnimInstanceLayers",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerAnimInstanceSwordTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 1.0e-4f;

	// AnimInstanceはSkeletalMeshComponentの中にしか作れない（ClassWithin）。
	USkeletalMeshComponent* MeshOuter = NewObject<USkeletalMeshComponent>();
	UBoarPlayerAnimInstance* Anim = NewObject<UBoarPlayerAnimInstance>(MeshOuter);
	Anim->SwordCarryAirAnimation = LoadObject<UAnimSequenceBase>(nullptr,
		TEXT("/Game/REBoarGetch/Animation/Player/Sword/A_Player_Sword_Carry_Air.A_Player_Sword_Carry_Air"));
	if (!TestNotNull(TEXT("空中の腕のアニメーションを読み込める"), Anim->SwordCarryAirAnimation.Get()))
		return false;

	Anim->UpdateSwordArm(true, false, 1.f);
	TestEqual(TEXT("装備中は右腕を差し替える"), Anim->SwordCarryWeight, 1.f, Tolerance);
	TestEqual(TEXT("地上はBlendSpaceの腕"), Anim->SwordCarryAirAlpha, 0.f, Tolerance);

	Anim->UpdateSwordArm(true, true, Anim->SwordCarryBlendSeconds * 0.5f);
	TestEqual(TEXT("踏み切りは途中の時間で半分混ざる"), Anim->SwordCarryAirAlpha, 0.5f, 1.0e-3f);
	Anim->UpdateSwordArm(true, true, 1.f);
	TestEqual(TEXT("空中は空中の姿勢"), Anim->SwordCarryAirAlpha, 1.f, Tolerance);

	Anim->SwordCarryAirAnimation = nullptr;
	Anim->UpdateSwordArm(true, true, 1.f);
	TestEqual(TEXT("空中の姿勢が無ければ地上の腕のまま"), Anim->SwordCarryAirAlpha, 0.f, Tolerance);

	Anim->UpdateSwordArm(false, false, 1.f);
	TestEqual(TEXT("装備解除後は重み0"), Anim->SwordCarryWeight, 0.f, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordAttackDataTest, "REBoarGetch.Spec.Sword.AttackData",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSwordAttackDataTest::RunTest(const FString& Parameters)
{
	const USwordAttackDataAsset* Data = LoadObject<USwordAttackDataAsset>(nullptr,
		TEXT("/Game/REBoarGetch/DataAssets/Gadget/DA_Sword_Attacks.DA_Sword_Attacks"));
	if (!TestNotNull(TEXT("調整値を読み込める"), Data))
		return false;

	TestNull(TEXT("Noneの調整値は無い"), Data->Find(ESwordAttack::None));
	for (const ESwordAttack Attack : {ESwordAttack::Attack1, ESwordAttack::Attack2, ESwordAttack::Attack3, ESwordAttack::Dash, ESwordAttack::Air})
	{
		const FString Name = UEnum::GetValueAsString(Attack);
		const FSwordAttackSettings* Settings = Data->Find(Attack);
		if (!TestNotNull(*(Name + TEXT(" の調整値がある")), Settings))
			continue;
		TestNotNull(*(Name + TEXT(" のMontageがある")), Settings->Montage.Get());
		TestTrue(*(Name + TEXT(" は 振り始め < つなぎ・キャンセル <= 終わり")), Settings->StartupTime < Settings->ChainTime
			&& Settings->StartupTime < Settings->CancelTime && Settings->ChainTime <= Settings->EndTime && Settings->CancelTime <= Settings->EndTime);
	}
	return true;
}

#endif
