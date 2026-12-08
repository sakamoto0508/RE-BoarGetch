#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraComponent.h"
#include "Presentation/CaptureCamera.h"

// FCaptureCameraはWorldもActorも使わないため、Bounds・向き・Sweepの結果を渡して計算だけを確かめる。

namespace CaptureCameraTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// 注視点（Boundsの高さの割合・群の中心）とOrbitの開始角。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureCameraFocusTest, "REBoarGetch.Spec.CaptureCamera.Focus",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureCameraFocusTest::RunTest(const FString& Parameters)
{
	using namespace CaptureCameraTests;
	const FVector Origin(100.0, 200.0, 50.0);
	const FVector Extent(40.0, 60.0, 50.0);

	TestTrue(TEXT("0は足元"), FCaptureCamera::GetFocusFromBounds(Origin, Extent, 0.0f).Equals(FVector(100.0, 200.0, 0.0)));
	TestTrue(TEXT("0.5は中心"), FCaptureCamera::GetFocusFromBounds(Origin, Extent, 0.5f).Equals(Origin));
	TestTrue(TEXT("1は頭頂"), FCaptureCamera::GetFocusFromBounds(Origin, Extent, 1.0f).Equals(FVector(100.0, 200.0, 100.0)));

	const TArray<FVector> Points = {FVector(0.0, 0.0, 0.0), FVector(300.0, 0.0, 0.0), FVector(0.0, 600.0, 90.0)};
	TestTrue(TEXT("群の中心は平均"), FCaptureCamera::GetGroupCenter(Points).Equals(FVector(100.0, 200.0, 30.0)));
	TestTrue(TEXT("空ならゼロ"), FCaptureCamera::GetGroupCenter({}).IsZero());

	// 開始角：Control Rotationなら真後ろから、Follow TargetならPlayerの方向から。
	const FVector Focus = FVector::ZeroVector;
	const FVector Pawn(0.0, 500.0, 0.0);
	TestEqual(TEXT("Control Rotation：Yaw+180+オフセット"),
	          FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart::ControlRotation, 10.0f, 30.0f, &Pawn, Focus), 220.0f, Tolerance);
	TestEqual(TEXT("Controllerが無ければオフセットのみ"),
	          FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart::ControlRotation, 10.0f, {}, &Pawn, Focus), 10.0f, Tolerance);
	TestEqual(TEXT("Follow Target：Playerの方向+オフセット"),
	          FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart::FollowTarget, 10.0f, 30.0f, &Pawn, Focus), 100.0f, Tolerance);
	TestEqual(TEXT("Pawnが無ければオフセットのみ"),
	          FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart::FollowTarget, 10.0f, 30.0f, nullptr, Focus), 10.0f, Tolerance);
	const FVector Above(0.0, 0.0, 300.0);
	TestEqual(TEXT("Playerが真上なら向きを足さない"),
	          FCaptureCamera::GetOrbitStartYaw(EACFCameraSpiralStart::FollowTarget, 10.0f, 30.0f, &Above, Focus), 10.0f, Tolerance);
	return true;
}

