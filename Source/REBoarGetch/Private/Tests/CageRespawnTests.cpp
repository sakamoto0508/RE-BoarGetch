#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Capture/CaptureComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

// 檻の破壊→全解放→設定時間後の自動復旧（HP全快・Collision復帰・自動再収容なし）。
// Stage停止中（Clear／GameOver／開始前）は復旧待ちが進まず、見た目の再構築が読む残り時間も止まることを確認する。Timerは手動で進める。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCageRespawnTest, "REBoarGetch.Spec.CageRespawn",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCageRespawnTest::RunTest(const FString& Parameters)
{
	const auto Initialization =
		UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).
			CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num,
		&Initialization);
	if (!TestNotNull(TEXT("Cage test world"), World))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACage* Cage = World->SpawnActor<ACage>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	ABoarBase* Boar = World->SpawnActor<ABoarBase>(FVector(300, 0, 0), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Cage"), Cage) || !TestNotNull(TEXT("Boar"), Boar))
	{
		World->DestroyWorld(false);
		return false;
	}

	Cage->InitializeForStage();

	// 復旧時間はEditor設定（RespawnDelay）。テストでは5秒にする。
	if (FFloatProperty* Delay = FindFProperty<FFloatProperty>(ACage::StaticClass(), TEXT("RespawnDelay")))
		Delay->SetPropertyValue_InContainer(Cage, 5.f);

	Boar->BoarUniqueId = TEXT("CageRespawn_Boar");
	UCaptureComponent* Capture = Boar->FindComponentByClass<UCaptureComponent>();
	if (TestNotNull(TEXT("CaptureComponent"), Capture) && TestTrue(TEXT("捕獲状態"), Capture->Capture(nullptr)))
	{
		Cage->CollectBoar(Boar);
		TestEqual(TEXT("収容される"), Cage->GetCapturedBoarCount(), 1);
	}

	FTimerManager& Timers = World->GetTimerManager();
	// FTimerManager::Tickは同じGFrameCounterで2回目以降を無視するため、手動Tickごとにフレームを進める。
	const auto TickTimers = [&Timers](float DeltaSeconds)
	{
		++GFrameCounter;
		Timers.Tick(DeltaSeconds);
	};
	Cage->ApplyDamage(Cage->GetMaxHP());
	TestTrue(TEXT("HP0で破壊"), Cage->GetIsCageDestroyed());
	TestEqual(TEXT("破壊で収容数0"), Cage->GetCapturedBoarCount(), 0);
	TestFalse(TEXT("収容個体は解放される"), Boar->IsCaptured());
	TArray<FName> Housed;
	Cage->AppendHousedBoarUniqueIds(Housed);
	TestTrue(TEXT("収容個体のスナップショット（Clear時の登録に使う）に解放個体が残らない"), Housed.IsEmpty());
	TestFalse(TEXT("破壊中もActorは隠さない（台座・再構築の見た目は状態演出が描く）"), Cage->IsHidden());
	TestFalse(TEXT("破壊中はCollision無効"), Cage->GetActorEnableCollision());
	TestEqual(TEXT("復旧待ちの設定値"), Cage->GetRespawnDelay(), 5.f);
	TestEqual(TEXT("破壊直後の復旧までの残り時間"), Cage->GetRespawnRemainingSeconds(), 5.f, KINDA_SMALL_NUMBER);

	// Stage停止中（Clear／GameOver）は復旧待ちが進まない。
	Cage->SetStageStopped(true);
	TickTimers(10.f);
	TestTrue(TEXT("Stage停止中は復旧しない"), Cage->GetIsCageDestroyed());
	TestEqual(TEXT("Stage停止中は残り時間も減らない"), Cage->GetRespawnRemainingSeconds(), 5.f, KINDA_SMALL_NUMBER);
	Cage->SetStageStopped(false);
	TickTimers(4.f);
	TestTrue(TEXT("設定時間前は復旧しない"), Cage->GetIsCageDestroyed());
	TestEqual(TEXT("残り時間はTimerと同じだけ減る"), Cage->GetRespawnRemainingSeconds(), 1.f, KINDA_SMALL_NUMBER);
	TickTimers(1.5f);
	TestFalse(TEXT("設定時間後に復旧"), Cage->GetIsCageDestroyed());
	TestEqual(TEXT("HP全快"), Cage->GetHP(), Cage->GetMaxHP());
	TestTrue(TEXT("復旧後は残り時間なし（負の値）"), Cage->GetRespawnRemainingSeconds() < 0.f);
	TestTrue(TEXT("Collisionが戻る"), Cage->GetActorEnableCollision());
	TestEqual(TEXT("解放済み個体を自動再収容しない"), Cage->GetCapturedBoarCount(), 0);

	// 復旧後は通常収容へ戻る。
	if (Capture && Capture->Capture(nullptr))
	{
		Cage->CollectBoar(Boar);
		TestEqual(TEXT("復旧後は再び収容できる"), Cage->GetCapturedBoarCount(), 1);
	}

	World->DestroyWorld(false);
	return true;
}

