#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarRadarWaveformWidget.generated.h"

class UBoarRadarPresentationData;

/** 頭上の波形HUDに渡す、1フレーム分の表示状態です。値はすべて演出側（UBoarRadarPresentationComponent）が決めます。 */
struct FBoarRadarWaveformState
{
	/** 表示用に平滑化した探知強度（0〜1）。 */
	float Strength = 0.0f;
	/** ビープと同時の発光（1→0へ減衰）。 */
	float Flash = 0.0f;
	/** 波形の位相（端末画面と共通）。 */
	float Phase = 0.0f;
};

/**
 * プレイヤーの頭上に出す波形型の探知HUDです。画面全体に置いた透明なWidgetの上に、基準点を投影した位置へパネルを直接描きます。
 * 投影は描画のたびに行うため、カメラの更新より前に位置を決めるときの1フレーム遅れが出ず、DPI Scaleも二重に掛かりません。
 * 探知・距離・角度は扱わず、渡された強度・発光・位相と調整値（DataAsset）から見た目だけを決めます。
 */
UCLASS()
class REBOARGETCH_API UBoarRadarWaveformWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 色・大きさなどの調整値を設定します（nullptrならC++の既定値）。 */
	void SetPresentationData(const UBoarRadarPresentationData* InData);

	/** 頭上の基準点（ワールド座標、パネルの下端の中心）を設定します。 */
	void SetAnchorWorldLocation(const FVector& InLocation) { AnchorWorldLocation = InLocation; }

	/** プレイヤー本体の位置（Capsuleの中心）。頭上だけが画面の上へ出たとき、本体が画面内かを見るのに使います。 */
	void SetBodyWorldLocation(const FVector& InLocation) { BodyWorldLocation = InLocation; }

	/** 今のフレームの表示状態を設定します。 */
	void SetWaveformState(const FBoarRadarWaveformState& InState) { WaveformState = InState; }

	/** 最後に描いたフレームで画面内に描いたか（カメラ背面・画面外ならfalse）。 */
	bool WasDrawnLastPaint() const { return bDrawnLastPaint; }

	/** 最後に描いたパネルの下端の中心（Widget内の座標）。 */
	FVector2D GetLastPanelPosition() const { return LastPanelPosition; }

	/**
	 * 基準点を画面へ投影し、パネルの下端の中心（Widget内の座標）を返します。
	 * カメラの背面、またはパネルが画面外（Marginを含む）に出る場合はfalseです。
	 */
	bool ResolvePanelPosition(const FVector2D& ViewSize, FVector2D& OutPosition) const;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	const UBoarRadarPresentationData& GetData() const;

	UPROPERTY(Transient)
	TObjectPtr<const UBoarRadarPresentationData> PresentationData;

	FVector AnchorWorldLocation = FVector::ZeroVector;
	FVector BodyWorldLocation = FVector::ZeroVector;
	FBoarRadarWaveformState WaveformState;

	mutable bool bDrawnLastPaint = false;
	mutable FVector2D LastPanelPosition = FVector2D::ZeroVector;
	/** 波形の点列（描画のたびに作り直さないよう再利用します）。 */
	mutable TArray<FVector2f> WavePoints;
};
