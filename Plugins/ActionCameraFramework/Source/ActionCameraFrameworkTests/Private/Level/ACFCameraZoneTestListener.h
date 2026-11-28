#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACFCameraZoneComponent.h"
#include "GameFramework/PlayerController.h"
#include "ACFCameraZoneTestListener.generated.h"

/** テスト専用: Blueprint の結び付けと同じように UACFCameraZoneSubsystem::OnZoneChanged を受け取る。 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UACFCameraZoneTestListener : public UObject
{
	GENERATED_BODY()

public:
	/** 受け取った通知1つ。 */
	struct FCall
	{
		/** 通知の PlayerController。寿命は延ばさない。 */
		TWeakObjectPtr<APlayerController> PlayerController;
		/** 前のゾーン。 */
		TWeakObjectPtr<UACFCameraZoneComponent> Previous;
		/** 新しいゾーン。 */
		TWeakObjectPtr<UACFCameraZoneComponent> New;
	};
	/** 受け取った通知（順番どおり）。 */
	TArray<FCall> Calls;
	/** 任意の反応（Blueprint のような受け取り側からの再入の呼び出し）。 */
	TFunction<void(APlayerController*, UACFCameraZoneComponent*, UACFCameraZoneComponent*)> Callback;

	UFUNCTION()
	void OnZoneChanged(APlayerController* PlayerController, UACFCameraZoneComponent* PreviousZone, UACFCameraZoneComponent* NewZone)
	{
		Calls.Add({ PlayerController, PreviousZone, NewZone });
		if (Callback)
		{
			Callback(PlayerController, PreviousZone, NewZone);
		}
	}
};
