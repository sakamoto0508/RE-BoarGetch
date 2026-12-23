#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Capture/BoarCaptureConfirmationOwner.h"
#include "Capture/CaptureComponent.h"
#include "Core/BoarGadgetLoadoutInitializer.h"
#include "Core/BoarGadgetTrialGameMode.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Gadget/BoarRadarGadget.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "Stage/NetPracticeBoar.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

namespace
{
	/** 試用施設のGameModeを持つ使い捨てWorld。試用完了の保存は専用スロットへ書き、終了時に消します。 */
	struct FGadgetTrialWorld
	{
		UBoarGameInstance* Instance;
		UWorld* World;
		FString SlotName;

		FGadgetTrialWorld()
		{
			Instance = NewObject<UBoarGameInstance>(GEngine);
			SlotName = TEXT("REBoarGetch_GadgetTrial_") + FGuid::NewGuid().ToString();
			FindFProperty<FStrProperty>(UBoarGameInstance::StaticClass(), TEXT("SaveSlotName"))
				->SetPropertyValue_InContainer(Instance, SlotName);
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
		}

		~FGadgetTrialWorld()
		{
			if (World->HasBegunPlay())
				World->EndPlay(EEndPlayReason::Quit);

			Instance->Shutdown();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			UGameplayStatics::DeleteGameInSlot(SlotName, 0);
		}

