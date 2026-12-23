#include "UI/Gameplay/BoarRadarWaveformWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "GameFramework/PlayerController.h"
#include "Presentation/Gadget/BoarRadarPresentationData.h"
#include "Presentation/Gadget/BoarRadarPresentationMath.h"
#include "Rendering/DrawElements.h"

namespace BoarRadarWaveform
{
	/** 波形1本の点の数。パネル幅に対して十分なめらかに見える数です。 */
	constexpr int32 PointCount = 64;
}

void UBoarRadarWaveformWidget::SetPresentationData(const UBoarRadarPresentationData* InData)
{
	PresentationData = InData;
}

const UBoarRadarPresentationData& UBoarRadarWaveformWidget::GetData() const
{
	return PresentationData ? *PresentationData : *GetDefault<UBoarRadarPresentationData>();
}

void UBoarRadarWaveformWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 位置も中身も毎フレーム変わるため、描画結果をキャッシュさせない。入力は受けない装飾。
	ForceVolatile(true);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UBoarRadarWaveformWidget::ResolvePanelPosition(const FVector2D& ViewSize, FVector2D& OutPosition) const
{
	// Widget座標（DPI Scale適用済み）へ直接投影する。カメラの背面ならfalseが返る。
	FVector2D Position;
	const APlayerController* PC = GetOwningPlayer();
	if (!PC || !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, AnchorWorldLocation, Position, false))
		return false;

	// 左右・下へ少しでも出たら隠す（端へ寄せて方向を示す表示はしない）。
	const UBoarRadarPresentationData& Data = GetData();
	const FVector2D Half(Data.WaveformSize.X * 0.5, Data.WaveformSize.Y);
	const double Margin = Data.ScreenEdgeMargin;
	if (Position.X - Half.X < -Margin || Position.X + Half.X > ViewSize.X + Margin || Position.Y > ViewSize.Y + Margin)
		return false;

	// 上へ出たのが頭上だけ（ジャンプでカメラより先に上がった等）なら、本体が画面内の間は上端に留める。
	if (Position.Y - Half.Y < -Margin)
	{
		if (!Data.bKeepOnScreenTop)
			return false;
		FVector2D Body;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, BodyWorldLocation, Body, false) ||
			Body.X < 0.0 || Body.X > ViewSize.X || Body.Y < 0.0 || Body.Y > ViewSize.Y)
			return false;
		Position.Y = Half.Y - Margin;
	}

	OutPosition = Position;
	return true;
}

int32 UBoarRadarWaveformWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FVector2D Bottom;
	bDrawnLastPaint = ResolvePanelPosition(FVector2D(AllottedGeometry.GetLocalSize()), Bottom);
	if (!bDrawnLastPaint)
		return Layer;
	LastPanelPosition = Bottom;

	const UBoarRadarPresentationData& Data = GetData();
	const float Strength = FMath::Clamp(WaveformState.Strength, 0.0f, 1.0f);
	const float Flash = FMath::Clamp(WaveformState.Flash, 0.0f, 1.0f);
	const FVector2f Size(Data.WaveformSize);
	const FVector2f TopLeft(Bottom.X - Size.X * 0.5f, Bottom.Y - Size.Y);
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;

	// 背景：暗い半透明のパネル。発光の瞬間だけ信号色をわずかに混ぜる。
	const FLinearColor SignalColor = Data.GetSignalColor(Strength);
	FLinearColor Background = FMath::Lerp(Data.BackgroundColor, SignalColor, Flash * Data.HUDFlashGlow * 0.35f);
	Background.A = FMath::Clamp(Data.BackgroundColor.A + Flash * Data.HUDFlashGlow * 0.25f, 0.0f, 1.0f) * Opacity;
	const FSlateRoundedBoxBrush BackgroundBrush(FLinearColor::White, Data.CornerRadius);
	FSlateDrawElement::MakeBox(OutDrawElements, ++Layer,
		AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft)),
		&BackgroundBrush, ESlateDrawEffect::None, Background);

	// 波形の点列。パネルの左右に少し余白を取り、縦は中心から振幅ぶん動かす。
	const float PadX = FMath::Min(8.0f, Size.X * 0.08f);
	const float HalfHeight = Size.Y * 0.5f;
	const float Amplitude = FMath::Lerp(Data.MinAmplitude, Data.MaxAmplitude, Strength);
	WavePoints.Reset(BoarRadarWaveform::PointCount);
	for (int32 i = 0; i < BoarRadarWaveform::PointCount; ++i)
	{
		const float U = static_cast<float>(i) / (BoarRadarWaveform::PointCount - 1);
		const float Y = FBoarRadarPresentationMath::EvaluateWave(U, WaveformState.Phase, Amplitude, Data.WaveCycles);
		WavePoints.Emplace(TopLeft.X + PadX + U * (Size.X - 2.0f * PadX), TopLeft.Y + HalfHeight - Y * HalfHeight * 0.9f);
	}

	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();
	const float Brightness = FMath::Lerp(Data.IdleBrightness, 1.0f, Strength);

	// 基準線（ごく薄く）。
	if (Data.BaselineOpacity > 0.0f)
	{
		FLinearColor Baseline = SignalColor;
		Baseline.A = Data.BaselineOpacity * Brightness * Opacity;
		TArray<FVector2f> Line = { FVector2f(TopLeft.X + PadX, TopLeft.Y + HalfHeight), FVector2f(TopLeft.X + Size.X - PadX, TopLeft.Y + HalfHeight) };
		FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Paint, MoveTemp(Line), ESlateDrawEffect::None, Baseline, true, 1.0f);
	}

	// にじみ（太く薄い線）→ 本体（細く明るい線）の順に重ね、発光の瞬間は線を白へ寄せる。
	if (Data.GlowThickness > 0.0f)
	{
		FLinearColor Glow = SignalColor;
		Glow.A = FMath::Clamp(Data.GlowOpacity * Brightness + Flash * Data.HUDFlashGlow, 0.0f, 1.0f) * Opacity;
		FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Paint, WavePoints, ESlateDrawEffect::None, Glow, true, Data.GlowThickness);
	}

	FLinearColor Core = FMath::Lerp(SignalColor, FLinearColor::White, Flash * Data.HUDFlashWhiten);
	Core.A = FMath::Clamp(Brightness + Flash, 0.0f, 1.0f) * Opacity;
	FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Paint, WavePoints, ESlateDrawEffect::None, Core, true, Data.LineThickness);

	return Layer;
}
