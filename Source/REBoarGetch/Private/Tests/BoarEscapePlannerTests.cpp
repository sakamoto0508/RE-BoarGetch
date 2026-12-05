#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarEscapePlanner.h"

// FBoarEscapePlannerはNavMeshをIBoarEscapeNavQuery越しにしか見ないため、長方形の歩ける範囲だけの地形で探索を確かめる。

namespace BoarEscapePlannerTests
{
	constexpr float Tolerance = 1.0f;

	/** XMin〜XMax・-YExtent〜YExtentの長方形だけが歩ける地形です。範囲の端は壁として扱います。 */
	class FBoxNavQuery final : public IBoarEscapeNavQuery
	{
	public:
		FBoxNavQuery(float InXMin, float InXMax, float InYExtent) : XMin(InXMin), XMax(InXMax), YExtent(InYExtent)
		{
		}

		/** RandomReachablePointが順に返す地点です（空なら見つからない）。 */
		TArray<FVector> RandomPoints;

		/** 設定するとX座標がこの値以上の範囲は、投影はできるが経路がつながらない離れ島になります。 */
		TOptional<double> IslandMinX;

		virtual bool ProjectPoint(const FVector& Point, FVector& OutLocation) const override
		{
			if (!Contains(Point))
				return false;

			OutLocation = FVector(Point.X, Point.Y, 0.0);
			return true;
		}

		virtual bool Raycast(const FVector& Start, const FVector& End, FVector& OutHitLocation) const override
		{
			if (Contains(End))
				return false;

			// 長方形から出る最初の位置を壁に当たった位置にする。
			const FVector Delta = End - Start;
			double Exit = 1.0;
			auto Clip = [&](double From, double Step, double Min, double Max)
			{
				if (Step > 0.0)
					Exit = FMath::Min(Exit, (Max - From) / Step);
				else if (Step < 0.0)
					Exit = FMath::Min(Exit, (Min - From) / Step);
			};
			Clip(Start.X, Delta.X, XMin, XMax);
			Clip(Start.Y, Delta.Y, -YExtent, YExtent);
			OutHitLocation = Start + Delta * FMath::Max(0.0, Exit);
			return true;
		}

		virtual bool RandomReachablePoint(const FVector& Origin, float Radius, FVector& OutLocation) const override
		{
			if (RandomPoints.IsEmpty())
				return false;

			OutLocation = RandomPoints[NextRandom++ % RandomPoints.Num()];
			return true;
		}

		virtual bool HasPath(const FVector& Start, const FVector& End) const override
		{
			return Contains(End) && !(IslandMinX.IsSet() && End.X >= *IslandMinX);
		}

	private:
		bool Contains(const FVector& Point) const
		{
			return Point.X >= XMin && Point.X <= XMax && FMath::Abs(Point.Y) <= YExtent;
		}

		float XMin;
		float XMax;
		float YExtent;
		mutable int32 NextRandom = 0;
	};

	float YawOf(const FVector& Direction)
	{
		return static_cast<float>(Direction.Rotation().Yaw);
	}
}