		ABoarGadgetTrialGameMode* CreateTrial()
		{
			const FURL URL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarGadgetTrialGameMode"), TRAVEL_Absolute);
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			return World->GetAuthGameMode<ABoarGadgetTrialGameMode>();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetTrialLoadoutTest, "REBoarGetch.Spec.GadgetTrial.TemporaryLoadout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetTrialLoadoutTest::RunTest(const FString& Parameters)
{
	const int32 SlotCount = UGadgetComponent::GetGadgetSlotCount();
	if (!TestTrue(TEXT("Slot 1とSlot 2がある"), SlotCount >= 2))
		return false;

	const TSubclassOf<AGadgetBase> Saved = AGadgetBase::StaticClass();
	const TSubclassOf<AGadgetBase> Radar = ABoarRadarGadget::StaticClass();

	// 通常の装備（一時構成でない）は保存済みの並びをそのまま使う。
	{
		TArray<TSubclassOf<AGadgetBase>> Slots;
		Slots.Init(Saved, SlotCount);
		FBoarGadgetLoadoutContext Context;
		Context.TestGadgetSlots = {Radar};
		TestFalse(TEXT("一時構成でなければ置き換えない"), BoarGadgetLoadoutInitializer::ApplyTemporarySlots(Slots, Context));
		TestTrue(TEXT("保存済みの並びは変わらない"), Slots[0] == Saved && Slots[1] == Saved);
	}

	// 複数Slotの試用：要素0がSlot 1（初期選択）、要素1がSlot 2。残りは空にして保存済みの装備を混ぜない。
	{
		TArray<TSubclassOf<AGadgetBase>> Slots;
		Slots.Init(Saved, SlotCount);
		FBoarGadgetLoadoutContext Context;
		Context.bTemporary = true;
		Context.TestGadgetClass = Saved;
		Context.TestGadgetSlots = {Radar, Saved};
		TestTrue(TEXT("Slotごとの一時装備を置く"), BoarGadgetLoadoutInitializer::ApplyTemporarySlots(Slots, Context));
		TestEqual(TEXT("Slot数は変えない"), Slots.Num(), SlotCount);
		TestTrue(TEXT("Slot 1はレーダー"), Slots[0] == Radar);
		TestTrue(TEXT("Slot 2は2番目の試用ガジェット"), Slots[1] == Saved);
		for (int32 Index = 2; Index < SlotCount; ++Index)
			TestTrue(TEXT("残りのSlotは空"), Slots[Index] == nullptr);
	}

	// 単体の試用（既存のNet練習場）：TestGadgetClassだけをSlot 1へ置く従来の挙動。
	{
		TArray<TSubclassOf<AGadgetBase>> Slots;
		Slots.Init(Saved, SlotCount);
		FBoarGadgetLoadoutContext Context;
		Context.bTemporary = true;
		Context.TestGadgetClass = Radar;
		TestTrue(TEXT("単体の一時装備を置く"), BoarGadgetLoadoutInitializer::ApplyTemporarySlots(Slots, Context));
		TestTrue(TEXT("Slot 1だけに置く"), Slots[0] == Radar && Slots[1] == nullptr);
	}

	// 試用ガジェットが1つも無ければ何もしない（施設側の準備失敗として扱う）。
	{
		TArray<TSubclassOf<AGadgetBase>> Slots;
		Slots.Init(Saved, SlotCount);
		FBoarGadgetLoadoutContext Context;
		Context.bTemporary = true;
		Context.TestGadgetSlots = {nullptr};
		TestFalse(TEXT("空の設定では置き換えない"), BoarGadgetLoadoutInitializer::ApplyTemporarySlots(Slots, Context));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetTrialCaptureTest, "REBoarGetch.Spec.GadgetTrial.CaptureCompletion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetTrialCaptureTest::RunTest(const FString& Parameters)
{
	FGadgetTrialWorld Fixture;
	ABoarGadgetTrialGameMode* Mode = Fixture.CreateTrial();
	if (!TestNotNull(TEXT("試用施設のGameMode"), Mode))
		return false;

	TestTrue(TEXT("試用施設は一時装備"), Mode->bGadgetTest);
	TestTrue(TEXT("捕獲の確定先として見つかる"), IBoarCaptureConfirmationOwner::Find(Fixture.World) == Mode);
	TestTrue(TEXT("Stage進行が無いので捕獲を止めない"), ABoarGameMode::IsStageProgressAllowed(Mode));

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Cage = Fixture.World->SpawnActor<ACage>(FVector(500, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("試験用Cage"), Cage))
		return false;
	Cage->InitializeForStage();

	auto SpawnCaptured = [&](UClass* Class, FName Id) -> ABoarBase*
	{
		auto* Boar = Cast<ABoarBase>(Fixture.World->SpawnActor(Class, &FVector::ZeroVector, &FRotator::ZeroRotator, Spawn));
		if (!Boar)
			return nullptr;
		Boar->BoarUniqueId = Id;
		auto* Capture = Boar->FindComponentByClass<UCaptureComponent>();
		return Capture && Capture->Capture(nullptr) ? Boar : nullptr;
	};

	int32 Completions = 0;
	Mode->OnTrialCompleted.AddLambda([&Completions] { ++Completions; });

	// 捕獲演出の途中（確定待ち）では完了にしない。
	ABoarBase* Boar = SpawnCaptured(ABoarBase::StaticClass(), TEXT("GadgetTrial_Boar"));
	if (!TestNotNull(TEXT("捕獲状態のBoar"), Boar))
		return false;
	Mode->RegisterPendingCapture(Boar);
	TestTrue(TEXT("演出中は確定待ち"), Mode->IsCapturePending(Boar));
	TestFalse(TEXT("演出中は試用完了にしない"), Mode->IsTrialCompleted());
	TestFalse(TEXT("演出中は檻に入っていない"), Cage->IsBoarHoused(Boar));

	// 演出完了で収容が確定し、その時点で1回だけ試用完了になる。
	const TArray<TWeakObjectPtr<ABoarBase>> Batch{Boar};
	TestEqual(TEXT("演出完了で確定"), Mode->CompletePendingCaptures(Batch).Num(), 1);
	TestTrue(TEXT("試験用Cageへ収容"), Cage->IsBoarHoused(Boar));
	TestTrue(TEXT("収容確定で試用完了"), Mode->IsTrialCompleted());
	TestEqual(TEXT("完了通知は1回"), Completions, 1);

	// 同じ通知が重なっても同じBoarを二重に収容しない。
	TestEqual(TEXT("同じBoarは二重に確定しない"), Mode->CompletePendingCaptures(Batch).Num(), 0);
	Mode->ConfirmCaptureWithoutPresentation(Boar, true);
	TestEqual(TEXT("檻の収容数は1のまま"), Cage->GetCapturedBoarCount(), 1);

	// 2体目を収容しても完了通知は繰り返さない（1回の入場につき1度）。
	ABoarBase* Second = SpawnCaptured(ABoarBase::StaticClass(), TEXT("GadgetTrial_Second"));
	if (!TestNotNull(TEXT("2体目のBoar"), Second))
		return false;
	Mode->ConfirmCaptureWithoutPresentation(Second, true);
	TestTrue(TEXT("演出なしの捕獲は即時に収容"), Cage->IsBoarHoused(Second));
	TestEqual(TEXT("完了通知は繰り返さない"), Completions, 1);

	// 練習用Dummyは自前で復元するので、試用施設では確定待ちにも収容にもしない。
	ABoarBase* Dummy = SpawnCaptured(ANetPracticeBoar::StaticClass(), TEXT("GadgetTrial_Dummy"));
	if (!TestNotNull(TEXT("練習用Dummy"), Dummy))
		return false;
	Mode->RegisterPendingCapture(Dummy);
	TestFalse(TEXT("Dummyは確定待ちにしない"), Mode->IsCapturePending(Dummy));
	Mode->ConfirmCaptureWithoutPresentation(Dummy, true);
	TestFalse(TEXT("Dummyは収容しない"), Cage->IsBoarHoused(Dummy));

	// 破棄の通知では確定しない。
	ABoarBase* Discarded = SpawnCaptured(ABoarBase::StaticClass(), TEXT("GadgetTrial_Discarded"));
	if (!TestNotNull(TEXT("破棄するBoar"), Discarded))
		return false;
	Mode->RegisterPendingCapture(Discarded);
	Mode->DiscardPendingCapture(Discarded);
	TestFalse(TEXT("破棄で確定待ちから外れる"), Mode->IsCapturePending(Discarded));
	TestEqual(TEXT("破棄した捕獲は確定しない"), Mode->CompletePendingCaptures({TWeakObjectPtr<ABoarBase>(Discarded)}).Num(), 0);

	// 本編の進捗へは何も書かない。保存されるのは試用完了のIDだけ。
	TestEqual(TEXT("特別コインは増えない"), Fixture.Instance->GetSpecialCoinCount(), 0);
	TestTrue(TEXT("試用完了のIDを記録"), Fixture.Instance->IsTutorialCompleted(Mode->TrialCompletedId));
	return true;
}
#endif
