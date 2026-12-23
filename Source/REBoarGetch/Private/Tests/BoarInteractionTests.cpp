#if WITH_DEV_AUTOMATION_TESTS
#include "BoarInteractionTestActor.h"
#include "Archive/BoarArchiveTerminal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapInfo.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerController.h"
#include "Stage/StageEntrance.h"
#include "Stage/BoarFacilityInteraction.h"
#include "Stage/BoarLevelDestination.h"
#include "Stage/FacilitySign.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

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
		TEXT("/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign.BP_StageEntrance_Stage01_Redesign_C"),
		TEXT("/Game/REBoarGetch/BP/Lobby/BP_Portal_ToArchive_Redesign.BP_Portal_ToArchive_Redesign_C"),
		TEXT("/Game/REBoarGetch/BP/GadgetLab/BP_GadgetLab_LoadoutTerminal.BP_GadgetLab_LoadoutTerminal_C"),
		TEXT("/Game/REBoarGetch/BP/Archive/BP_Archive_EncyclopediaTerminal.BP_Archive_EncyclopediaTerminal_C"),
		TEXT("/Game/REBoarGetch/BP/Archive/BP_Archive_DisplaySelectionTerminal.BP_Archive_DisplaySelectionTerminal_C")})
	{
		const UClass* Type = LoadClass<AActor>(nullptr, Path);
		if (!TestNotNull(Path, Type))
			continue;
		TestTrue(Path, Type->ImplementsInterface(UBoarInteractable::StaticClass()));
		TestNotNull(Path, Cast<IBoarInteractable>(Type->GetDefaultObject()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarFacilityTriggerTest, "REBoarGetch.Spec.Interaction.Triggers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarFacilityTriggerTest::RunTest(const FString& Parameters)
{
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("施設検証World"), World))
		return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto* Portal = World->SpawnActor<AHubPortal>();
	auto* Entrance = World->SpawnActor<AStageEntrance>();
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Remote = World->SpawnActor<ABoarRemoteInteractionTestController>();
	auto* Player = World->SpawnActor<ACharacter>();
	if (!Portal || !Entrance || !PC || !Remote || !Player)
		return false;

	auto* Box = Entrance->FindComponentByClass<UBoxComponent>();
	if (!TestNotNull(TEXT("入口Trigger"), Box))
		return false;
	for (auto* Trigger : {Portal->Trigger.Get(), Box})
	{
		TestTrue(TEXT("施設はQuery専用でOverlapを生成"), Trigger->GetCollisionEnabled() == ECollisionEnabled::QueryOnly &&
			Trigger->GetGenerateOverlapEvents());
		for (int32 Channel = 0; Channel <= ECC_GameTraceChannel18; ++Channel)
		{
			const auto Type = static_cast<ECollisionChannel>(Channel);
			TestTrue(TEXT("Pawn以外は無視"), Trigger->GetCollisionResponseToChannel(Type) ==
				(Type == ECC_Pawn ? ECR_Overlap : ECR_Ignore));
		}
	}
	TestTrue(TEXT("PortalはRoot、入口は子Box"), Portal->GetRootComponent() == Portal->Trigger &&
		Box->GetAttachParent() == Entrance->GetRootComponent());
	TestFalse(TEXT("Portalは経路探索に影響しない"), Portal->Trigger->CanEverAffectNavigation());

	using namespace BoarFacilityInteraction;
	TestNull(TEXT("無効な通知元"), GetLocalPlayer(nullptr));
	TestNull(TEXT("Pawn以外は対象外"), GetLocalPlayer(Portal));
	TestNull(TEXT("未操作Pawnは対象外"), GetLocalPlayer(Player));
	Player->Controller = Remote;
	Remote->SetPawn(Player);
	TestNull(TEXT("リモート操作では自動起動しない"), GetLocalPlayer(Player));
	Remote->SetPawn(nullptr);
	PC->SetAsLocalPlayerController();
	PC->SetPawn(Player);
	Player->Controller = PC;
	TestTrue(TEXT("進入したPawnのControllerを取得"), GetLocalPlayer(Player) == PC);
	TestFalse(TEXT("無効なTriggerでは実行しない"), IsLocalPlayerInRange(PC, nullptr));
	TestFalse(TEXT("無効なControllerでは実行しない"), IsLocalPlayerInRange(nullptr, Box));

	Portal->bRequiresInteraction = true;
	TestTrue(TEXT("Portalは候補段階では範囲を問わない"), Portal->CanInteract(PC));
	TestFalse(TEXT("入口は候補段階でも範囲を確認"), Entrance->CanInteract(PC));
	// 同じPawnに二つの接触を登録し、片方を外しただけでは範囲外にならないことを確認する。
	auto* Capsule = Player->GetCapsuleComponent();
	auto* Other = NewObject<UBoxComponent>(Player);
	// Actorの型だけでは接触しない。追加の判定も施設が検知するPawnチャンネルに合わせる。
	Other->SetCollisionObjectType(ECC_Pawn);
	Other->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Other->SetCollisionResponseToAllChannels(ECR_Overlap);
	Other->SetGenerateOverlapEvents(true);
	Other->RegisterComponent();
	Capsule->SetGenerateOverlapEvents(true);
	Capsule->BeginComponentOverlap(FOverlapInfo(Box), false);
	Other->BeginComponentOverlap(FOverlapInfo(Box), false);
	TestTrue(TEXT("両Componentの接触を登録"), Box->IsOverlappingComponent(Capsule) && Box->IsOverlappingComponent(Other));
	TestTrue(TEXT("入口の候補に追加"), Entrance->CanInteract(PC));
	Capsule->EndComponentOverlap(FOverlapInfo(Box), false);
	TestTrue(TEXT("もう一つの接触が残る"), Entrance->CanInteract(PC));
	TestFalse(TEXT("別のTriggerの接触は流用しない"), IsLocalPlayerInRange(PC, Portal->Trigger));
	PC->SetPawn(nullptr);
	TestFalse(TEXT("候補選択後のPawn喪失を検出"), Entrance->CanInteract(PC));
	Entrance->Interact(PC);
	PC->SetPawn(Player);
	Other->EndComponentOverlap(FOverlapInfo(Box), false);
	TestFalse(TEXT("最後の接触が終了"), Entrance->CanInteract(PC));

	// 配置済み看板の有無に依存せず、実際のPortalTriggerへの購読と解除を検証する。
	// RouteEndPlayが通常の終了処理を通るよう、看板の生成前にWorldを初期化する。
	World->InitializeActorsForPlay(FURL());
	auto* Sign = World->SpawnActor<AFacilitySign>();
	if (!TestNotNull(TEXT("施設看板"), Sign))
		return false;
	// 看板はPCの所持に加え、PlayerStateで人間のプレイヤーかどうかを判定する。
	Player->SetPlayerState(World->SpawnActor<APlayerState>());
	TestTrue(TEXT("看板の接近対象"), Player->IsPlayerControlled() && Player->IsLocallyControlled());
	Sign->ProximitySource = Portal;
	Sign->bShowOnlyWhenNear = true;
	Sign->DispatchBeginPlay();
	TestTrue(TEXT("接近前の看板は非表示"), Sign->IsHidden());
	auto* Source = Portal->Trigger.Get();
	Source->OnComponentBeginOverlap.Broadcast(Source, Player, Capsule, INDEX_NONE, false, FHitResult());
	TestFalse(TEXT("ローカルプレイヤーの接近で表示"), Sign->IsHidden());
	Source->OnComponentEndOverlap.Broadcast(Source, Player, Capsule, INDEX_NONE);
	TestTrue(TEXT("離脱で非表示"), Sign->IsHidden());
	Sign->RouteEndPlay(EEndPlayReason::LevelTransition);
	Source->OnComponentBeginOverlap.Broadcast(Source, Player, Capsule, INDEX_NONE, false, FHitResult());
	TestTrue(TEXT("EndPlay後の接近は無効"), Sign->IsHidden());

#if WITH_EDITOR
	// 保存済みのWorldを使って、PIE用の一時名でもディスク上のMapを検証できることを確認する。
	Portal->Destination = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/REBoarGetch/Levels/Stage01/UEDPIE_0_L_Stage01.L_Stage01")));
	FDataValidationContext Valid;
	TestTrue(TEXT("PIE接頭辞を除いて検証"), Portal->IsDataValid(Valid) != EDataValidationResult::Invalid);
	Portal->DestinationAsset = NewObject<UBoarLevelDestination>(Portal);
	Portal->DestinationAsset->Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/REBoarGetch/Levels/MissingFacilityTest.MissingFacilityTest")));
	FDataValidationContext Invalid;
	TestTrue(TEXT("旧配置ではDestinationAssetを優先し、存在しないLevelは拒否"),
		Portal->IsDataValid(Invalid) == EDataValidationResult::Invalid);
#endif
	return true;
}
#endif
