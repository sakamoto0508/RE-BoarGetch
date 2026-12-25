#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetSwitcher.h"
#include "BoarInputDeviceSwitcher.generated.h"

/**
 * 操作表記を、最後に使った入力機器のものだけ表示する部品です。1番目の子＝キーボード・マウス用、2番目の子＝ゲームパッド用。
 * 表記の文章と見た目は子の部品がWBPで持ちます。判定は UBoarUIInputSubsystem が全画面共通で行うため、画面ごとの処理は要りません。
 */
UCLASS(meta = (DisplayName = "Boar Input Device Switcher"))
class REBOARGETCH_API UBoarInputDeviceSwitcher : public UWidgetSwitcher
{
	GENERATED_BODY()

public:
	/** 指定した機器の表記へ切り替えます。その機器の子が無ければ今の表示を保ちます。 */
	void ShowDevice(bool bGamepad);

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

protected:
	virtual void OnWidgetRebuilt() override;

private:
	void StopListening();

	FDelegateHandle DeviceChangedHandle;
};
