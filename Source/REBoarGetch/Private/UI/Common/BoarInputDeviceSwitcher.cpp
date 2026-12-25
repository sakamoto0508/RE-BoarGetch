#include "UI/Common/BoarInputDeviceSwitcher.h"

#include "Engine/GameInstance.h"
#include "UI/Common/BoarUIInput.h"

void UBoarInputDeviceSwitcher::ShowDevice(bool bGamepad)
{
	const int32 Index = bGamepad ? 1 : 0;
	if (Index < GetNumWidgets())
		SetActiveWidgetIndex(Index);
}

void UBoarInputDeviceSwitcher::OnWidgetRebuilt()
{
	Super::OnWidgetRebuilt();
	StopListening();

	// DesignerにはGameInstanceが無いため、Designerで選んだ子がそのまま表示される。
	const UGameInstance* GameInstance = IsDesignTime() ? nullptr : GetGameInstance();
	if (UBoarUIInputSubsystem* Input = GameInstance ? GameInstance->GetSubsystem<UBoarUIInputSubsystem>() : nullptr)
	{
		DeviceChangedHandle = Input->OnInputDeviceChanged.AddUObject(this, &UBoarInputDeviceSwitcher::ShowDevice);
		ShowDevice(Input->IsUsingGamepad());
	}
}

void UBoarInputDeviceSwitcher::ReleaseSlateResources(bool bReleaseChildren)
{
	StopListening();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UBoarInputDeviceSwitcher::StopListening()
{
	if (!DeviceChangedHandle.IsValid())
		return;

	const UGameInstance* GameInstance = GetGameInstance();
	if (UBoarUIInputSubsystem* Input = GameInstance ? GameInstance->GetSubsystem<UBoarUIInputSubsystem>() : nullptr)
		Input->OnInputDeviceChanged.Remove(DeviceChangedHandle);
	DeviceChangedHandle.Reset();
}

#if WITH_EDITOR
const FText UBoarInputDeviceSwitcher::GetPaletteCategory()
{
	return NSLOCTEXT("BoarInputDisplay", "PaletteCategory", "Boar UI");
}
#endif
