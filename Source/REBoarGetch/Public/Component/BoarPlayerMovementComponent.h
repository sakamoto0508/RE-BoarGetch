#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BoarPlayerMovementComponent.generated.h"

/** プレイヤーの落下時に、標準のCharacterMovementの重力に設定倍率を適用する。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarPlayerMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual float GetGravityZ() const override;

	/** 落下中（Velocity.Z < 0）の重力倍率。GravityScaleに乗算します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Jumping / Falling", meta=(ClampMin="0.0"))
	float FallGravityMultiplier = 1.5f;
};
