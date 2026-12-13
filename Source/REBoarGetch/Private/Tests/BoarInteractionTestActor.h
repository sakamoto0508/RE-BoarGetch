#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/BoarInteractable.h"
#include "BoarInteractionTestActor.generated.h"

/** 既存施設を継承せず、共通入力の委譲と同期再入を検証するテスト専用Actorです。 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class ABoarInteractionTestActor : public AActor, public IBoarInteractable
{
	GENERATED_BODY()

public:
	virtual bool IsEditorOnly() const override { return true; }

	/** 距離比較の候補として受け付けるかをテストから切り替えます。 */
	bool bAvailable = true;
	/** 操作が実行された回数です。 */
	int32 Calls = 0;
	/** 操作中に再入や破棄を発生させるテスト用の通知先です。 */
	TFunction<void()> OnInteraction;

	virtual bool CanInteract(const APlayerController* Controller) const override
	{
		return bAvailable && IsValid(Controller);
	}

	virtual void Interact(APlayerController* Controller) override
	{
		if (!CanInteract(Controller))
			return;
		++Calls;
		if (OnInteraction)
			OnInteraction();
	}
};

/** 単独のテストWorldでも、リモート操作のPawnが施設を起動しないことを検証します。 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class ABoarRemoteInteractionTestController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual bool IsEditorOnly() const override { return true; }
	virtual bool IsLocalController() const override { return false; }
};
