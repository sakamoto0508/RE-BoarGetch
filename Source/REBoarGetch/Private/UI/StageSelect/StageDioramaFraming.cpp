#include "UI/StageSelect/StageDioramaFraming.h"

namespace
{
	/** 注視点の上下補正を求める二分探索の反復回数。1cm未満まで詰まる回数。 */
	constexpr int32 CenteringBisectionSteps = 24;
	/** 距離と上下補正を交互に求め直す回数。どちらも一方を固定すると他方が決まるため、数回で収束する。 */
	constexpr int32 CenteringPasses = 4;
	/** 画角・充填率の下限。0除算と極端な値を防ぐ。 */
	constexpr float MinFieldOfViewDegrees = 1.f;
	constexpr float MaxFieldOfViewDegrees = 170.f;
	constexpr float MinFillRatio = .05f;
	/** 上下の中心を寄せられる限度（余白を除いた範囲の半分）。これ以上寄せると反対側に収める範囲が無くなる。 */
	constexpr float MaxCenterShiftOfFill = .45f;

	/** 注視点を原点として、構図を収めるためにカメラの各軸へ投影した点。 */
	struct FViewPoint
	{
		/** カメラ前方軸に沿った奥行き（cm、注視点より奥が正）。 */
		float Depth;
		/** カメラ右軸に沿った水平オフセット（cm、右が正）。 */
		float Right;
		/** カメラ上軸に沿った垂直オフセット（cm、上が正）。 */
		float Up;
	};
}

FStageDioramaTurntableVolume FStageDioramaFraming::ComputeTurntableVolume(TConstArrayView<FVector> LocalPoints)
{
	FStageDioramaTurntableVolume Volume;
	if (LocalPoints.IsEmpty())
		return Volume;

	const FBox Box(LocalPoints.GetData(), LocalPoints.Num());
	Volume.AxisCenter = FVector2D(Box.GetCenter());
	Volume.MinZ = Box.Min.Z;
	Volume.MaxZ = Box.Max.Z;

	// 半径は点そのもので測る。斜めに置いた部品を軸平行の箱で囲み直すと角が外へ張り出し、ジオラマが必要以上に小さく映るため。
	for (const FVector& Point : LocalPoints)
		Volume.Radius = FMath::Max(Volume.Radius, static_cast<float>(FVector2D::Distance(FVector2D(Point), Volume.AxisCenter)));

	return Volume;
}

