#include "Boar/BoarEscapePlanner.h"

namespace
{
	/** ランダムな逃走先を探す半径の倍率（Escape Distanceに掛ける）。少し広めに探して、近すぎる点はMinimum Escape Distanceで除く。 */
	constexpr float RandomEscapeSearchRadiusScale = 1.5f;

	/** 真後ろから左右交互に広げる候補角度です。先頭は従来の真後ろ方向です。 */
	constexpr float EscapeCandidateAngles[] = {0.0f, 35.0f, -35.0f, 70.0f, -70.0f, 105.0f, -105.0f};

	/** 方向候補がすべて使えない場合に試すランダム地点の数です。 */
	constexpr int32 RandomEscapeAttempts = 8;

	/** 維持方向の延長で試す角度です。NavMeshの曲がり・障害物の縁を避ける程度の小さな振れ幅（止まらずに曲がれる範囲）に留めます。 */
	constexpr float HeadingCandidateAngles[] = {0.0f, 20.0f, -20.0f};

	/** 直進できないときに探す到達可能な方向です（維持方向からの角度）。 */
	constexpr float OpenDirectionAngles[] = {30.0f, -30.0f, 60.0f, -60.0f, 90.0f, -90.0f, 120.0f, -120.0f, 150.0f, -150.0f, 180.0f};

	/** NavMesh Raycastが壁に当たったとき、壁際ぎりぎりを目的地にしないよう手前へ戻す距離(cm)です。 */
	constexpr float HeadingWallPullback = 50.0f;
}

bool FBoarEscapePlanner::FindEscapeLocation(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation,
                                            const FVector& Forward, const FVector& ThreatLocation, float EscapeDistance,
                                            float MinEscapeDistance, float MinEscapeDistanceRatio, FVector& OutLocation)
{
	if (EscapeDistance <= KINDA_SMALL_NUMBER)
		return false;

	FVector AwayDirection = (BoarLocation - ThreatLocation).GetSafeNormal2D();

	// プレイヤーと重なっている場合は正面へ抜ける。
	if (AwayDirection.IsNearlyZero())
	{
		AwayDirection = Forward.GetSafeNormal2D();
	}

	// 即座に移動完了しないよう、近すぎる投影結果は採用しない。
	const float MinimumEscapeDistanceSq = FMath::Square(FMath::Min(MinEscapeDistance, EscapeDistance * MinEscapeDistanceRatio));
	const float CurrentThreatDistanceSq = FVector::DistSquared2D(BoarLocation, ThreatLocation);

	// 経路の確認はNavMesh上の位置から行う（投影できなければ今の位置のまま問い合わせる）。
	FVector PathStart = BoarLocation;
	Nav.ProjectPoint(BoarLocation, PathStart);

	for (const float Angle : EscapeCandidateAngles)
	{
		const FVector Direction = AwayDirection.RotateAngleAxis(Angle, FVector::UpVector);
		FVector Result;

		if (!Nav.ProjectPoint(BoarLocation + Direction * EscapeDistance, Result))
			continue;
		if (FVector::DistSquared(BoarLocation, Result) < MinimumEscapeDistanceSq)
			continue;
		if (FVector::DistSquared2D(Result, ThreatLocation) <= CurrentThreatDistanceSq)
			continue;
		// 投影できても、壁の向こうや段差の上など経路がつながらない場所へは逃げられない（経路探索は条件を満たした候補だけに行う）。
		if (!Nav.HasPath(PathStart, Result))
			continue;

		OutLocation = Result;
		return true;
	}

	// 角に追い込まれた場合は周囲の到達可能地点から、プレイヤーから最も遠いものを選ぶ。
	// プレイヤーより遠くならない地点しかなくても、停止し続けるよりは移動を優先する。
	bool bFound = false;
	float BestThreatDistanceSq = -1.0f;

	for (int32 Attempt = 0; Attempt < RandomEscapeAttempts; ++Attempt)
	{
		FVector Result;

		if (!Nav.RandomReachablePoint(BoarLocation, EscapeDistance * RandomEscapeSearchRadiusScale, Result))
			continue;
		if (FVector::DistSquared(BoarLocation, Result) < MinimumEscapeDistanceSq)
			continue;

		const float ThreatDistanceSq = FVector::DistSquared2D(Result, ThreatLocation);
		if (ThreatDistanceSq > BestThreatDistanceSq)
		{
			BestThreatDistanceSq = ThreatDistanceSq;
			OutLocation = Result;
			bFound = true;
		}
	}

	return bFound;
}

