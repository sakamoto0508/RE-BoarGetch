#include "Component/BoarPlayerMovementComponent.h"

float UBoarPlayerMovementComponent::GetGravityZ() const
{
	const float BaseGravityZ = Super::GetGravityZ();
	if (IsFalling() && Velocity.Z < 0.f)
	{
		return BaseGravityZ * FallGravityMultiplier;
	}
	return BaseGravityZ;
}
