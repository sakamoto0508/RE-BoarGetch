#pragma once

#include "CoreMinimal.h"

/**
 * プレイヤーがどのカメラゾーンにいるかを決める（README のカメラゾーンの章）。ただのデータと純粋な関数なので、World なしで
 * 規則をテストできる。ゾーンのサブシステムは、プレイヤーとフレームごとに、登録されたゾーン1つにつき候補を1つ作る。
 */
struct ACTIONCAMERAFRAMEWORKLEVEL_API FACFCameraZoneCandidate
{
	/** Zone Priority。高いほうが勝つ。 */
	int32 Priority = 0;
	/** 形のワールドでの体積（cm^3）。優先度が同じなら、小さい（より限定的な）ゾーンが勝つ。 */
	double Volume = 0.0;
	/**
	 * 最後の決め手（Component のパス名）。一意で、同じマップならどの実行でも同じ。コピーではなく参照
	 * （文字列をコピーすると毎フレーム確保が起きたため）。文字列は Resolve の呼び出しより長く生きていなければならない。
	 */
	FStringView StableKey;
	/** 点（Pawn）が形の中にある。 */
	bool bInside = false;
	/** 点が、形を Exit Margin 広げた中にある（今のゾーンにだけ使う）。 */
	bool bInsideWithMargin = false;
	/** この更新の前にプレイヤーが選んでいたゾーンか。 */
	bool bCurrent = false;
	/** Zone Enabled。無効なゾーンは選ばれない（Margin なしで、すぐに離れる）。 */
	bool bEnabled = true;
};

namespace ACFCameraZoneResolver
{
	/** 2つの体積を同じとみなす相対的な許容差（その場合は次の規則で決める）。 */
	inline constexpr double VolumeTolerance = 1.0e-6;

	/**
	 * 候補を選べるか: 有効で、形の中にあるか、（空間のヒステリシス）今のゾーンで、形を Exit Margin 広げた中にまだあるか。
	 * 入るときは Margin を使わない。
	 */
	ACTIONCAMERAFRAMEWORKLEVEL_API bool IsEligible(const FACFCameraZoneCandidate& Candidate);

	/**
	 * A が B に勝つか（どちらも選べるとき）。順序: 高い Priority、次に今のゾーン（同点なら、プレイヤーがいるゾーンから切り替えない）、
	 * 次に小さい体積、次に小さい StableKey。厳密な比較なので Beats(A, A) は false。
	 */
	ACTIONCAMERAFRAMEWORKLEVEL_API bool Beats(const FACFCameraZoneCandidate& A, const FACFCameraZoneCandidate& B);

	/** 選ばれた候補の位置。選べる候補が無ければ INDEX_NONE。Candidates の順序には関係しない。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API int32 Resolve(TConstArrayView<FACFCameraZoneCandidate> Candidates);
}

/** ゾーンの形の点判定（ワールド単位。Transform・回転・スケールを含む）。 */
namespace ACFCameraZoneGeometry
{
	/**
	 * Transform の下にある BoxExtent（半分の大きさ、スケール前）の箱を、ワールド単位で各面に Margin cm 広げたもの。スケールは
	 * 軸ごとに Extent に掛ける（負のスケールは正として扱う）。スケールが 0 の軸があれば、何も含まない。
	 */
	ACTIONCAMERAFRAMEWORKLEVEL_API bool BoxContains(const FTransform& Transform, const FVector& BoxExtent, const FVector& Point, double Margin);
	ACTIONCAMERAFRAMEWORKLEVEL_API double BoxVolume(const FTransform& Transform, const FVector& BoxExtent);

	/** Center を中心とする ScaledRadius（ワールド単位。USphereComponent::GetScaledSphereRadius と同じ）の球を Margin 広げたもの。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API bool SphereContains(const FVector& Center, double ScaledRadius, const FVector& Point, double Margin);
	ACTIONCAMERAFRAMEWORKLEVEL_API double SphereVolume(double ScaledRadius);
}