// Orbitの事前確認の判定・FOV Punch In・実カメラの計測。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureCameraOrbitTest, "REBoarGetch.Spec.CaptureCamera.Orbit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureCameraOrbitTest::RunTest(const FString& Parameters)
{
	using namespace CaptureCameraTests;

	TestEqual(TEXT("少なすぎる設定でも最少の点数を調べる"), FCaptureCamera::GetProbeSampleCount(1), FCaptureCamera::MinOrbitProbeSamples);
	TestEqual(TEXT("設定が多ければそのまま"), FCaptureCamera::GetProbeSampleCount(16), 16);
	TestEqual(TEXT("最初の点は最初の区間の中央"), FCaptureCamera::GetProbeSampleTime(0, 4, 2.0f), 0.25f, Tolerance);
	TestEqual(TEXT("最後の点は最後の区間の中央"), FCaptureCamera::GetProbeSampleTime(3, 4, 2.0f), 1.75f, Tolerance);

	TestFalse(TEXT("当たらなければ塞がっていない"), FCaptureCamera::IsProbeBlocked(false, 0.0f, 400.0f, 0.8f));
	TestTrue(TEXT("余白より手前で当たれば塞がっている"), FCaptureCamera::IsProbeBlocked(true, 100.0f, 400.0f, 0.8f));
	TestFalse(TEXT("余白より先で当たるのは許す"), FCaptureCamera::IsProbeBlocked(true, 350.0f, 400.0f, 0.8f));

	TestTrue(TEXT("塞がった割合が上限ちょうどなら再生"), FCaptureCamera::IsOrbitFeasible(2, 8, 0.25f));
	TestFalse(TEXT("上限を超えたら省略"), FCaptureCamera::IsOrbitFeasible(3, 8, 0.25f));

	// FOV Punch In：始めと終わりは元の視野角、中間で最も狭い。範囲外は丸める。
	TestEqual(TEXT("開始は元の視野角"), FCaptureCamera::GetPunchInFieldOfView(90.0f, 10.0f, 0.0f, 0.4f), 90.0f, Tolerance);
	TestEqual(TEXT("中間で最も狭い"), FCaptureCamera::GetPunchInFieldOfView(90.0f, 10.0f, 0.2f, 0.4f), 80.0f, Tolerance);
	TestEqual(TEXT("終了で元の視野角"), FCaptureCamera::GetPunchInFieldOfView(90.0f, 10.0f, 0.4f, 0.4f), 90.0f, Tolerance);
	TestEqual(TEXT("下限で丸める"), FCaptureCamera::GetPunchInFieldOfView(10.0f, 50.0f, 0.2f, 0.4f), FCaptureCamera::MinFieldOfView, Tolerance);

	// 実カメラの計測：Yawは巻き戻して累積し、高さは最小・最大を残す。
	FCaptureOrbitMeasure Measure;
	TestEqual(TEXT("測る前の高さは0として報告"), Measure.GetMinHeightOrZero(), 0.0f);
	Measure.AddCameraOffset(FVector(100.0, 0.0, 50.0));    // 0度
	Measure.AddCameraOffset(FVector(0.0, 100.0, 120.0));   // 90度
	Measure.AddCameraOffset(FVector(-100.0, 0.0, 80.0));   // 180度
	Measure.AddCameraOffset(FVector(0.0, -100.0, 80.0));   // -90度（=270度、巻き戻して+90）
	TestEqual(TEXT("回った角度を累積"), Measure.Degrees, 270.0f, Tolerance);
	TestEqual(TEXT("最低の高さ"), Measure.GetMinHeightOrZero(), 50.0f, Tolerance);
	TestEqual(TEXT("最高の高さ"), Measure.GetMaxHeightOrZero(), 120.0f, Tolerance);
	Measure.Reset();
	TestEqual(TEXT("測り直しで角度を0に"), Measure.Degrees, 0.0f);
	TestEqual(TEXT("測り直しで高さも0として報告"), Measure.GetMaxHeightOrZero(), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureCameraPunchInTest, "REBoarGetch.Spec.CaptureCamera.PunchInRestore",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureCameraPunchInTest::RunTest(const FString& Parameters)
{
	using namespace CaptureCameraTests;
	auto* Camera = NewObject<UCameraComponent>();
	Camera->SetFieldOfView(90.f);

	FCaptureCameraPunchIn PunchIn;
	PunchIn.Begin(Camera);
	PunchIn.Update(10.f, 0.2f, 0.4f);
	TestEqual(TEXT("軌道省略時のPunch Inを適用する"), Camera->FieldOfView, 80.f, Tolerance);
	PunchIn.Restore();
	TestEqual(TEXT("中断で元のFOVに戻す"), Camera->FieldOfView, 90.f, Tolerance);

	PunchIn.Update(10.f, 0.2f, 0.4f);
	TestEqual(TEXT("Pauseからの再開でPunch Inに戻る"), Camera->FieldOfView, 80.f, Tolerance);
	Camera->SetFieldOfView(100.f);
	PunchIn.Restore();
	PunchIn.Restore();
	TestEqual(TEXT("別の演出が変更したFOVを保持する"), Camera->FieldOfView, 100.f, Tolerance);

	PunchIn.Begin(nullptr);
	PunchIn.Update(10.f, 0.2f, 0.4f);
	PunchIn.Restore();
	TestEqual(TEXT("無効なカメラで開始しても以前のカメラを触らない"), Camera->FieldOfView, 100.f, Tolerance);
	return true;
}

#endif
