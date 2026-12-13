#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/StageSelect/StageDioramaFraming.h"

// FStageDioramaFramingはWorldもActorも使わないため、Boundsとカメラ設定を渡して配置だけを確かめる。

namespace StageDioramaFramingTests
{
	constexpr float Pitch = 30.f;
	constexpr float Yaw = 45.f;
	constexpr float FieldOfView = 30.f;
	constexpr float Aspect = 4.f / 3.f;
	constexpr float Fill = .9f;

	/** 箱の8隅をTransformで変換した外形点（プレビューActorが部品から作るものと同じ）。 */
	TArray<FVector> Corners(const TArray<FBox>& Boxes, const FTransform& Transform = FTransform::Identity)
	{
		TArray<FVector> Points;
		for (const FBox& Box : Boxes)
		{
			FVector Vertices[8];
			Box.GetVertices(Vertices);
			for (const FVector& Vertex : Vertices)
				Points.Add(Transform.TransformPosition(Vertex));
		}
		return Points;
	}

	/** 点を画面座標（中心0、画角の端で±1）へ投影します。 */
	FVector2D Project(const FStageDioramaCameraPlacement& Camera, const FVector& Point)
	{
		const FRotationMatrix View(Camera.Rotation);
		const FVector Offset = Point - Camera.Location;
		const float Depth = Offset | View.GetUnitAxis(EAxis::X);
		const float TanHalf = FMath::Tan(FMath::DegreesToRadians(FieldOfView) * .5f);
		return FVector2D((Offset | View.GetUnitAxis(EAxis::Y)) / (Depth * TanHalf),
		                 (Offset | View.GetUnitAxis(EAxis::Z)) / (Depth * TanHalf / Aspect));
	}