// 破壊中に檻の範囲へ残ったBoarを、復旧で壁が戻る前に外へ移すことを確認する。範囲外のBoarは動かさない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCageRespawnMovesBoarsOutTest, "REBoarGetch.Spec.CageRespawnMovesBoarsOut",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCageRespawnMovesBoarsOutTest::RunTest(const FString& Parameters)
{
	const auto Initialization =
		UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).
			CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num,
		&Initialization);
	if (!TestNotNull(TEXT("Cage test world"), World))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACage* Cage = World->SpawnActor<ACage>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	ABoarBase* Inside = World->SpawnActor<ABoarBase>(FVector(120, 30, 100), FRotator::ZeroRotator, Spawn);
	const FVector OutsideLocation(900, 0, 100);
	ABoarBase* Outside = World->SpawnActor<ABoarBase>(OutsideLocation, FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Cage"), Cage) || !TestNotNull(TEXT("Inside"), Inside) || !TestNotNull(TEXT("Outside"), Outside))
	{
		World->DestroyWorld(false);
		return false;
	}

	// ステージのBPと同じ、中心から±256cmの4枚の壁。
	for (const FVector& Offset : {FVector(256, 0, 150), FVector(-256, 0, 150), FVector(0, 256, 150), FVector(0, -256, 150)})
	{
		UBoxComponent* Wall = NewObject<UBoxComponent>(Cage);
		Wall->SetupAttachment(Cage->GetRootComponent());
		Wall->SetRelativeLocation(Offset);
		Wall->SetBoxExtent(Offset.X != 0.0 ? FVector(10, 256, 150) : FVector(256, 10, 150));
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->RegisterComponent();
	}

	Cage->InitializeForStage();
	const FBox Bounds = Cage->GetBoarBlockingBounds(*Inside);
	TestTrue(TEXT("壁の範囲を取得できる"), static_cast<bool>(Bounds.IsValid));
	Cage->ApplyDamage(Cage->GetMaxHP());
	TestTrue(TEXT("HP0で破壊"), Cage->GetIsCageDestroyed());
	TestTrue(TEXT("Collision停止中も同じ範囲を返す"), Cage->GetBoarBlockingBounds(*Inside).Equals(Bounds, 0.1));

	// 登録直後のTimerは最初のTickで有効になるため、短く1回進めてから待ち時間を超えさせる。
	for (const float DeltaSeconds : {0.01f, Cage->GetRespawnDelay() + 0.5f})
	{
		++GFrameCounter;
		World->GetTimerManager().Tick(DeltaSeconds);
	}

	TestFalse(TEXT("設定時間後に復旧"), Cage->GetIsCageDestroyed());

	const double Radius = Inside->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Moved = Inside->GetActorLocation();
	const double OutsideX = FMath::Max3(Bounds.Min.X - Moved.X, Moved.X - Bounds.Max.X, 0.0);
	const double OutsideY = FMath::Max3(Bounds.Min.Y - Moved.Y, Moved.Y - Bounds.Max.Y, 0.0);
	TestTrue(TEXT("檻の中のBoarは壁に触れない外側へ移る"), FMath::Max(OutsideX, OutsideY) > Radius);
	TestTrue(TEXT("最も近い辺（+X側）へ出る"), Moved.X > Bounds.Max.X);
	TestEqual(TEXT("檻の外のBoarは動かさない"), Outside->GetActorLocation(), OutsideLocation);

	World->DestroyWorld(false);
	return true;
}
#endif
