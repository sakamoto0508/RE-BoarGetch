#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarDestinationMarkerWidget.generated.h"

class USceneComponent;
class UTextBlock;

/** 目的地マーカーの画面上の置き方。 */
struct FBoarMarkerPlacement
{
	/** マーカー本体の中心（Widget座標）。 */
	FVector2D Center = FVector2D::ZeroVector;
	/** 目的地をそのまま指せず、方向の矢印が要るか（画面外・カメラの後ろ・ほかのHUDを避けた）。 */
	bool bNeedsArrow = false;
	/** 矢印の中心（Widget座標）と向き（度。右が0、下が90）。 */
	FVector2D ArrowCenter = FVector2D::ZeroVector;
	float ArrowAngle = 0.f;
};

/** 目的地マーカーを置ける範囲の設定（Widget座標。1920×1080基準）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarMarkerLayout
{
	GENERATED_BODY()

	/** マーカー本体の大きさ。画面端やほかのHUDとの重なりの判定に使います。WBPの本体と同じ値にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker")
	FVector2D BodySize = FVector2D(240.f, 150.f);

	/** 本体と画面端の間に空ける余白（矢印の分を含む）。下は字幕・装備の表示を避ける分も含めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker")
	FMargin ScreenPadding = FMargin(70.f, 65.f, 70.f, 260.f);

	/** 左上の目的の表示が使う範囲（画面の左上からの幅・高さ）。本体を重ねません。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker")
	FVector2D ReservedTopLeft = FVector2D(710.f, 225.f);

	/** 本体の縁から矢印の中心までの距離。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Marker", meta = (ClampMin = "0"))
	float ArrowGap = 34.f;
};

/**
 * 目的地の施設を指す画面上のマーカーです（アイコン・施設名・画面外の方向）。
 * どこへ案内するかは決めず、渡されたSceneComponentの位置を指すだけです。位置は施設のBP側で調整します。
 * 表示中だけ毎フレーム位置を更新し、目的地が無い・破棄された間は自身を隠します（隠れたWidgetはTickされません）。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarDestinationMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 案内する位置と施設名を設定します。Anchorがnullptrなら消します。 */
	void SetDestination(USceneComponent* InAnchor, const FText& Label);

	/**
	 * マーカーを置く位置を計算します（Worldを使わない）。
	 * @param bInFront 目的地がカメラの前方にあるか。前方ならProjected、後方ならBehindDirectionを使います。
	 * @param Projected 目的地の投影位置（Widget座標。画面外でもよい）。
	 * @param BehindDirection 後方にあるときの画面上の方向（右がX、下がY）。
	 */
	static FBoarMarkerPlacement ComputePlacement(bool bInFront, const FVector2D& Projected, const FVector2D& BehindDirection,
		const FVector2D& ViewSize, const FBoarMarkerLayout& Layout);

	/** カメラから見た目的地の方向を、画面の右・下の向きへ直します。前方にあればOutInFrontがtrueです。 */
	static FVector2D GetScreenDirection(const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Target, bool& bOutInFront);

	/** 計算した位置を部品へ反映します。 */
	void ApplyPlacement(const FBoarMarkerPlacement& Placement);

	const FBoarMarkerLayout& GetMarkerLayout() const { return Layout; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Destination Marker")
	FBoarMarkerLayout Layout;

	/** マーカー本体（アイコンと施設名）。CanvasPanelに中心揃えで置きます。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> MarkerBody;

	/** 目的地の方向を示す矢印。右向きの画像をCanvasPanelに中心揃えで置きます。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> MarkerArrow;

	/** 施設名。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MarkerLabel;

private:
	/** 案内する位置。施設の寿命は延ばしません。 */
	TWeakObjectPtr<USceneComponent> Anchor;
};