	/** 回転させた箱の角を、全回転角で投影したときの最大の|x|・最小y・最大y。 */
	struct FExtent { float MaxAbsX = 0.f; float MinY = UE_BIG_NUMBER; float MaxY = -UE_BIG_NUMBER; };
	FExtent SweepExtent(const FStageDioramaCameraPlacement& Camera, const FStageDioramaTurntableVolume& Volume, const TArray<FVector>& Points)
	{
		FExtent Extent;
		for (int32 Degree = 0; Degree < 360; Degree += 3)
		{
			const FRotator Spin(0.f, Degree, 0.f);
			for (const FVector& Local : Points)
				{
					const FVector Axis(Volume.AxisCenter, 0.);
					const FVector2D Screen = Project(Camera, Axis + Spin.RotateVector(Local - Axis));
					Extent.MaxAbsX = FMath::Max(Extent.MaxAbsX, FMath::Abs(static_cast<float>(Screen.X)));
					Extent.MinY = FMath::Min(Extent.MinY, static_cast<float>(Screen.Y));
					Extent.MaxY = FMath::Max(Extent.MaxY, static_cast<float>(Screen.Y));
				}
		}
		return Extent;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaFramingVolumeTest, "REBoarGetch.Spec.StageDioramaFraming.TurntableVolume",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaFramingVolumeTest::RunTest(const FString& Parameters)
{
	using namespace StageDioramaFramingTests;
	const TArray<FBox> Boxes = {FBox(FVector(-100, -50, -40), FVector(300, 150, 20)), FBox(FVector(0, 0, 0), FVector(100, 100, 180))};
	const FStageDioramaTurntableVolume Volume = FStageDioramaFraming::ComputeTurntableVolume(Corners(Boxes));

	TestEqual(TEXT("回転軸は全体のBoundsの中心"), Volume.AxisCenter, FVector2D(100, 50));
	TestEqual(TEXT("下端は最も低い部品"), Volume.MinZ, -40.f);
	TestEqual(TEXT("上端は最も高い部品"), Volume.MaxZ, 180.f);
	TestEqual(TEXT("半径は回転軸から最も遠い角まで"), Volume.Radius, static_cast<float>(FVector2D(200, 100).Size()), 1.e-3f);

	const FStageDioramaTurntableVolume Empty = FStageDioramaFraming::ComputeTurntableVolume({});
	TestEqual(TEXT("部品が無ければ半径0"), Empty.Radius, 0.f);

	// 斜めに置いた部品は向きのまま測る。軸平行の箱へ囲み直した角（約1.4倍）まで円柱を広げない。
	const TArray<FBox> Flat = {FBox(FVector(-400, -300, 0), FVector(400, 300, 50))};
	const FStageDioramaTurntableVolume Turned = FStageDioramaFraming::ComputeTurntableVolume(Corners(Flat, FTransform(FRotator(0, 45, 0))));
	TestEqual(TEXT("回した部品の半径は角までの距離のまま"), Turned.Radius, 500.f, .01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaFramingFitTest, "REBoarGetch.Spec.StageDioramaFraming.FitWholeTurn",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaFramingFitTest::RunTest(const FString& Parameters)
{
	using namespace StageDioramaFramingTests;

	// 平たい島の上に背の高い建物が片寄って立つ、Stageジオラマに近い形。
	const TArray<FVector> Points = Corners({FBox(FVector(-420, -360, -45), FVector(420, 360, 95)), FBox(FVector(150, -200, 30), FVector(260, -80, 230))},
	                                       FTransform(FRotator(0, 135, 0)));
	const FStageDioramaTurntableVolume Volume = FStageDioramaFraming::ComputeTurntableVolume(Points);
	const FStageDioramaCameraPlacement Camera = FStageDioramaFraming::Fit(Volume, Pitch, Yaw, FieldOfView, Aspect, Fill);

	TestEqual(TEXT("俯角はPitchの分だけ下向き"), static_cast<float>(Camera.Rotation.Pitch), -Pitch, 1.e-3f);
	TestEqual(TEXT("向きはYawのまま"), static_cast<float>(Camera.Rotation.Yaw), Yaw, 1.e-3f);

	const FExtent Extent = SweepExtent(Camera, Volume, Points);
	TestTrue(TEXT("どの回転角でも左右の余白の内側に収まる"), Extent.MaxAbsX <= Fill + 1.e-3f);
	TestTrue(TEXT("どの回転角でも上の余白の内側に収まる"), Extent.MaxY <= Fill + 1.e-3f);
	TestTrue(TEXT("どの回転角でも下の余白の内側に収まる"), Extent.MinY >= -Fill - 1.e-3f);
	TestTrue(TEXT("余白を取りすぎず、画面を十分に使う"), FMath::Max3(Extent.MaxAbsX, Extent.MaxY, -Extent.MinY) >= Fill * .85f);

	const FVector2D Top = Project(Camera, FVector(Volume.AxisCenter, Volume.MaxZ));
	TestTrue(TEXT("回転軸は画面の左右中央"), FMath::Abs(Top.X) < 1.e-3f);

	// 同じ形を2倍にすると距離だけが伸び、画面上の大きさは変わらない（ステージ間で表示の大きさが揃う）。
	TArray<FVector> Doubled;
	for (const FVector& Point : Points)
		Doubled.Add(Point * 2.f);
	const FStageDioramaTurntableVolume DoubledVolume = FStageDioramaFraming::ComputeTurntableVolume(Doubled);
	const FStageDioramaCameraPlacement Far = FStageDioramaFraming::Fit(DoubledVolume, Pitch, Yaw, FieldOfView, Aspect, Fill);
	const FExtent DoubledExtent = SweepExtent(Far, DoubledVolume, Doubled);
	TestEqual(TEXT("大きさの違うジオラマも同じ大きさに映る"), DoubledExtent.MaxAbsX, Extent.MaxAbsX, 1.e-3f);
	TestTrue(TEXT("大きいジオラマほどカメラが遠い"),
	         FVector::Dist(Far.Location, FVector(DoubledVolume.AxisCenter, 0.)) > FVector::Dist(Camera.Location, FVector(Volume.AxisCenter, 0.)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaFramingCenterHeightTest, "REBoarGetch.Spec.StageDioramaFraming.CenterHeight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaFramingCenterHeightTest::RunTest(const FString& Parameters)
{
	using namespace StageDioramaFramingTests;
	const TArray<FVector> Points = Corners({FBox(FVector(-420, -360, -45), FVector(420, 360, 95))});
	const FStageDioramaTurntableVolume Volume = FStageDioramaFraming::ComputeTurntableVolume(Points);

	// 上下の中央に置くと、上下の余白が揃う。上面の全体が同じ高さの平たい島なので、円柱と実際の外形の上下がほぼ一致する。
	const FStageDioramaCameraPlacement Centered = FStageDioramaFraming::Fit(Volume, Pitch, Yaw, FieldOfView, Aspect, Fill);
	const FExtent CenteredExtent = SweepExtent(Centered, Volume, Points);
	TestEqual(TEXT("中央指定で上下の余白が揃う"), CenteredExtent.MaxY + CenteredExtent.MinY, 0.f, .05f);

	// 中心を画面の下寄り（上端0・下端1で0.6）にすると、上下の中央が画面座標-0.2へ来て、下端の余白は保たれる。
	const FStageDioramaCameraPlacement Lower = FStageDioramaFraming::Fit(Volume, Pitch, Yaw, FieldOfView, Aspect, Fill, .6f);
	const FExtent Extent = SweepExtent(Lower, Volume, Points);
	TestEqual(TEXT("上下の中央が指定の高さ"), (Extent.MaxY + Extent.MinY) * .5f, -.2f, .05f);
	TestTrue(TEXT("下端は余白の内側"), Extent.MinY >= -Fill - 1.e-3f);
	TestTrue(TEXT("左右も余白の内側"), Extent.MaxAbsX <= Fill + 1.e-3f);
	return true;
}
#endif