FStageDioramaCameraPlacement FStageDioramaFraming::Fit(const FStageDioramaTurntableVolume& Volume, float PitchDegrees, float YawDegrees,
	float HorizontalFOVDegrees, float AspectRatio, float FillRatio, float CenterHeight)
{
	const float Fill = FMath::Clamp(FillRatio, MinFillRatio, 1.f);
	const float HalfFOV = FMath::DegreesToRadians(FMath::Clamp(HorizontalFOVDegrees, MinFieldOfViewDegrees, MaxFieldOfViewDegrees)) * .5f;
	const float TanRight = FMath::Tan(HalfFOV);
	const float TanUp = TanRight / FMath::Max(AspectRatio, UE_KINDA_SMALL_NUMBER);

	// 画面の上下を-1～1とした座標で、中心をCenterに置き、上下とも端の余白（1-Fill）の内側に収める。
	// 中心を下げると上側に使える幅が減るため、収める範囲は [ScreenCenter-Reach, ScreenCenter+Reach] で Reach = Fill-|ScreenCenter|。
	const float ScreenCenter = FMath::Clamp(1.f - 2.f * CenterHeight, -Fill * MaxCenterShiftOfFill, Fill * MaxCenterShiftOfFill);
	const float Reach = Fill - FMath::Abs(ScreenCenter);
	const float LimitRight = TanRight * Fill;
	const float LimitTop = TanUp * (ScreenCenter + Reach);
	const float LimitBottom = TanUp * (ScreenCenter - Reach);

	FStageDioramaCameraPlacement Placement;
	Placement.Rotation = FRotator(-PitchDegrees, YawDegrees, 0.f);
	const FRotationMatrix View(Placement.Rotation);
	const FVector Forward = View.GetUnitAxis(EAxis::X);
	const FVector Right = View.GetUnitAxis(EAxis::Y);
	const FVector Up = View.GetUnitAxis(EAxis::Z);
	const FVector VolumeCenter(Volume.AxisCenter, (Volume.MinZ + Volume.MaxZ) * .5f);

	// 円に内接する多角形だと辺の中央が円の内側に入り、角度によってわずかにはみ出す。外接多角形にして必ず円を含める。
	const float RimRadius = Volume.Radius / FMath::Cos(PI / RimSamples);
	TArray<FViewPoint, TInlineAllocator<RimSamples * 2>> Points;
	for (int32 Index = 0; Index < RimSamples; ++Index)
	{
		const float Angle = 2.f * PI * Index / RimSamples;
		for (const float Z : {Volume.MinZ, Volume.MaxZ})
		{
			const FVector Offset = FVector(Volume.AxisCenter + RimRadius * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), Z) - VolumeCenter;
			Points.Add({static_cast<float>(Offset | Forward), static_cast<float>(Offset | Right), static_cast<float>(Offset | Up)});
		}
	}

	// 注視点をカメラの上方向へUpShiftだけずらしたとき、全点が収める範囲に入る最短距離。上方向へのずらしは奥行きを変えない。
	// 範囲は画面中央（0）を含むため、遠ざけるほど全点が中央へ寄り、点ごとに必要な距離の最大を取れば全点が収まる。
	auto FitDistance = [&](float UpShift)
	{
		float Distance = 1.f;
		for (const FViewPoint& Point : Points)
		{
			const float Up = Point.Up - UpShift;
			Distance = FMath::Max3(Distance,
				FMath::Abs(Point.Right) / LimitRight - Point.Depth,
				Up / (Up >= 0.f ? LimitTop : LimitBottom) - Point.Depth);
		}
		return Distance;
	};

	// 画面上の最も上の点と最も下の点の中央と、指定の中心との差（tan空間）。UpShiftを増やすほど小さくなる。
	auto VerticalImbalance = [&](float UpShift, float Distance)
	{
		float Highest = -UE_BIG_NUMBER;
		float Lowest = UE_BIG_NUMBER;
		for (const FViewPoint& Point : Points)
		{
			const float Screen = (Point.Up - UpShift) / FMath::Max(Point.Depth + Distance, UE_KINDA_SMALL_NUMBER);
			Highest = FMath::Max(Highest, Screen);
			Lowest = FMath::Min(Lowest, Screen);
		}
		return Highest + Lowest - 2.f * ScreenCenter * TanUp;
	};

	// 二分探索の範囲。中心をずらす分だけ、点の高さの範囲より外側まで注視点を動かすことがある。
	float LowestUp = 0.f;
	float HighestUp = 0.f;
	float FarthestDepth = 0.f;
	for (const FViewPoint& Point : Points)
	{
		LowestUp = FMath::Min(LowestUp, Point.Up);
		HighestUp = FMath::Max(HighestUp, Point.Up);
		FarthestDepth = FMath::Max(FarthestDepth, FMath::Abs(Point.Depth));
	}

	// 見下ろすと手前の下端と奥の上端の見かけの大きさが変わり、Boundsの中心を見ても画面上の中心は指定位置に来ない。
	// 距離を決めると上下補正が、上下補正を決めると距離が一意に決まるため、交互に求め直して中心を合わせる。
	float UpShift = 0.f;
	float Distance = FitDistance(UpShift);
	for (int32 Pass = 0; Pass < CenteringPasses; ++Pass)
	{
		const float CenterShift = FMath::Abs(ScreenCenter) * TanUp * (Distance + FarthestDepth);
		float Low = LowestUp - CenterShift;
		float High = HighestUp + CenterShift;
		for (int32 Step = 0; Step < CenteringBisectionSteps; ++Step)
		{
			const float Mid = (Low + High) * .5f;
			(VerticalImbalance(Mid, Distance) > 0.f ? Low : High) = Mid;
		}

		UpShift = (Low + High) * .5f;
		Distance = FitDistance(UpShift);
	}

	Placement.Location = VolumeCenter + Up * UpShift - Forward * Distance;
	return Placement;
}
