#include "Presentation/Gadget/BoarRadarPresentationData.h"
#include "Presentation/Gadget/BoarRadarPresentationMath.h"

FLinearColor UBoarRadarPresentationData::GetSignalColor(float Strength) const
{
	return FBoarRadarPresentationMath::EvaluateSignalColor(
		Strength, NormalColor, WarmColor, StrongColor, WarmStartStrength, WarmFullStrength, StrongFullStrength);
}
