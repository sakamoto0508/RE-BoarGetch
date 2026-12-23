#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/BoarPlayerAnimInstance.h"
#include "Animation/BoarRadarArmState.h"
#include "Components/SkeletalMeshComponent.h"

// FBoarRadarArmState はWorldもActorも使わないため、「構えたいか」と経過時間を渡して段階と腕の高さだけを確かめる。
// 時間は Raise 0.18秒・Lower 0.22秒（制作したアニメーションの長さ）で計算する。

namespace BoarRadarArmStateTests
{
	constexpr float Tolerance = 1.0e-4f;
	constexpr float RaiseSeconds = 0.18f;
	constexpr float LowerSeconds = 0.22f;
}

// 押してから Raise の長さで Holding になり、離してから Lower の長さで Lowered に戻る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarArmStateCycleTest, "REBoarGetch.Spec.BoarRadarArm.RaiseHoldLower",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarArmStateCycleTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarArmStateTests;

	FBoarRadarArmState Arm;
	TestTrue(TEXT("初期は下ろしている"), Arm.GetPhase() == EBoarRadarArmPhase::Lowered);
	TestEqual(TEXT("初期の高さは0"), Arm.GetLift(), 0.f, Tolerance);

	Arm.Update(true, 0.09f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("押した直後は持ち上げ中"), Arm.GetPhase() == EBoarRadarArmPhase::Raising);
	TestEqual(TEXT("Raiseの半分で高さ0.5"), Arm.GetLift(), 0.5f, Tolerance);

	Arm.Update(true, 0.09f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Raiseの長さで保持へ"), Arm.GetPhase() == EBoarRadarArmPhase::Holding);
	TestEqual(TEXT("保持中の高さは1"), Arm.GetLift(), 1.f, Tolerance);

	Arm.Update(true, 5.f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("押し続ける間は保持のまま"), Arm.GetPhase() == EBoarRadarArmPhase::Holding);

	Arm.Update(false, 0.11f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("離すと下ろし中"), Arm.GetPhase() == EBoarRadarArmPhase::Lowering);
	TestEqual(TEXT("Lowerの半分で高さ0.5"), Arm.GetLift(), 0.5f, Tolerance);

	Arm.Update(false, 0.11f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Lowerの長さで下ろし終える"), Arm.GetPhase() == EBoarRadarArmPhase::Lowered);
	TestEqual(TEXT("下ろし終えた高さは0"), Arm.GetLift(), 0.f, Tolerance);
	return true;
}

// Raise・Lower の途中で入力が変わっても、腕の高さは途切れずに逆へ進む。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarArmStateReverseTest, "REBoarGetch.Spec.BoarRadarArm.ReverseKeepsLift",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarArmStateReverseTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarArmStateTests;

	FBoarRadarArmState Arm;
	Arm.Update(true, 0.126f, RaiseSeconds, LowerSeconds);
	const float LiftAtRelease = Arm.GetLift();
	TestEqual(TEXT("Raiseの70%地点"), LiftAtRelease, 0.7f, Tolerance);

	Arm.Update(false, 0.f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Raise中に離すと下ろし中"), Arm.GetPhase() == EBoarRadarArmPhase::Lowering);
	TestEqual(TEXT("向きを変えても高さは同じ"), Arm.GetLift(), LiftAtRelease, Tolerance);

	Arm.Update(false, 0.022f, RaiseSeconds, LowerSeconds);
	TestEqual(TEXT("そこからLowerの速さで下がる"), Arm.GetLift(), 0.6f, Tolerance);

	Arm.Update(true, 0.f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("Lower中に押すと持ち上げ中"), Arm.GetPhase() == EBoarRadarArmPhase::Raising);
	TestEqual(TEXT("再入力でも高さは同じ"), Arm.GetLift(), 0.6f, Tolerance);

	Arm.Update(true, 0.072f, RaiseSeconds, LowerSeconds);
	TestTrue(TEXT("残りの高さぶんで保持へ"), Arm.GetPhase() == EBoarRadarArmPhase::Holding);
	return true;
}

// 時間が0以下なら即座に切り替わり、Reset で下ろした状態へ戻る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarArmStateInstantTest, "REBoarGetch.Spec.BoarRadarArm.InstantAndReset",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarArmStateInstantTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarArmStateTests;

	FBoarRadarArmState Arm;
	Arm.Update(true, 0.f, 0.f, 0.f);
	TestTrue(TEXT("Raiseの時間が0なら即保持"), Arm.GetPhase() == EBoarRadarArmPhase::Holding);
	Arm.Update(false, 0.f, 0.f, 0.f);
	TestTrue(TEXT("Lowerの時間が0なら即下ろす"), Arm.GetPhase() == EBoarRadarArmPhase::Lowered);

	Arm.Update(true, -1.f, RaiseSeconds, LowerSeconds);
	TestEqual(TEXT("負の経過時間では進まない"), Arm.GetLift(), 0.f, Tolerance);

	Arm.Update(true, 0.18f, RaiseSeconds, LowerSeconds);
	Arm.Reset();
	TestTrue(TEXT("Resetで下ろした状態"), Arm.GetPhase() == EBoarRadarArmPhase::Lowered);
	TestEqual(TEXT("Resetで高さ0"), Arm.GetLift(), 0.f, Tolerance);
	return true;
}

