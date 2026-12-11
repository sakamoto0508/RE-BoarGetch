#include "Item/HealPickup.h"

#include "REBoarGetch.h"
#include "Component/HealPickupPresentationComponent.h"
#include "Component/HealthComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/BoarPlayerCharacter.h"

namespace
{
	/** 吸い込み演出の長さに足す、破棄の安全策の余裕（秒、ゲーム時間）。通常は演出の終わりに先にDestroyされる。 */
	constexpr float CollectPresentationLifeSpanMargin = 0.5f;
}

AHealPickup::AHealPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	PickupCollision = CreateDefaultSubobject<USphereComponent>(TEXT("PickupCollision"));
	SetRootComponent(PickupCollision);
	// 既定の取得範囲（半径cm）。BP／配置側で調整する。
	PickupCollision->SetSphereRadius(80.0f);
	PickupCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupCollision->SetCollisionObjectType(ECC_WorldDynamic);
	PickupCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupCollision->SetGenerateOverlapEvents(true);

	// ピックアップはオーバーラップ開始で即時取得する。
	PickupCollision->OnComponentBeginOverlap.AddDynamic(this, &AHealPickup::OnPickupBeginOverlap);
	PickupCollision->OnComponentEndOverlap.AddDynamic(this, &AHealPickup::OnPickupEndOverlap);
}

AHealPickup* AHealPickup::SpawnDrop(UWorld* World, TSubclassOf<AHealPickup> PickupClass, const FVector& DropOrigin,
	const AActor* IgnoredActor)
{
	if (!World || !PickupClass)
		return nullptr;

	const AHealPickup* Defaults = PickupClass->GetDefaultObject<AHealPickup>();
	FVector Location = DropOrigin;

	// 空中や斜面で捕獲しても取れる高さに置くため、真下の地面から一定の高さへ揃える。
	// Visibilityで探すのは、Pawn（Boar・Player）と、Pawnだけを止める見えない進入防止壁を地面と誤らないため。
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HealPickupDropGround), false);
	if (IgnoredActor)
		Params.AddIgnoredActor(IgnoredActor);

	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, DropOrigin, DropOrigin - FVector(0, 0, Defaults->DropGroundSearchDistance),
		ECC_Visibility, Params))
	{
		Location = Hit.ImpactPoint + FVector(0, 0, Defaults->DropHeightAboveGround);
	}
	else
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[HealPickup] %s の下 %.0f cm 以内に地面が無いため、出現元に出します。"),
			*DropOrigin.ToCompactString(), Defaults->DropGroundSearchDistance);
	}

	FActorSpawnParameters Spawn;
	// 取得判定はPawnとのOverlapだけで、何も押し返さない。重なりを避けて位置をずらすと届かない所へ動く恐れがある。
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHealPickup* Pickup = World->SpawnActor<AHealPickup>(PickupClass, Location, FRotator::ZeroRotator, Spawn);
	if (!Pickup)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[HealPickup] %s の生成に失敗しました。"), *GetNameSafe(PickupClass));

	return Pickup;
}

AHealPickup* AHealPickup::SpawnHealPickupDrop(const UObject* WorldContextObject, TSubclassOf<AHealPickup> PickupClass,
	FVector DropOrigin, const AActor* IgnoredActor)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	return SpawnDrop(World, PickupClass, DropOrigin, IgnoredActor);
}

void AHealPickup::OnPickupBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	(void)OverlappedComponent;
	(void)OtherComp;
	(void)OtherBodyIndex;
	(void)bFromSweep;
	(void)SweepResult;

	ABoarPlayerCharacter* PlayerCharacter = Cast<ABoarPlayerCharacter>(OtherActor);
	if (PlayerCharacter == nullptr || bCollected)
		return;

	// 満タン等で取れなかった時は、離れずにいる間のHP変化（被弾）で取り直せるようにする。毎フレームの判定はしない。
	if (!TryCollect(PlayerCharacter))
		BeginWaiting(PlayerCharacter);
}

void AHealPickup::OnPickupEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	(void)OverlappedComponent;
	(void)OtherComp;
	(void)OtherBodyIndex;

	// Playerは複数のComponentで重なり得るので、Actorとしての重なりが無くなった時だけ待機を終える。
	if (OtherActor && OtherActor == WaitingPlayer.Get() && !PickupCollision->IsOverlappingActor(OtherActor))
		StopWaiting();
}

void AHealPickup::OnWaitingHealthChanged(float CurrentHealth, float MaxHealth)
{
	(void)CurrentHealth;
	(void)MaxHealth;

	// HP通知の途中で呼ばれるため、ここでのHealはHealthComponentが通知後に適用する（CanHealは変化後のHPで判定済み）。
	if (ABoarPlayerCharacter* Player = WaitingPlayer.Get())
		TryCollect(Player);
}

bool AHealPickup::TryCollect(ABoarPlayerCharacter* Player)
{
	UHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr;
	if (bCollected || !Health || !Health->CanHeal())
		return false;

	// 回復通知（HUD・購読先）から再入しても二重に回復しないよう、回復より先に取得済みにして判定を止める。
	bCollected = true;
	StopWaiting();
	PickupCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Health->Heal(static_cast<float>(HealAmount));
	// SEはPlayer側（AudioManager）で鳴らし、このActorのDestroyで途切れないようにする。
	Player->PlayPlayerSound(PickupSound);
	ReceiveCollected(Player);

	// 回復は上で確定済み。見た目はプレイヤーへ吸い込まれてから消え、演出Componentが終わりにDestroyする。
	// 演出が無い・進められない時はその場で消す。Tickが止まったままでも残り続けないよう寿命も付ける。
	UHealPickupPresentationComponent* Presentation = FindComponentByClass<UHealPickupPresentationComponent>();
	if (Presentation && Presentation->BeginCollect(Player))
	{
		SetLifeSpan(Presentation->GetCollectDuration() + CollectPresentationLifeSpanMargin);
		return true;
	}

	Destroy();
	return true;
}

void AHealPickup::BeginWaiting(ABoarPlayerCharacter* Player)
{
	UHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr;
	// 死亡済みは以後回復しないので待たない。
	if (!Health || Health->IsDead() || WaitingHealth.Get() == Health)
		return;

	StopWaiting();
	WaitingPlayer = Player;
	WaitingHealth = Health;
	Health->OnHealthChanged.AddUniqueDynamic(this, &AHealPickup::OnWaitingHealthChanged);
}

void AHealPickup::StopWaiting()
{
	if (UHealthComponent* Health = WaitingHealth.Get())
		Health->OnHealthChanged.RemoveDynamic(this, &AHealPickup::OnWaitingHealthChanged);

	WaitingHealth.Reset();
	WaitingPlayer.Reset();
}

void AHealPickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Stage終了などで消える時、Playerが残っていても購読を残さない。
	StopWaiting();
	Super::EndPlay(EndPlayReason);
}
