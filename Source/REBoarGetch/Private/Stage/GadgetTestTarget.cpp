#include "Stage/GadgetTestTarget.h"

#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

namespace GadgetTestTarget
{
	/** 通常時と、当たった直後に表示するMaterial。 */
	const TCHAR* const IdleMaterialPath = TEXT("/Game/Art/Materials/Cage/M_Cage_Glow");
	const TCHAR* const HitMaterialPath = TEXT("/Game/Art/Materials/Cage/M_Cage_Yellow");
}

AGadgetTestTarget::AGadgetTestTarget()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Target"));
	SetRootComponent(Mesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cube"));
	Mesh->SetStaticMesh(Shape.Object);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(GadgetTestTarget::IdleMaterialPath);
	IdleMaterial = Mat.Object;
	Mesh->SetMaterial(0, IdleMaterial);

	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetGenerateOverlapEvents(true);
	Mesh->SetCanEverAffectNavigation(false);
}

void AGadgetTestTarget::ActivateByAttack_Implementation(AActor*, AActor*)
{
	// 命中するまでは追加のMaterialをロードせず、一度取得したら的が生きている間は再利用する。
	if (!HitMaterial)
		HitMaterial = LoadObject<UMaterialInterface>(nullptr, GadgetTestTarget::HitMaterialPath);
	Mesh->SetMaterial(0, HitMaterial);
	GetWorldTimerManager().SetTimer(ResetTimer, this, &AGadgetTestTarget::ResetColor, HitColorDuration, false);
}

void AGadgetTestTarget::ResetColor()
{
	Mesh->SetMaterial(0, IdleMaterial);
}

void AGadgetTestTarget::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ResetTimer);
	Super::EndPlay(Reason);
}
