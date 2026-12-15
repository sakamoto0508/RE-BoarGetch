#include "Item/SpecialCoin.h"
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
	// 演出用は保存済みかに関係なく表示し、Playerと重なっても取得判定を行わない（付与はGameModeが確定済み）。
	if (bPresentationOnly)
	{
		CollectTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Super::BeginPlay();
		return;
	}

	// 保存済みの判定をSuper（ComponentのBeginPlay）より先に行い、演出Componentが待機演出を始めるか判断できるようにする。
	const UBoarGameInstance* Instance = GetGameInstance<UBoarGameInstance>();
	const UBoarSaveGame* Save = Instance ? Instance->GetProgress() : nullptr;
	if (Save && Save->SpecialCoinIds.Contains(SpecialCoinId))
	{
		SetActorHiddenInGame(true);
		MarkCollected();
	}

	Super::BeginPlay();
	if (!IsCollected())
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
	return AttemptPickup(Collector);
}

bool ASpecialCoin::TryCommitPickup(ABoarPlayerCharacter& Player)
{
	// 重複IDや終了後の拒否はRunを所有するGameModeに任せる。
	ABoarGameMode* Mode = GetWorld()->GetAuthGameMode<ABoarGameMode>();
	return !bPresentationOnly && IsValid(Mode) && Mode->RecordSpecialCoin(SpecialCoinId);
}

void ASpecialCoin::OnPickupSucceeded(ABoarPlayerCharacter& Player)
{
	RequestCollectPresentation();
	if (IsValid(this) && !IsActorBeingDestroyed())
		OnCoinCollected();
}

void ASpecialCoin::PlayPresentationCollect()
{
	// 取得の記録はしない。二重に呼ばれても演出は1回だけにする。OnCoinCollected（Gameplayの取得通知）は出さない。
	if (!bPresentationOnly || IsCollected())
		return;

	MarkCollected();
	RequestCollectPresentation();
}

void ASpecialCoin::RequestCollectPresentation()
{
	// 演出の担当がいれば消えるまで任せ、いなければ従来どおり即座に隠す（演出未設定でも取得の見た目が残らない）。
	if (CollectPresentationRequested.IsBound())
	{
		CollectPresentationRequested.Broadcast();
	}
	else
	{
		SetActorHiddenInGame(true);
	}
}
