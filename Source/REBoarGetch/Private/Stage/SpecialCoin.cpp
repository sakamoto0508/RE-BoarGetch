#include "Stage/SpecialCoin.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "BoarGameInstance.h"
#include "BoarSaveGame.h"
#include "Core/BoarGameMode.h"
#include "Player/BoarPlayerCharacter.h"
#include "Engine/World.h"

namespace SpecialCoin
{
	/** 取得判定の初期半径（cm）。BP_SpecialCoinのDetailsで調整します。 */
	constexpr float DefaultTriggerRadius = 60.f;
}

ASpecialCoin::ASpecialCoin()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CoinRoot")));

	// Pawnとの重なりだけを拾う。見た目のMeshにはCollisionを持たせない前提。
	CollectTrigger = CreateDefaultSubobject<USphereComponent>(TEXT("CollectTrigger"));
	CollectTrigger->SetupAttachment(GetRootComponent());
	CollectTrigger->InitSphereRadius(SpecialCoin::DefaultTriggerRadius);
	CollectTrigger->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
	CollectTrigger->SetGenerateOverlapEvents(true);
	CollectTrigger->SetCanEverAffectNavigation(false);
}

void ASpecialCoin::BeginPlay()
{
	// 保存済みの判定をSuper（ComponentのBeginPlay）より先に行い、演出Componentが待機演出を始めるか判断できるようにする。
	const UBoarGameInstance* Instance = GetGameInstance<UBoarGameInstance>();
	const UBoarSaveGame* Save = Instance ? Instance->GetProgress() : nullptr;
	if (Save && Save->SpecialCoinIds.Contains(SpecialCoinId))
	{
		bCollected = true;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
	}

	Super::BeginPlay();
	if (!bCollected)
	{
		CollectTrigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &ASpecialCoin::HandleTriggerBeginOverlap);
	}
}

void ASpecialCoin::HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
                                             UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
                                             const FHitResult& SweepResult)
{
	TryCollect(OtherActor);
}

bool ASpecialCoin::TryCollect(AActor* Collector)
{
	// 演出を隠す前にRunへの登録を確定する。重複IDや終了後の取得を見た目側で判断しない。
	ABoarGameMode* Mode = GetWorld()->GetAuthGameMode<ABoarGameMode>();
	if (bCollected || !Cast<ABoarPlayerCharacter>(Collector) || !Mode || !Mode->RecordSpecialCoin(SpecialCoinId))
		return false;

	// 取得済みを通知より先に立てる。通知中に同じフレームの別Overlapが来ても、ここで弾かれて二重に記録・演出しない。
	bCollected = true;
	SetActorEnableCollision(false);

	// 演出の担当がいれば消えるまで任せ、いなければ従来どおり即座に隠す（演出未設定でも取得の見た目が残らない）。
	if (CollectPresentationRequested.IsBound())
	{
		CollectPresentationRequested.Broadcast();
	}
	else
	{
		SetActorHiddenInGame(true);
	}
	OnCoinCollected();
	return true;
}
