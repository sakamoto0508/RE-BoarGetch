#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ReentryTestProbe.generated.h"

class AActor;

/** 動的Delegateから同期的に再入する購読先を再現するテスト用オブジェクト。 */
UCLASS()
class UReentryTestProbe : public UObject
{
	GENERATED_BODY()

public:
	/** HP変更通知中にテストが呼ぶ処理。 */
	TFunction<void(float)> OnHealth;
	/** 死亡通知中にテストが呼ぶ処理。 */
	TFunction<void()> OnDeath;
	/** Actor破棄通知中にテストが呼ぶ処理。 */
	TFunction<void()> OnDestroyed;

	UFUNCTION()
	void HandleHealth(float CurrentHealth, float MaxHealth) { if (OnHealth) OnHealth(CurrentHealth); }
	UFUNCTION()
	void HandleDeath() { if (OnDeath) OnDeath(); }
	UFUNCTION()
	void HandleDestroyed(AActor* Actor) { if (OnDestroyed) OnDestroyed(); }
};