// 腕レイヤーの重みは、下ろした付近だけ滑らかに下がる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarArmLayerWeightTest, "REBoarGetch.Spec.BoarRadarArm.LayerWeight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarArmLayerWeightTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarArmStateTests;

	TestEqual(TEXT("高さ0で重み0"), FBoarRadarArmState::LiftToLayerWeight(0.f, 0.35f), 0.f, Tolerance);
	TestEqual(TEXT("境目の高さで重み1"), FBoarRadarArmState::LiftToLayerWeight(0.35f, 0.35f), 1.f, Tolerance);
	TestEqual(TEXT("境目より上は重み1"), FBoarRadarArmState::LiftToLayerWeight(0.8f, 0.35f), 1.f, Tolerance);
	TestEqual(TEXT("境目の半分でSmoothStepの0.5"), FBoarRadarArmState::LiftToLayerWeight(0.175f, 0.35f), 0.5f, Tolerance);
	TestEqual(TEXT("境目0なら少しでも上がれば1"), FBoarRadarArmState::LiftToLayerWeight(0.01f, 0.f), 1.f, Tolerance);
	TestEqual(TEXT("境目0でも高さ0なら0"), FBoarRadarArmState::LiftToLayerWeight(0.f, 0.f), 0.f, Tolerance);
	return true;
}

namespace BoarRadarArmStateTests
{
	/** 制作したレーダーのアニメーション（取り込み先）を読み込みます。 */
	UAnimSequenceBase* LoadRadarAnimation(const TCHAR* Name)
	{
		return LoadObject<UAnimSequenceBase>(nullptr,
			*FString::Printf(TEXT("/Game/REBoarGetch/Animation/Player/Radar/%s.%s"), Name, Name));
	}
}

