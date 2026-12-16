#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PickupBase.generated.h"

class ABoarPlayerCharacter;

/** 接触と再試行を同じ入口で受け、取得の確定と成功通知を一度だけ行います。 */
UCLASS(Abstract)
class REBOARGETCH_API APickupBase : public AActor
{
	GENERATED_BODY()

public:
	/** 取得が確定済みか（吸い込み演出の途中もtrue）。外から「まだ拾える状態か」を確かめるための読み取り専用の窓口です。 */
	bool IsPickupCollected() const { return HasCollected(); }

protected:
	/** 効果の適用中や取得後の再入は拒否します。成功通知で自身が破棄される場合があります。 */
	bool AttemptPickup(AActor* Collector);

	/** 保存済みの場合にも通知を出さず取得を確定し、判定を止めます。 */
	void MarkCollected();
	bool HasCollected() const { return State == EState::Collected; }

private:
	/** falseなら取得を確定せず、次の接触や再試行を許可します。 */
	virtual bool TryCommitPickup(ABoarPlayerCharacter& Player) PURE_VIRTUAL(APickupBase::TryCommitPickup, return false;);
	/** 取得判定を停止した後で、固有の通知と演出を開始します。 */
	virtual void OnPickupSucceeded(ABoarPlayerCharacter& Player) PURE_VIRTUAL(APickupBase::OnPickupSucceeded, );
	/** 通常はActor全体を停止します。取得判定だけを止める場合は派生側で指定します。 */
	virtual void DisablePickupCollision();

	/** 効果適用中の同期通知を、新たな取得要求と区別します。 */
	enum class EState : uint8 { Available, Applying, Collected };
	/** このActorの取得状態。永続化は各アイテムの進行管理側が担当します。 */
	EState State = EState::Available;
};
