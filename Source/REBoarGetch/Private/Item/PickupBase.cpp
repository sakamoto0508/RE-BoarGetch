#include "Item/PickupBase.h"

#include "Player/BoarPlayerCharacter.h"

bool APickupBase::AttemptPickup(AActor* Collector)
{
	if (State != EState::Available || !IsValid(this) || IsActorBeingDestroyed() || !IsValid(Collector))
		return false;

	ABoarPlayerCharacter* Player = Cast<ABoarPlayerCharacter>(Collector);
	if (!Player || Player->IsActorBeingDestroyed())
		return false;

	// 登録処理自体が同期通知を起こし得るため、派生処理に入る前から再入を拒否する。
	State = EState::Applying;
	if (!TryCommitPickup(*Player))
	{
		State = EState::Available;
		return false;
	}

	MarkCollected();
	if (IsValid(this) && !IsActorBeingDestroyed())
		OnPickupSucceeded(*Player);
	return true;
}

void APickupBase::MarkCollected()
{
	// 判定を止めるとEndOverlapが同期発火するため、その時点で取得済みにしておく。
	State = EState::Collected;
	if (IsValid(this) && !IsActorBeingDestroyed())
		DisablePickupCollision();
}

void APickupBase::DisablePickupCollision()
{
	SetActorEnableCollision(false);
}