// AnimInstance は装備・使用状態と移動からレイヤーの値を作る（装備解除では腕の段階に関わらず全体が消える）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerAnimInstanceRadarTest, "REBoarGetch.Spec.BoarRadarArm.AnimInstanceLayers",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerAnimInstanceRadarTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarArmStateTests;

	// AnimInstanceはSkeletalMeshComponentの中にしか作れない（ClassWithin）。Outerを省くとUObjectのensureで失敗する。
	USkeletalMeshComponent* MeshOuter = NewObject<USkeletalMeshComponent>();
	UBoarPlayerAnimInstance* Anim = NewObject<UBoarPlayerAnimInstance>(MeshOuter);
	Anim->RadarGripAnimation = LoadRadarAnimation(TEXT("A_Player_Radar_Grip"));
	Anim->RadarRaiseAnimation = LoadRadarAnimation(TEXT("A_Player_Radar_Raise"));
	Anim->RadarHoldAnimation = LoadRadarAnimation(TEXT("A_Player_Radar_HoldLoop"));
	Anim->RadarLowerAnimation = LoadRadarAnimation(TEXT("A_Player_Radar_Lower"));
	Anim->RadarCarryMoveAnimation = LoadRadarAnimation(TEXT("A_Player_Radar_CarryMove"));
	if (!TestTrue(TEXT("レーダーのアニメーションを読み込める"), Anim->RadarGripAnimation && Anim->RadarRaiseAnimation
		&& Anim->RadarHoldAnimation && Anim->RadarLowerAnimation && Anim->RadarCarryMoveAnimation))
	{
		return false;
	}
	const float RaiseLength = Anim->RadarRaiseAnimation->GetPlayLength();

	Anim->UpdateRadarArm(true, false, false, 1.f);
	TestEqual(TEXT("装備すると握りの重み1"), Anim->RadarGripWeight, 1.f, Tolerance);
	TestEqual(TEXT("使っていなければ腕の重み0"), Anim->RadarArmWeight, 0.f, Tolerance);
	TestEqual(TEXT("装備中は右腕を差し替える（網を持つ腕のままだと胸に入る）"), Anim->RadarCarryWeight, 1.f, Tolerance);
	TestEqual(TEXT("地上は BlendSpace の腕（止まれば提げ、歩き・走りは振る）"), Anim->RadarCarryMoveAlpha, 0.f, Tolerance);

	Anim->UpdateRadarArm(true, false, true, 1.f);
	TestEqual(TEXT("空中は CarryMove の姿勢"), Anim->RadarCarryMoveAlpha, 1.f, Tolerance);
	Anim->UpdateRadarArm(true, false, false, 0.05f);
	TestTrue(TEXT("着地後は少しずつ地上の腕へ戻る"), Anim->RadarCarryMoveAlpha > 0.f && Anim->RadarCarryMoveAlpha < 1.f);
	Anim->UpdateRadarArm(true, false, false, 1.f);

	// CarryMove が無ければ、空中も地上と同じ BlendSpace の腕のまま
	Anim->RadarCarryMoveAnimation = nullptr;
	Anim->UpdateRadarArm(true, false, true, 1.f);
	TestEqual(TEXT("CarryMove が無ければ空中も地上の腕"), Anim->RadarCarryMoveAlpha, 0.f, Tolerance);
	Anim->UpdateRadarArm(true, false, false, 1.f);

	Anim->UpdateRadarArm(true, true, false, RaiseLength * 0.5f);
	TestTrue(TEXT("使い始めはRaiseを評価"), Anim->bRadarArmRaising && !Anim->bRadarArmHolding);
	TestEqual(TEXT("Raiseの時刻は進み具合どおり"), Anim->RadarRaiseTime, RaiseLength * 0.5f, 1.0e-3f);
	TestEqual(TEXT("高さ0.5では腕の重み1"), Anim->RadarArmWeight, 1.f, Tolerance);

	Anim->UpdateRadarArm(true, true, false, RaiseLength);
	TestTrue(TEXT("Raise後は保持"), Anim->bRadarArmHolding);

	Anim->UpdateRadarArm(false, false, false, 0.05f);
	TestTrue(TEXT("装備解除で握りの重みが下がり始める"), Anim->RadarGripWeight < 1.f);
	TestTrue(TEXT("腕の重みは握りの重みを超えない"), Anim->RadarArmWeight <= Anim->RadarGripWeight + Tolerance);
	Anim->UpdateRadarArm(false, false, false, 1.f);
	TestEqual(TEXT("装備解除後は握りの重み0"), Anim->RadarGripWeight, 0.f, Tolerance);
	TestEqual(TEXT("装備解除後は腕の重み0"), Anim->RadarArmWeight, 0.f, Tolerance);
	TestEqual(TEXT("装備解除後は提げる姿勢の重み0"), Anim->RadarCarryWeight, 0.f, Tolerance);
	return true;
}

#endif
