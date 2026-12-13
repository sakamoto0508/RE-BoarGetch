#if WITH_DEV_AUTOMATION_TESTS
#include "BoarInteractionTestActor.h"
#include "Archive/BoarArchiveTerminal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapInfo.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerController.h"
#include "Stage/StageEntrance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarFacilityInteractionTest, "REBoarGetch.Spec.Interaction.Facility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarFacilityInteractionTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ACharacter>();
	auto* NearTarget = World->SpawnActor<ABoarInteractionTestActor>();
	auto* FarTarget = World->SpawnActor<ABoarInteractionTestActor>();
	auto* Decoration = World->SpawnActor<AActor>();
	if (!PC || !Player || !NearTarget || !FarTarget || !Decoration)
		return false;

	// GameModeやViewportがないため、通常のログイン時と同じローカル指定を明示する。
	PC->SetAsLocalPlayerController();
	TestTrue(TEXT("検証用Controllerはローカル"), PC->IsLocalController());
	// UI生成を伴うPossessは避け、実際のPawnのOverlapとControllerの入力経路を通す。
	PC->SetPawn(Player);
	Player->Controller = PC;
	// 物理TickのないテストWorldなので、接触ペアだけをUEのOverlap配列へ登録する。
	auto* Capsule = Player->GetCapsuleComponent();
	Capsule->SetGenerateOverlapEvents(true);
	auto AddTrigger = [Capsule](AActor* Actor, double X)
	{
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(FVector(150.0));
		Box->SetCollisionProfileName(TEXT("Trigger"));
		Box->SetWorldLocation(FVector(X, 0., 0.));
		Box->RegisterComponent();
		Capsule->BeginComponentOverlap(FOverlapInfo(Box), false);
	};
	AddTrigger(Decoration, 0.);
	AddTrigger(FarTarget, 80.);
	AddTrigger(NearTarget, 40.);
	TestTrue(TEXT("非対象と両候補が同時に重なる"), Player->IsOverlappingActor(Decoration) &&
		Player->IsOverlappingActor(NearTarget) && Player->IsOverlappingActor(FarTarget));
	TestFalse(TEXT("無効なControllerを拒否"), NearTarget->CanInteract(nullptr));

	PC->bGameplayInputBlocked = true;
	PC->InteractWithFacility();
	PC->bGameplayInputBlocked = false;
	PC->bIsGadgetModifierHeld = true;
	PC->InteractWithFacility();
	PC->bIsGadgetModifierHeld = false;
	PC->bLevelTransitionRequested = true;
	PC->InteractWithFacility();
	PC->bLevelTransitionRequested = false;
	TestEqual(TEXT("入力ロック・切替中・遷移中は実行しない"), NearTarget->Calls + FarTarget->Calls, 0);

	NearTarget->OnInteraction = [PC, NearTarget]()
	{
		if (NearTarget->Calls == 1)
			PC->InteractWithFacility();
	};
	PC->InteractWithFacility();
	TestEqual(TEXT("最寄りの実装を一度だけ実行"), NearTarget->Calls, 1);
	TestEqual(TEXT("遠い対象は未実行"), FarTarget->Calls, 0);
	NearTarget->bAvailable = false;
	PC->InteractWithFacility();
	TestEqual(TEXT("候補外なら奥の対象を実行"), FarTarget->Calls, 1);

	NearTarget->bAvailable = true;
	NearTarget->SetActorLocation(FVector(-80., 0., 0.));
	Capsule->BeginComponentOverlap(FOverlapInfo(CastChecked<UBoxComponent>(NearTarget->GetRootComponent())), false);
	TArray<AActor*> Order;
	Player->GetOverlappingActors(Order, ABoarInteractionTestActor::StaticClass());
	if (!TestEqual(TEXT("等距離の候補数"), Order.Num(), 2))
		return false;
	PC->InteractWithFacility();
	TestEqual(TEXT("等距離は先頭優先"), CastChecked<ABoarInteractionTestActor>(Order[0])->Calls, 2);
	TestEqual(TEXT("等距離でも後続は未実行"), CastChecked<ABoarInteractionTestActor>(Order[1])->Calls, 1);

	// Archive以外では起動できない端末も、従来どおり入力型なら手前で操作を受け止める。
	auto* Terminal = World->SpawnActor<ABoarArchiveTerminal>();
	if (!TestNotNull(TEXT("アーカイブ端末"), Terminal))
		return false;
	Capsule->BeginComponentOverlap(FOverlapInfo(Terminal->Trigger.Get()), false);
	TestTrue(TEXT("端末の範囲内"), Player->IsOverlappingActor(Terminal));
	TestFalse(TEXT("端末でも無効なControllerを拒否"), Terminal->CanInteract(nullptr));
	Terminal->Interact(nullptr);
	PC->InteractWithFacility();
	TestEqual(TEXT("実行拒否時に奥へ渡さない"), NearTarget->Calls + FarTarget->Calls, 3);
	Terminal->bRequiresInteraction = false;
	PC->InteractWithFacility();
	TestEqual(TEXT("自動進入型は入力の候補外"), NearTarget->Calls + FarTarget->Calls, 4);

	NearTarget->Destroy();
	FarTarget->OnInteraction = [FarTarget]() { FarTarget->Destroy(); };
	PC->InteractWithFacility();
	TestFalse(TEXT("実行中に自身を破棄できる"), IsValid(FarTarget));
	PC->InteractWithFacility();

	auto* Entrance = World->SpawnActor<AStageEntrance>();
	if (!TestNotNull(TEXT("ステージ入口"), Entrance))
		return false;
	auto* EntranceBox = Entrance->FindComponentByClass<UBoxComponent>();
	if (!TestNotNull(TEXT("入口Trigger"), EntranceBox))
		return false;
	TestFalse(TEXT("入口は範囲外で候補にならない"), Entrance->CanInteract(PC));
	Capsule->BeginComponentOverlap(FOverlapInfo(EntranceBox), false);
	TestTrue(TEXT("入口のTriggerとPawnが重なる"), EntranceBox->IsOverlappingActor(Player));
	TestTrue(TEXT("入力型入口は範囲内で候補になる"), Entrance->CanInteract(PC));
	Entrance->bRequiresInteraction = false;
	TestFalse(TEXT("自動進入型入口は入力の候補外"), Entrance->CanInteract(PC));
	Entrance->Interact(nullptr);
	PC->SetPawn(nullptr);
	PC->InteractWithFacility();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarInteractionBlueprintTest, "REBoarGetch.Spec.Interaction.Blueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarInteractionBlueprintTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Path : {
		TEXT("/Game/BP/Lobby/BP_StageEntrance_Stage01_Redesign.BP_StageEntrance_Stage01_Redesign_C"),
		TEXT("/Game/BP/Lobby/BP_Portal_ToArchive_Redesign.BP_Portal_ToArchive_Redesign_C"),
		TEXT("/Game/BP/GadgetLab/BP_GadgetLab_LoadoutTerminal.BP_GadgetLab_LoadoutTerminal_C"),
		TEXT("/Game/BP/Archive/BP_Archive_EncyclopediaTerminal.BP_Archive_EncyclopediaTerminal_C"),
		TEXT("/Game/BP/Archive/BP_Archive_DisplaySelectionTerminal.BP_Archive_DisplaySelectionTerminal_C")})
	{
		const UClass* Type = LoadClass<AActor>(nullptr, Path);
		if (!TestNotNull(Path, Type))
			continue;
		TestTrue(Path, Type->ImplementsInterface(UBoarInteractable::StaticClass()));
		TestNotNull(Path, Cast<IBoarInteractable>(Type->GetDefaultObject()));
	}
	return true;
}
#endif