// プレイヤーから離れる逃走先：真後ろ → 左右に広げた方向 → 周囲の到達可能地点の順に探す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapePlannerEscapeLocationTest, "REBoarGetch.Spec.EscapePlanner.EscapeLocation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapePlannerEscapeLocationTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapePlannerTests;
	const FVector Boar = FVector::ZeroVector;
	const FVector Forward(1.0, 0.0, 0.0);
	const FVector Threat(-100.0, 0.0, 0.0);
	FVector Location;

	// 1) 開けた場所：プレイヤーの真後ろへ逃げる。
	{
		const FBoxNavQuery Open(-5000.0f, 5000.0f, 5000.0f);
		TestTrue(TEXT("開けた場所では見つかる"),
		         FBoarEscapePlanner::FindEscapeLocation(Open, Boar, Forward, Threat, 1000.0f, 300.0f, 0.5f, Location));
		TestTrue(TEXT("真後ろ（プレイヤーと反対）へ逃げる"), Location.Equals(FVector(1000.0, 0.0, 0.0), Tolerance));
	}

	// 2) 前に壁：壁の向こうの候補は使わず、左右に広げた方向（先に試す右側）へ逃げる。
	{
		const FBoxNavQuery Wall(-5000.0f, 300.0f, 5000.0f);
		TestTrue(TEXT("前に壁があっても見つかる"),
		         FBoarEscapePlanner::FindEscapeLocation(Wall, Boar, Forward, Threat, 1000.0f, 300.0f, 0.5f, Location));
		TestEqual(TEXT("壁を越えない最初の候補（105度）"), YawOf(Location - Boar), 105.0f, Tolerance);
		TestTrue(TEXT("プレイヤーから離れている"),
		         FVector::Dist2D(Location, Threat) > FVector::Dist2D(Boar, Threat));
	}

	// 3) プレイヤーと重なっている：正面へ抜ける。
	{
		const FBoxNavQuery Open(-5000.0f, 5000.0f, 5000.0f);
		const FVector Left(0.0, -1.0, 0.0);
		TestTrue(TEXT("重なっていても見つかる"),
		         FBoarEscapePlanner::FindEscapeLocation(Open, Boar, Left, Boar, 1000.0f, 300.0f, 0.5f, Location));
		TestTrue(TEXT("正面へ抜ける"), Location.Equals(FVector(0.0, -1000.0, 0.0), Tolerance));
	}

	// 4) 角に追い込まれた：周囲の到達可能地点のうち、近すぎるものを除いてプレイヤーから最も遠いものを選ぶ。
	{
		FBoxNavQuery Corner(-450.0f, 450.0f, 450.0f);
		Corner.RandomPoints = {FVector(100.0, 0.0, 0.0), FVector(400.0, 0.0, 0.0), FVector(-400.0, 0.0, 0.0)};
		TestTrue(TEXT("角でも到達可能地点から選ぶ"),
		         FBoarEscapePlanner::FindEscapeLocation(Corner, Boar, Forward, Threat, 1000.0f, 300.0f, 0.5f, Location));
		TestTrue(TEXT("近すぎる地点を除き、プレイヤーから最も遠い地点"), Location.Equals(FVector(400.0, 0.0, 0.0), Tolerance));

		FBoxNavQuery Closed(-450.0f, 450.0f, 450.0f);
		TestFalse(TEXT("到達可能地点もなければ見つからない"),
		          FBoarEscapePlanner::FindEscapeLocation(Closed, Boar, Forward, Threat, 1000.0f, 300.0f, 0.5f, Location));
	}

	// 5) 投影できても経路がつながらない候補（離れ島）は使わず、次の候補へ回る。
	{
		FBoxNavQuery Island(-5000.0f, 5000.0f, 5000.0f);
		Island.IslandMinX = 800.0;
		TestTrue(TEXT("離れ島があっても見つかる"),
		         FBoarEscapePlanner::FindEscapeLocation(Island, Boar, Forward, Threat, 1000.0f, 300.0f, 0.5f, Location));
		TestEqual(TEXT("離れ島の候補（0度・±35度）を飛ばし70度へ"), YawOf(Location - Boar), 70.0f, Tolerance);
		TestTrue(TEXT("選んだ地点へは経路がつながる"), Island.HasPath(Boar, Location));
	}

	// 6) 逃走距離0の種別は探さない。
	{
		const FBoxNavQuery Open(-5000.0f, 5000.0f, 5000.0f);
		TestFalse(TEXT("逃走距離0なら探さない"),
		          FBoarEscapePlanner::FindEscapeLocation(Open, Boar, Forward, Threat, 0.0f, 300.0f, 0.5f, Location));
	}
	return true;
}

