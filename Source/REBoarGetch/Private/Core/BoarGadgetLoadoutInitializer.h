#pragma once

#include "Core/BoarInitializationContext.h"

class UGadgetComponent;
class UWorld;

namespace BoarGadgetLoadoutInitializer
{
	FBoarGadgetLoadoutContext ResolveContext(UWorld* World);
	/**
	 * 試用施設の一時装備をSlots（Slot数分）へ置きます。一時構成でない、または試用ガジェットが無い場合は何もせずfalse。
	 * TestGadgetSlotsがあればSlotごとに、無ければTestGadgetClassをSlot 1だけに置き、残りは空にします。
	 */
	bool ApplyTemporarySlots(TArray<TSubclassOf<AGadgetBase>>& Slots, const FBoarGadgetLoadoutContext& Context);
	bool Initialize(UGadgetComponent* Component, const FBoarGadgetLoadoutContext& Context);
}
