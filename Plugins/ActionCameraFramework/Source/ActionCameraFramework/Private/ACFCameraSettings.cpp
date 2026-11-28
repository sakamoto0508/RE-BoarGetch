#include "ACFCameraSettings.h"
#include "ACFCameraOutputModifier.h"

UACFCameraSettings::UACFCameraSettings()
{
	OutputModifierClass = UACFCameraOutputModifier::StaticClass();
}

TSubclassOf<UACFCameraOutputModifier> UACFCameraSettings::ResolveOutputModifierClass() const
{
	// 付けるときに最大1回だけ読み込む（最初の要求・Controller の変化）。毎フレームは読み込まない。
	if (UClass* Loaded = OutputModifierClass.LoadSynchronous())
	{
		return Loaded;
	}
	return UACFCameraOutputModifier::StaticClass();
}
