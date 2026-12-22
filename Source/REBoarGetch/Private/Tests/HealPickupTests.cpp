#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Capture/CaptureComponent.h"
#include "Component/HealthComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BoarCaptureResolution.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Item/HealPickup.h"
#include "Player/BoarPlayerCharacter.h"
#include "Stage/StageRunData.h"
#include "UObject/Script.h"
#include "Tests/ReentryTestProbe.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHealPickupTest, "REBoarGetch.Spec.HealPickup",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHealPickupTest::RunTest(const FString& Parameters)
{
	// 物理なしの独立World。Overlapは起きないので、接触Callbackを直接呼んで取得の判定だけを確かめる。
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("回復アイテム検証World"), World))
		return false;

	// 演出なしの即時Destroyも通常のWorldと同じContextで処理する。
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	// このWorldはActorを初期化しないため、AActor::ProcessEventが動的Delegate（被弾時の再判定）を実行しない。
	// ゲーム中と同じく呼ばれるよう、Editorのスクリプト実行を許可する。
	FEditorScriptExecutionGuard ScriptGuard;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 出現させるBPが既存の回復処理の子で、見た目のMeshを持ち、それ自体は何にも当たらないこと。
	const TSubclassOf<AHealPickup> BatteryClass = LoadClass<AHealPickup>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell.BP_RecoveryBatteryCell_C"));
	if (TestNotNull(TEXT("BP_RecoveryBatteryCellはAHealPickupの子"), BatteryClass.Get()))
	{
		const AHealPickup* Defaults = BatteryClass->GetDefaultObject<AHealPickup>();
		TestEqual(TEXT("回復量は1"), Defaults->HealAmount, 1);
		if (auto* Battery = World->SpawnActor<AHealPickup>(BatteryClass, FVector(0, 0, -5000), FRotator::ZeroRotator, Spawn))
		{
			const UStaticMeshComponent* Mesh = Battery->FindComponentByClass<UStaticMeshComponent>();
			TestTrue(TEXT("ミニバッテリーセルのMesh"), Mesh && Mesh->GetStaticMesh()
				&& Mesh->GetStaticMesh()->GetName() == TEXT("SM_RecoveryBatteryCell"));
			TestTrue(TEXT("MeshはCollisionなし"), Mesh && Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
			Battery->Destroy();
		}
	}

	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass))
		return false;

	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(500, 0, 100), FRotator::ZeroRotator, Spawn);
	UHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr;
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("HP"), Health) || !TestTrue(TEXT("HP初期化"), Health->InitializeHealth()))
		return false;

	const float MaxHealth = Health->GetMaxHealth();
	auto Touch = [](AHealPickup* Pickup, AActor* Other)
	{
		Pickup->OnPickupBeginOverlap(nullptr, Other, nullptr, 0, false, FHitResult());
	};
	auto SpawnPickup = [&]() { return World->SpawnActor<AHealPickup>(FVector(500, 0, 100), FRotator::ZeroRotator, Spawn); };

	// 満タンでも触れたら取得して消える（回復は上限で変わらない）。HP変化を待つ状態にはしない。
	{
		AHealPickup* Pickup = SpawnPickup();
		if (!TestNotNull(TEXT("満タン検証のアイテム"), Pickup))
			return false;

		Touch(Pickup, Player);
		TestTrue(TEXT("満タンでも取得する"), Pickup->HasCollected());
		TestTrue(TEXT("満タンでも取得したアイテムは消える"), Pickup->IsActorBeingDestroyed());
		TestEqual(TEXT("満タンのHPは上限のまま"), Health->GetCurrentHealth(), MaxHealth);
		TestFalse(TEXT("満タンでもHP変化を待たない"), Pickup->WaitingPlayer.IsValid() || Pickup->WaitingHealth.IsValid());

		Health->TakeDamage(2.f);
		TestEqual(TEXT("消えたアイテムは被弾後に回復しない"), Health->GetCurrentHealth(), MaxHealth - 2.f);
	}

	// 1つのアイテムは重なった通知でも1回だけ回復し、最大HPを超えない。満タンになった後のアイテムも取得して消える。
	{
		AHealPickup* Pickup = SpawnPickup();
		if (!TestNotNull(TEXT("重複検証のアイテム"), Pickup))
			return false;

		Touch(Pickup, Player);
		Touch(Pickup, Player);
		TestEqual(TEXT("重なった接触でも+1だけ"), Health->GetCurrentHealth(), MaxHealth - 1.f);
		TestFalse(TEXT("取得後はCollisionを止める"), Pickup->PickupCollision->IsCollisionEnabled());

		AHealPickup* Second = SpawnPickup();
		AHealPickup* Third = SpawnPickup();
		if (!TestTrue(TEXT("上限検証のアイテム"), Second && Third))
			return false;

		Touch(Second, Player);
		Touch(Third, Player);
		TestEqual(TEXT("最大HPを超えない"), Health->GetCurrentHealth(), MaxHealth);
		TestTrue(TEXT("満タンになった後のアイテムも取得して消える"), Third->HasCollected() && Third->IsActorBeingDestroyed());
	}

	// 回復通知の途中で同じアイテムへ再び接触しても（同期再入）、回復は1回だけ適用する。
	{
		Health->TakeDamage(2.f);
		TestEqual(TEXT("再入検証の前に被弾"), Health->GetCurrentHealth(), MaxHealth - 2.f);
		AHealPickup* Pickup = SpawnPickup();
		if (!TestNotNull(TEXT("再入検証のアイテム"), Pickup))
			return false;

		UReentryTestProbe* Probe = NewObject<UReentryTestProbe>();
		int32 Notifications = 0;
		Probe->OnHealth = [&](float)
		{
			if (++Notifications == 1)
				Touch(Pickup, Player);
		};
		Health->OnHealthChanged.AddUniqueDynamic(Probe, &UReentryTestProbe::HandleHealth);
		Touch(Pickup, Player);
		Health->OnHealthChanged.RemoveDynamic(Probe, &UReentryTestProbe::HandleHealth);
		Probe->OnHealth = nullptr;
		TestEqual(TEXT("同期再入しても回復通知は1回"), Notifications, 1);
		TestEqual(TEXT("再入しても1だけ回復"), Health->GetCurrentHealth(), MaxHealth - 1.f);
		TestTrue(TEXT("再入後も取得は1回で消える"), Pickup->HasCollected() && Pickup->IsActorBeingDestroyed());
		TestFalse(TEXT("再入で待機し直さない"), Pickup->WaitingHealth.IsValid());
		Health->ResetHealth();
	}

	// Player以外の接触では取らず、待機もしない。
	{
		AHealPickup* Pickup = SpawnPickup();
		auto* Boar = World->SpawnActor<ABoarBase>(FVector(0, 0, 0), FRotator::ZeroRotator, Spawn);
		if (!TestTrue(TEXT("Boar接触の検証"), Pickup && Boar))
			return false;

		Health->TakeDamage(1.f);
		Touch(Pickup, Boar);
		TestFalse(TEXT("Boarでは取得しない"), Pickup->HasCollected());
		TestFalse(TEXT("Boarでは待機しない"), Pickup->WaitingPlayer.IsValid());

		// 死亡したPlayerは取得できず、待機もしない。
		Health->TakeDamage(MaxHealth);
		TestTrue(TEXT("死亡状態"), Health->IsDead());
		Touch(Pickup, Player);
		TestFalse(TEXT("死亡中は取得しない"), Pickup->HasCollected());
		TestFalse(TEXT("死亡中は待機しない"), Pickup->WaitingPlayer.IsValid());
		TestEqual(TEXT("死亡中のHPは0のまま"), Health->GetCurrentHealth(), 0.f);
		Pickup->Destroy();
	}

	// 地面が見つからない時は出現元にそのまま出す。クラス未設定なら出さない。
	{
		const FVector Origin(1000, 2000, 300);
		AHealPickup* Dropped = AHealPickup::SpawnDrop(World, AHealPickup::StaticClass(), Origin);
		TestTrue(TEXT("地面が無ければ出現元"), Dropped && Dropped->GetActorLocation().Equals(Origin));
		TestNull(TEXT("クラス未設定なら出さない"), AHealPickup::SpawnDrop(World, nullptr, Origin));
		if (Dropped)
			Dropped->Destroy();
	}

	// 捕獲確定の後処理：確率0では出ず、1では必ず1つ出る（抽選は捕獲確定1回につき1回）。
	{
		auto* Cage = World->SpawnActor<ACage>(FVector(3000, 0, 0), FRotator::ZeroRotator, Spawn);
		if (!TestNotNull(TEXT("収容先のCage"), Cage))
			return false;

		Cage->InitializeForStage();
		auto CountPickups = [World]()
		{
			int32 Count = 0;
			for (TActorIterator<AHealPickup> It(World); It; ++It)
				Count += It->IsActorBeingDestroyed() ? 0 : 1;
			return Count;
		};
		auto Captured = [&](FName Id) -> ABoarBase*
		{
			auto* Boar = World->SpawnActor<ABoarBase>(FVector(-3000, 0, 0), FRotator::ZeroRotator, Spawn);
			if (!Boar)
				return nullptr;

			Boar->BoarUniqueId = Id;
			auto* Capture = Boar->FindComponentByClass<UCaptureComponent>();
			return Capture && Capture->Capture(nullptr) ? Boar : nullptr;
		};

		FStageRunData Run;
		const int32 Before = CountPickups();
		ABoarBase* Never = Captured(TEXT("HealDrop_Never"));
		ABoarBase* Always = Captured(TEXT("HealDrop_Always"));
		if (!TestTrue(TEXT("捕獲状態のBoar"), Never && Always))
			return false;

		const FVector AlwaysCaptureLocation = Always->GetActorLocation();
		BoarCaptureResolution::Resolve(World, Never, Run, AHealPickup::StaticClass(), 0.f);
		TestEqual(TEXT("確率0では出ない"), CountPickups(), Before);
		BoarCaptureResolution::Resolve(World, Always, Run, AHealPickup::StaticClass(), 1.f);
		TestEqual(TEXT("確率1では1つ出る"), CountPickups(), Before + 1);

		bool bAtCaptureLocation = false;
		for (TActorIterator<AHealPickup> It(World); It; ++It)
			bAtCaptureLocation |= !It->IsActorBeingDestroyed() && It->GetActorLocation().Equals(AlwaysCaptureLocation);
		TestTrue(TEXT("檻へ移した後ではなく捕獲地点に出る"), bAtCaptureLocation);
		TestFalse(TEXT("Boarは檻へ移っている"), Always->GetActorLocation().Equals(AlwaysCaptureLocation));
	}

	return true;
}
#endif
