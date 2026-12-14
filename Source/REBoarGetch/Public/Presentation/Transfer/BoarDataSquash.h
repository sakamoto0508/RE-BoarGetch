#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/BoarEase.h"
#include "BoarDataSquash.generated.h"

class UMeshComponent;
class USceneComponent;

/** 潰れた「データ」の形（グリッドの輪郭を潰す・圧縮する・そこから戻すときの大きさ）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarDataSquashShape
{
	GENERATED_BODY()

	/** 潰れきったときの高さの倍率（元の高さに対して）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Squash", meta = (ClampMin = "0.001", ClampMax = "1"))
	float SquashedHeight = .06f;

	/** 潰れきったときの横幅の倍率（潰れて横に膨らむ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Squash", meta = (ClampMin = "0.1"))
	float Bulge = 1.35f;

	/** 圧縮しきったときの大きさの倍率（縦横とも。データの塊の大きさ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Squash", meta = (ClampMin = "0.001", ClampMax = "1"))
	float CompressedSize = .04f;

	/** 潰れていく中心の高さ（足元0～頭1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Squash", meta = (ClampMin = "0", ClampMax = "1"))
	float PivotHeight = .5f;

	/** 圧縮しきったときの輪郭の明るさ（GlowAmount、元の大きさでは1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Squash", meta = (ClampMin = "1"))
	float CompressedGlow = 3.f;
};

/** 潰れ・圧縮（消える側）と、その逆の展開・復元（現れる側）の大きさの式。WorldもActorも使わない。 */
struct REBOARGETCH_API FBoarDataSquashCurves
{
	/** Scaleを0にしない下限（0だと変換が壊れる）。 */
	static constexpr float MinScale = .001f;

	/**
	 * 消える側：潰れ始めからAge秒の倍率（X・Y＝横、Z＝縦）。Squashの間に縦が SquashedHeight へ潰れて横が Bulge へ膨らみ、
	 * 続くCompressの間に縦横とも CompressedSize へ縮む。Age<0 は元の大きさ。
	 */
	static FVector Squash(const FBoarDataSquashShape& Shape, const FBoarTweenSettings& SquashTween, const FBoarTweenSettings& CompressTween,
		float Age);

	/**
	 * 現れる側（Squashの逆）：展開の開始からAge秒の倍率。Decompressの間にデータの塊（CompressedSize）から横へ Bulge まで広がり
	 * 縦は SquashedHeight まで戻り、続くUnsquashの間に元の大きさへ戻る（OutBackなら少し伸びてから戻る）。Age<0 はデータの塊の大きさ。
	 */
	static FVector Expand(const FBoarDataSquashShape& Shape, const FBoarTweenSettings& DecompressTween, const FBoarTweenSettings& UnsquashTween,
		float Age);

	/** 圧縮の度合い（0＝元の大きさ～1＝データの塊）に応じた輪郭の明るさ。 */
	static float Glow(const FBoarDataSquashShape& Shape, float CompressedAlpha);
};

/**
 * 代理Meshをまとめて潰すための親（潰れる中心に置くScene Component）。所有者のUPROPERTYに置いてGCから守ります。
 * 代理Meshの見た目の位置は変えずに付け替え、親のScaleだけで潰し・戻します。
 */
USTRUCT()
struct REBOARGETCH_API FBoarDataSquashRig
{
	GENERATED_BODY()

	/** Proxiesを Pivot（ワールド座標）に置いた親へ付け替えます。既に付け替え済みなら何もしません。親はProxiesの最初の所有Actorに作ります。 */
	void Attach(const TArray<UMeshComponent*>& Proxies, const FVector& Pivot);

	/** 親のScaleを変えます（MinScale未満は丸める）。付け替え前は何もしません。 */
	void SetScale(const FVector& Scale);

	/** 親を破棄します（付けた代理Meshは所有者が先に破棄します）。何度呼んでもよい。 */
	void Release();

	bool IsAttached() const { return IsValid(Root); }

private:
	/** 変形中の基準となるシーンコンポーネントへの参照。 */
	UPROPERTY()
	TObjectPtr<USceneComponent> Root;
};
