#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BoarInteractable.generated.h"

class APlayerController;

/** ロビー・施設の共通入力を受けるActorを識別します。BP派生先でも判定はC++が担当します。 */
UINTERFACE(meta = (CannotImplementInterfaceInBlueprint))
class REBOARGETCH_API UBoarInteractable : public UInterface
{
	GENERATED_BODY()
};

/** 重なっている施設の候補選択と、選択された施設での操作を分離します。 */
class REBOARGETCH_API IBoarInteractable
{
	GENERATED_BODY()

public:
	/** 距離比較の候補になるかを副作用なしで返します。実行時に拒否を通知する対象も候補に含められます。 */
	virtual bool CanInteract(const APlayerController* Controller) const = 0;

	/** 範囲・遷移状態などを再確認して実行します。拒否時も同じ入力を別の対象には渡しません。 */
	virtual void Interact(APlayerController* Controller) = 0;
};
