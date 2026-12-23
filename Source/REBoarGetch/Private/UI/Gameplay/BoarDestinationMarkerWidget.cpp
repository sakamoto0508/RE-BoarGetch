#include "UI/Gameplay/BoarDestinationMarkerWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SceneComponent.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** 正規化した向き。長さが無くて決まらないときは下。 */
	FVector2D NormalizeOrDown(const FVector2D& Direction)
	{
		return Direction.IsNearlyZero(UE_KINDA_SMALL_NUMBER) ? FVector2D(0.0, 1.0) : Direction.GetSafeNormal();
	}

	/** 原点から指定の向きへ進み、中心が原点の長方形の縁に当たる点。 */
	FVector2D HitCenteredRect(const FVector2D& Direction, const FVector2D& HalfSize)
	{
		const double X = FMath::Abs(Direction.X) > UE_KINDA_SMALL_NUMBER ? HalfSize.X / FMath::Abs(Direction.X) : UE_BIG_NUMBER;
		const double Y = FMath::Abs(Direction.Y) > UE_KINDA_SMALL_NUMBER ? HalfSize.Y / FMath::Abs(Direction.Y) : UE_BIG_NUMBER;
		return Direction * FMath::Min(X, Y);
	}
}

void UBoarDestinationMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 最初の位置の計算が済むまで、画面左上などに一瞬表示しない。
	MarkerBody->SetVisibility(ESlateVisibility::Hidden);
	MarkerArrow->SetVisibility(ESlateVisibility::Hidden);
	SetVisibility(Anchor.IsValid() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UBoarDestinationMarkerWidget::SetDestination(USceneComponent* InAnchor, const FText& Label)
{
	Anchor = InAnchor;
	if (MarkerLabel)
		MarkerLabel->SetText(Label);
	SetVisibility(InAnchor ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

FVector2D UBoarDestinationMarkerWidget::GetScreenDirection(const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Target, bool& bOutInFront)
{
	const FVector Local = ViewRotation.UnrotateVector(Target - ViewLocation);
	bOutInFront = Local.X > UE_KINDA_SMALL_NUMBER;
	return FVector2D(Local.Y, -Local.Z);
}

FBoarMarkerPlacement UBoarDestinationMarkerWidget::ComputePlacement(bool bInFront, const FVector2D& Projected, const FVector2D& BehindDirection,
	const FVector2D& ViewSize, const FBoarMarkerLayout& Layout)
{
	const FVector2D Half = Layout.BodySize * 0.5;
	const FMargin& Pad = Layout.ScreenPadding;
	const FVector2D Min = FVector2D(Pad.Left, Pad.Top) + Half;
	// 小さい画面で余白が画面を超えても、範囲が裏返らないようにする。
	const FVector2D Max = FVector2D::Max(Min, ViewSize - FVector2D(Pad.Right, Pad.Bottom) - Half);
	const FVector2D Middle = (Min + Max) * 0.5;

	// 前方なら本体の下端（ピンの先）を目的地へ合わせる。後方の投影は左右・上下が反転して使えないため、向きだけから十分遠い点を作る。
	FVector2D Target = Projected;
	if (!bInFront)
	{
		// 真後ろで向きが決まらないときは下を指す（振り返る方向として自然な既定）。
		const FVector2D Direction = NormalizeOrDown(BehindDirection);
		Target = Middle + Direction * (ViewSize.X + ViewSize.Y);
	}
	const FVector2D Desired = Target - FVector2D(0.0, Half.Y);

	FBoarMarkerPlacement Placement;
	Placement.Center = Desired;
	if (Desired.X < Min.X || Desired.X > Max.X || Desired.Y < Min.Y || Desired.Y > Max.Y)
		Placement.Center = Middle + HitCenteredRect(Desired - Middle, (Max - Min) * 0.5);

	// 左上の目的の表示とは重ねず、近い方（右か下）へ逃がす。
	const FVector2D Overlap = Layout.ReservedTopLeft + Half - Placement.Center;
	if (Overlap.X > 0.0 && Overlap.Y > 0.0)
	{
		if (Overlap.X < Overlap.Y && Layout.ReservedTopLeft.X + Half.X <= Max.X)
			Placement.Center.X += Overlap.X;
		else
			Placement.Center.Y += Overlap.Y;
	}

	Placement.bNeedsArrow = !Placement.Center.Equals(Desired, 1.0);
	if (Placement.bNeedsArrow)
	{
		const FVector2D Direction = NormalizeOrDown(Target - Placement.Center);
		Placement.ArrowCenter = Placement.Center + HitCenteredRect(Direction, Half + FVector2D(Layout.ArrowGap));
		Placement.ArrowAngle = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	}
	return Placement;
}

void UBoarDestinationMarkerWidget::ApplyPlacement(const FBoarMarkerPlacement& Placement)
{
	if (UCanvasPanelSlot* BodySlot = Cast<UCanvasPanelSlot>(MarkerBody->Slot))
		BodySlot->SetPosition(Placement.Center);
	MarkerBody->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (Placement.bNeedsArrow)
	{
		if (UCanvasPanelSlot* ArrowSlot = Cast<UCanvasPanelSlot>(MarkerArrow->Slot))
			ArrowSlot->SetPosition(Placement.ArrowCenter);
		MarkerArrow->SetRenderTransformAngle(Placement.ArrowAngle);
	}
	MarkerArrow->SetVisibility(Placement.bNeedsArrow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UBoarDestinationMarkerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 操作するPlayerがいないWorld（Editorでの撮影）では、外から渡された位置のまま動かさない。
	APlayerController* PC = GetOwningPlayer();
	if (!PC || MyGeometry.GetLocalSize().IsNearlyZero())
		return;

	const USceneComponent* Target = Anchor.Get();
	if (!Target)
	{
		// 施設が先に破棄された。古い位置を指し続けない。
		SetDestination(nullptr, FText::GetEmpty());
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

	bool bInFront = false;
	const FVector Location = Target->GetComponentLocation();
	const FVector2D Direction = GetScreenDirection(ViewLocation, ViewRotation, Location, bInFront);
	FVector2D Projected = FVector2D::ZeroVector;
	bInFront = bInFront && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Location, Projected, true);
	ApplyPlacement(ComputePlacement(bInFront, Projected, Direction, FVector2D(MyGeometry.GetLocalSize()), Layout));
}
