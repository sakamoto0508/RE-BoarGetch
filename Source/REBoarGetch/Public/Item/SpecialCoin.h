#pragma once

#include "CoreMinimal.h"
#include "Item/PickupBase.h"
#include "SpecialCoin.generated.h"

class USphereComponent;
class UPrimitiveComponent;

/** ステージIDとコインIDで取得状態を保存する特別コインの基底Actorです。 */
UCLASS(Blueprintable)
class REBOARGETCH_API ASpecialCoin : public APickupBase
{
	GENERATED_BODY()

public:
	/** 取得判定のSphereだけをC++で持ち、見た目・演出は派生BPのComponentで構成します。 */
	ASpecialCoin();

	/** 進行データで特別コインを識別するID。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Coin")
	FName SpecialCoinId;

	/**
	 * Player接触等から呼びます。保存済み/今回取得済みの重複取得は拒否します。
	 * 成立時はRunへの記録と取得済み状態を先に確定し、Collisionを外してから演出側へ通知します。
	 * 演出の担当（OnCollectPresentationRequestedの購読者）がいなければ、その場で非表示にします。
	 */
	UFUNCTION(BlueprintCallable, Category = "Coin")
	bool TryCollect(AActor* Collector);

	/** このActorで取得が成立済み、または保存済みで出現させていないか。 */
	UFUNCTION(BlueprintPure, Category = "Coin")
	bool IsCollected() const { return HasCollected(); }

	/**
	 * 取得成立の直後に1回だけ通知します（Gameplayの確定後。演出の成否は取得に影響しません）。
	 * 購読者は取得演出を再生し、最後にActorを非表示にする責任を持ちます。購読者がいなければTryCollectが即座に非表示にします。
	 */
	FSimpleMulticastDelegate& OnCollectPresentationRequested() { return CollectPresentationRequested; }

	/**
	 * 見た目だけの演出用コインとして初期化します（初回Clear報酬の降下演出など）。SpawnActorDeferredの後、FinishSpawningの前に呼びます。
	 * 取得判定のCollision・保存済みによる非表示・Runへの記録を行わず、取得の確定はGameModeが別途行います。
	 */
	void InitializePresentationOnly() { bPresentationOnly = true; }

	/** 演出用コインか。 */
	bool IsPresentationOnly() const { return bPresentationOnly; }

	/**
	 * 演出用コインで、通常取得と同じ取得演出（発光・星・SE・縮小）だけを1回再生します。Runへの記録・保存はしません。
	 * 演出の担当がいなければ即座に非表示にします。通常のコインでは何もしません。
	 */
	void PlayPresentationCollect();

protected:
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Coin")
	void OnCoinCollected();

	/**
	 * Playerとの接触を検出する取得判定（半径はBPのDetailsで調整、cm）。
	 * 見た目のMeshの形や浮遊とは独立させ、取得しやすさが見た目の変更で変わらないようにします。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Coin")
	TObjectPtr<USphereComponent> CollectTrigger;

private:
	/** 取得判定への接触。判定・重複防止はTryCollectに任せます。 */
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	                               int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	virtual bool TryCommitPickup(ABoarPlayerCharacter& Player) override;
	virtual void OnPickupSucceeded(ABoarPlayerCharacter& Player) override;

	/** 取得演出を演出Componentへ依頼します。担当がいなければ即座に非表示にします。 */
	void RequestCollectPresentation();

	/** 見た目だけの演出用コインか（InitializePresentationOnlyで設定）。 */
	bool bPresentationOnly = false;

	/** 取得成立の演出通知。購読者（演出Component）がActorの非表示まで担当します。 */
	FSimpleMulticastDelegate CollectPresentationRequested;
};
