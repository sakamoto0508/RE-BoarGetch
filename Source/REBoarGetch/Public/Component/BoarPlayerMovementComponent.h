// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BoarPlayerMovementComponent.generated.h"


UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarPlayerMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual float GetGravityZ() const override;

	/** 落下中（Velocity.Z < 0）の重力倍率。GravityScaleに乗算します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Jumping / Falling", meta=(ClampMin="0.0"))
	float FallGravityMultiplier = 1.5f;

	/** 落下速度の上限（cm/s、正の値）。0で無効。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Jumping / Falling", meta=(ClampMin="0.0"))
	float MaxFallSpeed = 0.f;
};
