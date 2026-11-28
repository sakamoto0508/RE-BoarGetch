#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACFTransitionTypes.h"
#include "ACFTransitionTestListener.generated.h"

/** テスト専用: Blueprint の結び付けと同じように UACFTransitionSubsystem::OnTransitionEvent を受け取る（Dynamic Delegate）。 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UACFTransitionTestListener : public UObject
{
	GENERATED_BODY()

public:
	TFunction<void(FACFTransitionHandle, EACFTransitionEvent)> Callback;

	UFUNCTION()
	void OnTransitionEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event)
	{
		if (Callback)
		{
			Callback(Handle, Event);
		}
	}
};
