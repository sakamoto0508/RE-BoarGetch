#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

/** 現在HPと最大HPを購読先へ通知するデリゲート型です。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHealthChangedSignature, float, CurrentHealth, float, MaxHealth);
/** HPが0へ到達したことを購読先へ通知するデリゲート型です。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeathSignature);

/** 所有ActorのHPを管理し、HP変化と死亡を通知する。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Tickを使用しないHP管理Componentの初期状態を構築します。 */
	UHealthComponent();
	/** 初回は最大HPを検証し、現在HPを設定して通知します。無効な最大HPならfalse。初期化済みの場合は状態を保ちtrueを返します。 */
	bool InitializeHealth();
	bool IsHealthInitialized() const { return bHealthInitialized; }

	/** 正の量をHPから引きます。致死時はHP変更、死亡の順に通知します。通知中のHP変更要求は通知後に順番に適用します。 */
	UFUNCTION(BlueprintCallable, Category="Health")
	void TakeDamage(float DamageAmount);

	/** 正の回復量を最大HPまで加算して通知します。ステージ進行停止中と死亡済みのActorでは無視します。 */
	UFUNCTION(BlueprintCallable, Category="Health")
	void Heal(float HealAmount);

	/** 今Healを呼べばHPが増えるかを返します。初期化前・死亡・満タン・ステージ進行停止中はfalse。
	 * HPを変更しないため、回復アイテムのような「回復できる時だけ消費する」判定に使います。 */
	UFUNCTION(BlueprintPure, Category="Health")
	bool CanHeal() const;

	/** 現在HPを最大値へ戻し、次の致死ダメージで再び死亡を通知できるようにします。通知中は適用を遅らせます。 */
	UFUNCTION(BlueprintCallable, Category="Health")
	void ResetHealth();

	/** 死亡状態かどうかを返します。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const;

	/** 現在 HP を返します。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetCurrentHealth() const { return CurrentHealth; }

	/** 最大 HP を返します。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	/** HP変化通知イベントです。 UI 更新に使いやすくしてあります。 */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnHealthChangedSignature OnHealthChanged;

	/** 死亡通知イベントです。 */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDeathSignature OnDeath;

protected:
	/** 現在HPを最大HPで初期化し、初期値を購読先へ通知します。 */
	virtual void BeginPlay() override;

private:
	/** 開始HPを初期化済みか。 */
	bool bHealthInitialized = false;
	/** 最大 HP です（プレイヤー仕様に合わせて5スタック想定）。BP で調整できるようにしています。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health", meta = (AllowPrivateAccess = "true", ClampMin = "1.0"))
	float MaxHealth = 5.0f;

	/** 現在 HP です。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Health", meta = (AllowPrivateAccess = "true"))
	float CurrentHealth = 5.0f;

	/** 通知の途中で受け取ったHP変更を元の呼び出し順に適用するための種別。 */
	enum class EChange : uint8 { Damage, Heal, Reset };

	/** HP変更要求。ダメージと回復の量はHP単位です。 */
	struct FChange
	{
		/** HPを変更する操作。 */
		EChange Kind;
		/** ダメージまたは回復の正の量。Resetには使いません。 */
		float Amount;
	};

	/** 実際のHP更新と通知を行います。外部通知中の要求はSubmitChangeが保留します。 */
	void ApplyChange(FChange Change);
	/** 通知が始まっていれば保留し、外側の呼び出しで処理します。 */
	void SubmitChange(FChange Change);

	/** 外側のHP更新が通知と再入要求の適用を担当しているか。 */
	bool bApplyingChanges = false;
	/** 外部通知中に受け取った要求。HPと死亡の通知が揃ってから適用します。 */
	TArray<FChange> DeferredChanges;
};