float FBoarEscapePlanner::GetClearDistance(const IBoarEscapeNavQuery& Nav, const FVector& Start, const FVector& Direction,
                                           float Length)
{
	FVector Hit;

	if (Nav.Raycast(Start, Start + Direction * Length, Hit))
	{
		return FMath::Max(0.0f, FVector::Dist2D(Start, Hit) - HeadingWallPullback);
	}

	return Length;
}

bool FBoarEscapePlanner::FindLocationAlongHeading(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation,
                                                  const FVector& Heading, float Length, float MinimumDistance,
                                                  FVector& OutLocation)
{
	FVector Start;

	if (Length <= KINDA_SMALL_NUMBER || !Nav.ProjectPoint(BoarLocation, Start))
		return false;

	for (const float Angle : HeadingCandidateAngles)
	{
		const FVector Direction = Heading.RotateAngleAxis(Angle, FVector::UpVector);
		const float Clear = GetClearDistance(Nav, Start, Direction, Length);
		if (Clear < MinimumDistance)
			continue;

		FVector Result;

		if (!Nav.ProjectPoint(Start + Direction * Clear, Result))
			continue;

		OutLocation = Result;
		return true;
	}

	return false;
}

bool FBoarEscapePlanner::FindOpenDirection(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation,
                                           const FVector& Heading, const FVector& ThreatLocation, float Length,
                                           float MinimumDistance, FVector& OutDirection, FVector& OutLocation)
{
	FVector Start;

	if (Length <= KINDA_SMALL_NUMBER || !Nav.ProjectPoint(BoarLocation, Start))
		return false;

	const FVector AwayDirection = (Start - ThreatLocation).GetSafeNormal2D();

	float BestScore = -BIG_NUMBER;
	bool bFound = false;

	for (const float Angle : OpenDirectionAngles)
	{
		const FVector Direction = Heading.RotateAngleAxis(Angle, FVector::UpVector);
		const float Clear = GetClearDistance(Nav, Start, Direction, Length);
		if (Clear < MinimumDistance)
			continue;

		const float Score = ScoreOpenDirection(Direction, AwayDirection, Clear / Length, Heading);
		if (Score <= BestScore)
			continue;

		FVector Result;

		if (!Nav.ProjectPoint(Start + Direction * Clear, Result))
			continue;

		BestScore = Score;
		OutDirection = Direction;
		OutLocation = Result;
		bFound = true;
	}

	return bFound;
}

float FBoarEscapePlanner::ScoreOpenDirection(const FVector& Direction, const FVector& AwayDirection, float ClearRatio,
                                             const FVector& Heading)
{
	// 評価の重み: プレイヤーから離れる(1.0) ＞ 開けている(0.8) ＞ 今の向きに近い(0.3)。
	constexpr float AwayWeight = 1.0f;
	constexpr float ClearanceWeight = 0.8f;
	constexpr float KeepHeadingWeight = 0.3f;
	return AwayWeight * FVector::DotProduct(Direction, AwayDirection)
		+ ClearanceWeight * ClearRatio
		+ KeepHeadingWeight * FVector::DotProduct(Direction, Heading);
}

FVector FBoarEscapePlanner::GetScoreThreatLocation(const FVector* ThreatLocation, const FVector& BoarLocation,
                                                   const FVector& Heading)
{
	return ThreatLocation != nullptr ? *ThreatLocation : BoarLocation - Heading * VirtualThreatDistance;
}
