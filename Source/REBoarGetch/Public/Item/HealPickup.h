#pragma once

#include "CoreMinimal.h"
#include "Item/PickupBase.h"
#include "HealPickup.generated.h"

class ABoarPlayerCharacter;
class UHealthComponent;
class USphereComponent;
class UPrimitiveComponent;
struct FHitResult;

/**
 * プレイヤーが接触するとHPを回復し、その後消滅するピックアップActorです。
 * 回復できない間（満タン等）は消費せずに残り、接触中にHPが変わったら取得を再判定します。
 * 見た目の出現・待機・吸い込みは子のUHealPickupPresentationComponentが担当し、あれば吸い込みを終えてから消えます。
 */
UCLASS()
class REBOARGETCH_API AHealPickup : public APickupBase
{
	GENERATED_BODY()

	friend class FBoarHealPickupTest;
	friend struct FHealPickupPresentationTestAccess;

public:
	/** 取得判定Collisionを生成し、接触Callbackを登録します。 */
	AHealPickup();

	/**
	 * DropOriginの真下の地面からクラス既定の高さへ回復アイテムを出します。出す側（捕獲など）に依存しません。
	 * 地面が見つからなければDropOriginへ出します（捕獲できた地点＝プレイヤーが届いた地点なので取得可能とみなす）。
	 * IgnoredActorは地面判定から除外するActor（捕獲したBoar等）。PickupClassが無効ならnullptrを返します。
	 */
	static AHealPickup* SpawnDrop(UWorld* World, TSubclassOf<AHealPickup> PickupClass, const FVector& DropOrigin,
		const AActor* IgnoredActor = nullptr);

	/** SpawnDropのBlueprint・Python用の窓口（確認用の撮影やデバッグで捕獲を経ずに出すため）。挙動はSpawnDropと同じです。 */
	UFUNCTION(BlueprintCallable, Category = "Pickup", meta = (WorldContext = "WorldContextObject", DisplayName = "Spawn Heal Pickup Drop"))
	static AHealPickup* SpawnHealPickupDrop(const UObject* WorldContextObject, TSubclassOf<AHealPickup> PickupClass, FVector DropOrigin,
		const AActor* IgnoredActor);

protected:
	/** 待機中のHP変化購読を解除します。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * 回復が成立した直後、吸い込み演出（UHealPickupPresentationComponent）の開始前に呼ばれる演出用のイベントです。
	 * このActorは吸い込み後すぐ消えるので、追加のVFXはワールドの位置か Player へ付けて出してください。満タン等で回復しなかった時は呼ばれません。
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup", meta = (DisplayName = "On Heal Pickup Collected"))
	void ReceiveCollected(ABoarPlayerCharacter* Player);

private:
	/** プレイヤー接触時に取得を試み、回復できなければ接触中のHP変化を待ちます。 */
	UFUNCTION()
	void OnPickupBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** 待機中のプレイヤーが離れたら待機を終えます。 */
	UFUNCTION()
	void OnPickupEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	/** 接触中プレイヤーのHPが変わった時（被弾後など）に取得を再判定します。 */
	UFUNCTION()
	void OnWaitingHealthChanged(float CurrentHealth, float MaxHealth);

	virtual bool TryCommitPickup(ABoarPlayerCharacter& Player) override;
	virtual void OnPickupSucceeded(ABoarPlayerCharacter& Player) override;
	virtual void DisablePickupCollision() override;

	/** Playerが離れるまで、そのHP変化で取得を再判定します。 */
	void BeginWaiting(ABoarPlayerCharacter* Player);
	void StopWaiting();

	/** 取得判定用の当たり判定です。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> PickupCollision;

	/** 取得時に回復するHP量（整数）。最大HPを超える分は捨てられます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup", meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	int32 HealAmount = 1;

	/** 出現時、地面からActor原点までの高さ（cm）。原点はMeshの中心に置く前提です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup|Drop", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm"))
	float DropHeightAboveGround = 55.0f;

	/** 出現時に地面を探す、出現元から下向きの距離（cm）。これより下に地面が無ければ出現元にそのまま出します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup|Drop", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm"))
	float DropGroundSearchDistance = 600.0f;

	/** 取得時に取得位置で鳴らすSEです。未設定なら無音です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup|Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<class USoundBase> PickupSound;

	/** 満タン等で取得を見送り、接触したままのプレイヤーのHP。購読の解除先で、寿命は延ばしません。 */
	TWeakObjectPtr<UHealthComponent> WaitingHealth;
	/** WaitingHealthの持ち主。再判定でこのプレイヤーに回復させます。 */
	TWeakObjectPtr<ABoarPlayerCharacter> WaitingPlayer;
};
