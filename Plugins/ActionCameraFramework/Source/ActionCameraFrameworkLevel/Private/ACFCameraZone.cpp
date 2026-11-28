#include "ACFCameraZone.h"
#include "ACFCameraZoneComponent.h"
#include "Components/BoxComponent.h"

AACFCameraZone::AACFCameraZone()
{
	PrimaryActorTick.bCanEverTick = false;

	// Box はゾーンの形を表すだけ。Collision も Overlap イベントも使わず（ゾーンのサブシステムが Pawn の位置で判定する）、
	// ゲーム中は表示しない。Editor ではワイヤーの箱で描く。
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(500.f, 500.f, 300.f));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCanEverAffectNavigation(false);
	Box->SetHiddenInGame(true);
	Box->ShapeColor = FColor(80, 200, 255);
	RootComponent = Box;

	Zone = CreateDefaultSubobject<UACFCameraZoneComponent>(TEXT("Zone"));
}
