#pragma once

#include "CoreMinimal.h"

/**
 * 逃走先の探索に使うNavMeshへの問い合わせです。FBoarEscapePlannerはこれらだけを通してNavMeshを見るため、
 * 実際のゲームではNavigationSystemに、テストでは平面・壁だけの簡単な地形に差し替えられます。
 */
class REBOARGETCH_API IBoarEscapeNavQuery
{
public:
	virtual ~IBoarEscapeNavQuery() = default;

	/** PointをNavMesh上へ投影します。投影できなければfalseです。 */
	virtual bool ProjectPoint(const FVector& Point, FVector& OutLocation) const = 0;

	/** StartからEndへNavMesh上を直線で進めるか調べます。壁・NavMesh端に当たったらtrueで、当たった位置を返します。 */
	virtual bool Raycast(const FVector& Start, const FVector& End, FVector& OutHitLocation) const = 0;

	/** Originから半径Radius以内の到達可能な地点を1つ選びます。見つからなければfalseです。 */
	virtual bool RandomReachablePoint(const FVector& Origin, float Radius, FVector& OutLocation) const = 0;

	/** StartからEndまでNavMesh上の経路が最後までつながっているか調べます（途中までの経路はfalse）。 */
	virtual bool HasPath(const FVector& Start, const FVector& End) const = 0;
};

/**
 * 逃走先の探索（候補方向の生成・評価・逃走先の選択）です。WorldもActorも持たず、位置・向き・距離は引数で受け取ります。
 * いつ・どの探索を使うか（方向維持中の延長・再評価・障害物復帰）と、切り返しの開始はEscape Task・ABoarBaseが決めます。
 */
class REBOARGETCH_API FBoarEscapePlanner
{
public:
	/** Playerを認識していないとき、維持方向を優先させるために脅威を置く距離（cm、維持方向の真後ろ）。 */
	static constexpr float VirtualThreatDistance = 100.0f;

	/**
	 * プレイヤーから離れる逃走先を探します。真後ろから左右交互に広げた方向を順に試し、
	 * NavMesh端で現在地付近へ投影された候補（MinEscapeDistance未満）や、プレイヤーへ近づく候補は除きます。
	 * どの方向も使えない（角に追い込まれた）ときは、周囲の到達可能地点からプレイヤーから最も遠いものを選びます。
	 * Forward：プレイヤーと重なっているときに抜ける向き。EscapeDistance：逃走先までの距離（0以下なら探さない）。
	 */
	static bool FindEscapeLocation(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation, const FVector& Forward,
	                               const FVector& ThreatLocation, float EscapeDistance, float MinEscapeDistance,
	                               float MinEscapeDistanceRatio, FVector& OutLocation);

	/** StartからDirectionへNavMesh上を直線で進める距離（最大Length）です。壁・NavMesh端に当たったら少し手前で止めます。 */
	static float GetClearDistance(const IBoarEscapeNavQuery& Nav, const FVector& Start, const FVector& Direction, float Length);

	/**
	 * 維持方向へ次の直進区間の逃走先を延長します。小さな方向修正（±20°）だけを許し、
	 * NavMesh上の直線でMinimumDistance以上進めなければ失敗（＝直進できない）です。
	 */
	static bool FindLocationAlongHeading(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation, const FVector& Heading,
	                                     float Length, float MinimumDistance, FVector& OutLocation);

	/**
	 * 維持方向へ直進できないとき、到達可能（NavMesh上を直線でMinimumDistance以上進める）な別方向を探します。
	 * プレイヤーから離れる方向を最優先し、開けている方向・今の向きに近い方向を次に評価します（ScoreOpenDirection）。
	 */
	static bool FindOpenDirection(const IBoarEscapeNavQuery& Nav, const FVector& BoarLocation, const FVector& Heading,
	                              const FVector& ThreatLocation, float Length, float MinimumDistance,
	                              FVector& OutDirection, FVector& OutLocation);

	/** 別方向の評価値です。プレイヤーから離れる(1.0) ＞ 開けている(0.8、ClearRatio＝進める距離の割合) ＞ 今の向きに近い(0.3)。 */
	static float ScoreOpenDirection(const FVector& Direction, const FVector& AwayDirection, float ClearRatio,
	                                const FVector& Heading);

	/** 評価に使う脅威の位置です。プレイヤーを認識していなければ、維持方向の真後ろに置きます（維持方向に近い方向を優先させる）。 */
	static FVector GetScoreThreatLocation(const FVector* ThreatLocation, const FVector& BoarLocation, const FVector& Heading);
};
