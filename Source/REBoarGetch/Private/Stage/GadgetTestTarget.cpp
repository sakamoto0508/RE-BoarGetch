#include "Stage/GadgetTestTarget.h"

#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Stage/BoarFacilityVisualSettings.h"
#include "TimerManager.h"

AGadgetTestTarget::AGadgetTestTarget()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Target"));
	SetRootComponent(Mesh);

	const auto* Visuals = GetDefault<UBoarFacilityVisualSettings>();
	Mesh->SetStaticMesh(Visuals->DefaultShape.LoadSynchronous());
	IdleMaterial = Visuals->TargetIdle.LoadSynchronous();
	// 命中時の同期ロードを避け、Cook時にも既定の的から参照を辿れるようにする。
	HitMaterial = Visuals->TargetHit.LoadSynchronous();
	Mesh->SetMaterial(0, IdleMaterial);

	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetGenerateOverlapEvents(true);
	Mesh->SetCanEverAffectNavigation(false);
}

void AGadgetTestTarget::ActivateByAttack_Implementation(AActor*, AActor*)
{
	// 未設定や表示時間ゼロのときは通常色を保ち、復元されない色変更を防ぐ。
	if (!IsValid(HitMaterial) || HitColorDuration <= 0.f)
		return;
	// BPや配置先で差し替えた通常色を保持する。連続命中時には命中色を退避しない。
	if (!GetWorldTimerManager().TimerExists(ResetTimer))
		IdleMaterial = Mesh->GetMaterial(0);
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