// 維持方向への延長と、直進できないときの別方向。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarEscapePlannerHeadingTest, "REBoarGetch.Spec.EscapePlanner.Heading",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarEscapePlannerHeadingTest::RunTest(const FString& Parameters)
{
	using namespace BoarEscapePlannerTests;
	const FVector Boar = FVector::ZeroVector;
	const FVector East(1.0, 0.0, 0.0);
	const FBoxNavQuery Wall(-5000.0f, 300.0f, 5000.0f);
	const FBoxNavQuery Open(-5000.0f, 5000.0f, 5000.0f);

	// 進める距離：壁に当たったら手前（50cm）で止める。
	TestEqual(TEXT("壁まで300cmなら手前の250cm"), FBoarEscapePlanner::GetClearDistance(Wall, Boar, East, 1000.0f), 250.0f, Tolerance);
	TestEqual(TEXT("壁がなければ最大距離"), FBoarEscapePlanner::GetClearDistance(Wall, Boar, FVector(0.0, 1.0, 0.0), 1000.0f), 1000.0f);

	// 維持方向への延長。
	FVector Location;
	TestTrue(TEXT("開けていれば維持方向へ延長"),
	         FBoarEscapePlanner::FindLocationAlongHeading(Open, Boar, East, 1000.0f, 500.0f, Location));
	TestTrue(TEXT("維持方向の最大距離の地点"), Location.Equals(FVector(1000.0, 0.0, 0.0), Tolerance));
	TestFalse(TEXT("±20度でも必要な距離を進めなければ延長できない"),
	          FBoarEscapePlanner::FindLocationAlongHeading(Wall, Boar, East, 1000.0f, 500.0f, Location));
	TestTrue(TEXT("必要な距離が短ければ壁の手前まで延長"),
	         FBoarEscapePlanner::FindLocationAlongHeading(Wall, Boar, East, 1000.0f, 200.0f, Location));
	TestTrue(TEXT("壁の手前の地点"), Location.Equals(FVector(250.0, 0.0, 0.0), Tolerance));
	TestFalse(TEXT("延長する長さ0なら探さない"),
	          FBoarEscapePlanner::FindLocationAlongHeading(Open, Boar, East, 0.0f, 0.0f, Location));

	// 直進できないときの別方向：プレイヤー（後ろ）から離れる・開けている・今の向きに近い、の評価で選ぶ。
	FVector Direction;
	const FVector Threat(-100.0, 0.0, 0.0);
	TestTrue(TEXT("壁の前でも別方向が見つかる"),
	         FBoarEscapePlanner::FindOpenDirection(Wall, Boar, East, Threat, 1000.0f, 500.0f, Direction, Location));
	TestEqual(TEXT("壁を斜めに避ける60度（左右同点なら先に試す右）"), YawOf(Direction), 60.0f, Tolerance);
	TestTrue(TEXT("別方向の逃走先は進める距離の先"), Location.Equals(East.RotateAngleAxis(60.0, FVector::UpVector) * 550.0, Tolerance));

	const FVector Front(500.0, 0.0, 0.0);
	TestTrue(TEXT("プレイヤーが前にいても別方向が見つかる"),
	         FBoarEscapePlanner::FindOpenDirection(Wall, Boar, East, Front, 1000.0f, 500.0f, Direction, Location));
	TestEqual(TEXT("プレイヤーから離れる真後ろ（180度）"), FMath::Abs(YawOf(Direction)), 180.0f, Tolerance);

	const FBoxNavQuery Closed(-10.0f, 10.0f, 10.0f);
	TestFalse(TEXT("どの方向にも進めなければ見つからない"),
	          FBoarEscapePlanner::FindOpenDirection(Closed, Boar, East, Threat, 1000.0f, 500.0f, Direction, Location));

	// 評価値と、プレイヤーを認識していないときの仮の脅威。
	TestEqual(TEXT("離れる・開けている・同じ向きの満点"),
	          FBoarEscapePlanner::ScoreOpenDirection(East, East, 1.0f, East), 2.1f, 0.001f);
	const FVector Virtual = FBoarEscapePlanner::GetScoreThreatLocation(nullptr, Boar, East);
	TestTrue(TEXT("認識していなければ維持方向の真後ろに置く"),
	         Virtual.Equals(FVector(-FBoarEscapePlanner::VirtualThreatDistance, 0.0, 0.0), 0.01));
	TestTrue(TEXT("認識していればその位置"), FBoarEscapePlanner::GetScoreThreatLocation(&Front, Boar, East).Equals(Front));
	return true;
}
#endif
