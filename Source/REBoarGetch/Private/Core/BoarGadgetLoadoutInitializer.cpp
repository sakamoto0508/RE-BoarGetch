#include "Core/BoarGadgetLoadoutInitializer.h"
#include "Gadget/GadgetComponent.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarFacilityGameMode.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Engine/World.h"

FBoarGadgetLoadoutContext BoarGadgetLoadoutInitializer::ResolveContext(UWorld* World)
{
	// Stageと施設の違いはここでContextへ変換し、装備ComponentへMode依存を持ち込まない。
	FBoarGadgetLoadoutContext Context;

	if (!World)
		return Context;

	const auto* Instance = World->GetGameInstance<UBoarGameInstance>();
	Context.Progress = Instance ? Instance->GetSubsystem<UBoarGadgetSubsystem>() : nullptr;
	const auto* Facility = World->GetAuthGameMode<ABoarFacilityGameMode>();
	Context.bTemporary = Facility && Facility->bGadgetTest;

	if (Context.bTemporary)
	{
		Context.TestGadgetClass = Facility->TestGadgetClass;
		Context.TestGadgetSlots = Facility->TestGadgetSlots;
	}

	return Context;
}

bool BoarGadgetLoadoutInitializer::ApplyTemporarySlots(TArray<TSubclassOf<AGadgetBase>>& Slots, const FBoarGadgetLoadoutContext& Context)
{
	if (!Context.bTemporary)
		return false;

	const int32 SlotCount = UGadgetComponent::GetGadgetSlotCount();
	const bool bHasSlots = Context.TestGadgetSlots.ContainsByPredicate([](const TSubclassOf<AGadgetBase>& Class) { return Class != nullptr; });
	if (!bHasSlots && !Context.TestGadgetClass)
		return false;

	// 試用施設は試す対象だけを並べる。保存済みの装備が混ざると、Slotの順番が施設の案内と食い違うため空にしてから置く。
	Slots.Init(nullptr, SlotCount);
	if (!bHasSlots)
	{
		Slots[0] = Context.TestGadgetClass;
		return true;
	}

	for (int32 Index = 0; Index < FMath::Min(SlotCount, Context.TestGadgetSlots.Num()); ++Index)
		Slots[Index] = Context.TestGadgetSlots[Index];

	return true;
}

bool BoarGadgetLoadoutInitializer::Initialize(UGadgetComponent* Component, const FBoarGadgetLoadoutContext& Context)
{
	// テスト施設の強制装備は一時配列だけを上書きし、通常の保存済みLoadoutは変更しない。
	if (!Component)
		return false;
	if (Component->IsLoadoutInitialized())
		return true;

	TArray<TSubclassOf<AGadgetBase>> Slots = Component->GetDefaultGadgetSlots();
	Slots.SetNum(UGadgetComponent::GetGadgetSlotCount());

	if (Context.Progress)
		Context.Progress->RestoreSavedLoadout(Slots);

	ApplyTemporarySlots(Slots, Context);

	return Component->InitializeResolvedLoadout(Slots, Context.Progress, Context.bTemporary);
}
