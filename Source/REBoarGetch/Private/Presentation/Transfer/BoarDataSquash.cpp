#include "Presentation/Transfer/BoarDataSquash.h"

#include "Components/MeshComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

FVector FBoarDataSquashCurves::Squash(const FBoarDataSquashShape& Shape, const FBoarTweenSettings& SquashTween,
	const FBoarTweenSettings& CompressTween, float Age)
{
	if (Age <= 0.f)
		return FVector::OneVector;

	if (Age < SquashTween.Duration)
	{
		// Backなどで進みが0～1の外へ出ても、そのまま伸び・行き過ぎとして使う。
		const float A = SquashTween.Evaluate(Age);
		const float Width = FMath::Lerp(1.f, Shape.Bulge, A);
		return FVector(Width, Width, FMath::Lerp(1.f, Shape.SquashedHeight, A));
	}

	const float A = CompressTween.Evaluate(Age - SquashTween.Duration);
	const float Width = FMath::Lerp(Shape.Bulge, Shape.CompressedSize, A);
	return FVector(Width, Width, FMath::Lerp(Shape.SquashedHeight, Shape.CompressedSize, A));
}

FVector FBoarDataSquashCurves::Expand(const FBoarDataSquashShape& Shape, const FBoarTweenSettings& DecompressTween,
	const FBoarTweenSettings& UnsquashTween, float Age)
{
	if (Age <= 0.f)
		return FVector(Shape.CompressedSize);

	if (Age < DecompressTween.Duration)
	{
		const float A = DecompressTween.Evaluate(Age);
		const float Width = FMath::Lerp(Shape.CompressedSize, Shape.Bulge, A);
		return FVector(Width, Width, FMath::Lerp(Shape.CompressedSize, Shape.SquashedHeight, A));
	}

	const float A = UnsquashTween.Evaluate(Age - DecompressTween.Duration);
	const float Width = FMath::Lerp(Shape.Bulge, 1.f, A);
	return FVector(Width, Width, FMath::Lerp(Shape.SquashedHeight, 1.f, A));
}

float FBoarDataSquashCurves::Glow(const FBoarDataSquashShape& Shape, float CompressedAlpha)
{
	return FMath::Lerp(1.f, Shape.CompressedGlow, FMath::Clamp(CompressedAlpha, 0.f, 1.f));
}

void FBoarDataSquashRig::Attach(const TArray<UMeshComponent*>& Proxies, const FVector& Pivot)
{
	if (IsAttached())
		return;

	AActor* Owner = nullptr;
	for (const UMeshComponent* Proxy : Proxies)
	{
		if (IsValid(Proxy) && Proxy->GetOwner())
		{
			Owner = Proxy->GetOwner();
			break;
		}
	}

	if (!Owner)
		return;

	Root = NewObject<USceneComponent>(Owner, NAME_None, RF_Transient);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	Root->SetWorldLocationAndRotation(Pivot, FQuat::Identity);

	for (UMeshComponent* Proxy : Proxies)
	{
		if (IsValid(Proxy))
		{
			Proxy->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
		}
	}
}

void FBoarDataSquashRig::SetScale(const FVector& Scale)
{
	if (IsAttached())
	{
		Root->SetWorldScale3D(Scale.ComponentMax(FVector(FBoarDataSquashCurves::MinScale)));
	}
}

void FBoarDataSquashRig::Release()
{
	if (IsValid(Root))
	{
		Root->DestroyComponent();
	}

	Root = nullptr;
}
