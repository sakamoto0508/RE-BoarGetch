#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Stage/GadgetCollectionPod.h"

namespace
{
	// RotatingMovementComponent（ワールド空間回転）が1ステップで行う移動を再現し、回転後の展示物中心を返す。
	FVector SpinCenter(const FTransform& Frame, const FVector& Pivot, const FVector& Center, float YawDegrees)
	{
		const FQuat OldRotation = Frame.GetRotation();
		const FQuat NewRotation = FRotator(0.f, YawDegrees, 0.f).Quaternion() * OldRotation;
		const FVector NewLocation = Frame.GetLocation() + OldRotation.RotateVector(Pivot) - NewRotation.RotateVector(Pivot);
		// 展示物は回転コンポーネントに固定されているため、相対位置をそのまま新しい姿勢で配置し直す。
		const FVector LocalCenter = Frame.InverseTransformPosition(Center);
		return FTransform(NewRotation, NewLocation, Frame.GetScale3D()).TransformPosition(LocalCenter);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGadgetCollectionPodSpinPivotTest, "REBoarGetch.Spec.GadgetCollectionPodSpinPivot",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGadgetCollectionPodSpinPivotTest::RunTest(const FString& Parameters)
{
	const FTransform Identity;
	TestEqual(TEXT("Height offset is ignored"),
	          AGadgetCollectionPod::CalculateSpinPivot(Identity, FVector(10.f, -28.f, 50.f)), FVector(10.f, -28.f, 0.f));

	const FTransform Turned(FRotator(0.f, 90.f, 0.f), FVector(100.f, 0.f, 0.f));
	TestTrue(TEXT("Pivot is expressed in the rotated frame"),
	         AGadgetCollectionPod::CalculateSpinPivot(Turned, FVector(100.f, 20.f, 0.f)).Equals(FVector(20.f, 0.f, 0.f), 1.e-3f));

	// Display は展示物を縮小表示しているため、Scale が回転中心に混ざらないことを確認する。
	const FTransform Scaled(FRotator(0.f, 30.f, 0.f), FVector(-33.f, 25.f, 125.f), FVector(0.5625f));
	const FVector Center(-33.f, -3.f, 220.f);
	const FVector Pivot = AGadgetCollectionPod::CalculateSpinPivot(Scaled, Center);
	for (const float Yaw : {45.f, 90.f, 180.f})
	{
		const FVector Spun = SpinCenter(Scaled, Pivot, Center, Yaw);
		TestTrue(FString::Printf(TEXT("Center stays in place after %.0f degrees"), Yaw), Spun.Equals(Center, 1.e-2f));
	}
	return true;
}
#endif
