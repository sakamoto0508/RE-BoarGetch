#include "Component/HealthComponent.h"
#include "Core/BoarGameMode.h"

// HPは被弾・回復・初期化でのみ変化するため、毎フレームの更新は不要。
UHealthComponent::UHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	InitializeHealth();
}

bool UHealthComponent::InitializeHealth()
{
	// 初期化の再実行を回復処理として使わない。明示的な回復・Resetとは責務を分ける。
	if (bHealthInitialized)
		return true;
	if (!FMath::IsFinite(MaxHealth) || MaxHealth <= 0.f)
		return false;

	ResetHealth();
	return true;
}

void UHealthComponent::TakeDamage(float DamageAmount)
{
	SubmitChange({EChange::Damage, DamageAmount});
}

void UHealthComponent::Heal(float HealAmount)
{
	SubmitChange({EChange::Heal, HealAmount});
}

void UHealthComponent::ResetHealth()
{
	SubmitChange({EChange::Reset, 0.f});
}

bool UHealthComponent::CanHeal() const
{
	// ApplyChangeのHeal拒否条件と同じ。差が出ると、消費したのに回復しない取得が起きる。
	return bHealthInitialized && !IsDead() && CurrentHealth <= MaxHealth && ABoarGameMode::IsStageProgressAllowed(this);
}

bool UHealthComponent::IsDead() const
{
	return CurrentHealth <= 0.0f;
}

void UHealthComponent::SubmitChange(FChange Change)
{
	if (bApplyingChanges)
	{
		DeferredChanges.Add(Change);
		return;
	}

	TGuardValue<bool> Applying(bApplyingChanges, true);
	ApplyChange(Change);
	// 通知が新しい要求を追加しても参照が無効化されないよう、1件ずつ値で渡します。
	for (int32 Index = 0; Index < DeferredChanges.Num() && IsValid(this) && !IsBeingDestroyed(); ++Index)
		ApplyChange(DeferredChanges[Index]);
	DeferredChanges.Reset();
}

void UHealthComponent::ApplyChange(FChange Change)
{
	if (Change.Kind == EChange::Reset)
	{
		bHealthInitialized = true;
		CurrentHealth = MaxHealth;
	}
	else
	{
		if (!ABoarGameMode::IsStageProgressAllowed(this) || Change.Amount <= 0.f || IsDead())
			return;
		const float Delta = Change.Kind == EChange::Damage ? -Change.Amount : Change.Amount;
		CurrentHealth = FMath::Clamp(CurrentHealth + Delta, 0.f, MaxHealth);
	}

	// 1回の致死遷移についてHUDへ0 HPを伝えてから死亡を通知します。購読側のResetはこの一組の後です。
	const bool bDied = Change.Kind == EChange::Damage && IsDead();
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
	if (bDied && IsValid(this) && !IsBeingDestroyed())
		OnDeath.Broadcast();
}
