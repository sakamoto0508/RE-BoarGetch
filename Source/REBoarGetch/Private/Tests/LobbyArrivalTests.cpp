#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/Common/BoarPresentationTiming.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationDirector.h"
#include "Presentation/StageFlow/LobbyArrivalTypes.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"

// ロビー到着の転送演出：遷移オプションの解釈と、Directorが完了・中断のどちらでもPlayerの見た目を元へ戻すことを確かめる。
// Directorは実際のBP（BP_LobbyArrivalPresentation）を使い、Niagaraだけを外したProfileの複製で再生する（Mesh・Materialの復元が対象）。

namespace LobbyArrivalTests
{
	/** 代理Meshの生成にSkeletal Meshが要るため、実際のPlayerのBPを使う。 */
	const TCHAR* const PlayerClassPath = TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C");
	const TCHAR* const DirectorClassPath = TEXT("/Game/REBoarGetch/BP/Presentation/BP_LobbyArrivalPresentation.BP_LobbyArrivalPresentation_C");

	/** 検証用のGame World。スコープを抜けると破棄する。 */
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
				.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Initialization);
			if (World)
				GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}

		~FTestWorld()
		{
			if (World)
			{
				World->DestroyWorld(false);
				GEngine->DestroyWorldContext(World);
			}
		}
	};

	/** PlayerのMeshに付いている代理Meshを含むSkeletalMeshComponentの数。 */
	int32 CountSkeletalMeshes(const ABoarPlayerCharacter* Player)
	{
		TArray<USkeletalMeshComponent*> Meshes;
		Player->GetComponents<USkeletalMeshComponent>(Meshes);
		return Meshes.Num();
	}

	/** BPのDirectorを生成し、VFXだけを外したProfileの複製と短い長さを設定する。 */
	ALobbyArrivalPresentationDirector* SpawnDirector(FAutomationTestBase& Test, UWorld* World, ELobbyArrivalSource Source)
	{
		UClass* DirectorClass = LoadClass<ALobbyArrivalPresentationDirector>(nullptr, DirectorClassPath);
		if (!Test.TestNotNull(TEXT("ロビー到着DirectorのBP"), DirectorClass))
			return nullptr;

		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Director = World->SpawnActor<ALobbyArrivalPresentationDirector>(DirectorClass, FTransform::Identity, Spawn);
		if (!Test.TestNotNull(TEXT("Director"), Director) || !Test.TestNotNull(TEXT("BPのTransferProfile"), Director->TransferProfile.Get()))
			return nullptr;

		UBoarPlayerTransferProfile* Profile = DuplicateObject(Director->TransferProfile.Get(), Director);
		Profile->TransferVFX = nullptr;
		Profile->StartSound = nullptr;
		Profile->MaterializeSound = nullptr;
		Director->TransferProfile = Profile;
		Director->FromTitleTiming.TransferDuration = .1f;
		Director->FromTitleTiming.SettleDuration = .05f;
		Director->FromStageTiming = Director->FromTitleTiming;
		Director->SetArrivalSource(Source);
		return Director;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbyArrivalTravelOptionsTest, "REBoarGetch.Spec.LobbyArrival.TravelOptions",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FLobbyArrivalTravelOptionsTest::RunTest(const FString& Parameters)
{
	using namespace BoarLobbyArrival;

	TestEqual(TEXT("タイトルの値を往復できる"), ParseTravelOptions(TEXT("?") + MakeTravelOptions(ELobbyArrivalSource::Title)),
		ELobbyArrivalSource::Title);
	TestEqual(TEXT("ステージの値を往復できる"), ParseTravelOptions(TEXT("?") + MakeTravelOptions(ELobbyArrivalSource::Stage)),
		ELobbyArrivalSource::Stage);
	TestEqual(TEXT("他のオプションと並んでも読める"), ParseTravelOptions(TEXT("?Game=X?BoarArrival=stage?Name=P")),
		ELobbyArrivalSource::Stage);
	TestEqual(TEXT("キーが無ければ演出なし（施設からの帰還など）"), ParseTravelOptions(TEXT("?BoarIntro=Retry")), ELobbyArrivalSource::None);
	TestEqual(TEXT("不明な値は演出なし"), ParseTravelOptions(TEXT("?BoarArrival=Portal")), ELobbyArrivalSource::None);
	TestTrue(TEXT("Noneはオプションを付けない"), MakeTravelOptions(ELobbyArrivalSource::None).IsEmpty());
	return true;
}

// 正常系：隠す → 輪郭形成（代理Mesh）→ 実体化で元Mesh表示＋スキャンのOverlay → 残留の間は発光を引く → 完了で元のOverlay。
// 完了は1回、Directorは自分で消える。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbyArrivalDirectorCompletesTest, "REBoarGetch.Spec.LobbyArrival.Director.Completes",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLobbyArrivalDirectorCompletesTest::RunTest(const FString& Parameters)
{
	using namespace LobbyArrivalTests;

	FTestWorld TestWorld;
	if (!TestNotNull(TEXT("検証World"), TestWorld.World))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Controller = TestWorld.World->SpawnActor<ABoarPlayerController>(Spawn);
	auto* Player = TestWorld.World->SpawnActor<ABoarPlayerCharacter>(LoadClass<ABoarPlayerCharacter>(nullptr, PlayerClassPath), FTransform::Identity, Spawn);
	ALobbyArrivalPresentationDirector* Director = SpawnDirector(*this, TestWorld.World, ELobbyArrivalSource::Title);
	if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("Player"), Player) || !Director)
		return false;

	Controller->Possess(Player);
	USkeletalMeshComponent* Mesh = Player->GetMesh();
	UMaterialInterface* const OriginalOverlay = Mesh->GetOverlayMaterial();
	const int32 MeshCount = CountSkeletalMeshes(Player);

	int32 CompletionCount = 0;
	Director->BeginPresentation(Controller, FSimpleDelegate::CreateLambda([&CompletionCount] { ++CompletionCount; }));
	TestFalse(TEXT("遷移の画面効果の間から隠している"), Mesh->IsVisible());

	Director->TickPresentation(0.f);
	TestEqual(TEXT("遷移が無ければすぐ転送"), Director->GetArrivalPhase(), ELobbyArrivalPhase::Transfer);
	Director->TickPresentation(.05f);
	TestFalse(TEXT("形成中は元のMeshを隠したまま"), Mesh->IsVisible());
	TestTrue(TEXT("形成中は代理Meshがある"), CountSkeletalMeshes(Player) > MeshCount);

	Director->TickPresentation(.03f);
	TestTrue(TEXT("実体化で元のMeshを表示"), Mesh->IsVisible());
	TestTrue(TEXT("実体化の発光を重ねている"), Mesh->GetOverlayMaterial() != OriginalOverlay);
	TestEqual(TEXT("実体化で代理Meshを外す"), CountSkeletalMeshes(Player), MeshCount);

	Director->TickPresentation(.03f);
	TestEqual(TEXT("転送の後は余韻"), Director->GetArrivalPhase(), ELobbyArrivalPhase::Settle);
	TestTrue(TEXT("残留の間は発光のOverlayを残す"), Mesh->GetOverlayMaterial() != OriginalOverlay);

	Director->TickPresentation(BoarPresentationTiming::MaxFrameDeltaTime);
	TestEqual(TEXT("完了の通知は1回"), CompletionCount, 1);
	TestTrue(TEXT("完了後はDirectorが自分で消える"), !IsValid(Director) || Director->IsActorBeingDestroyed());
	TestTrue(TEXT("完了後も表示されている"), Mesh->IsVisible());
	TestTrue(TEXT("完了で元のOverlayへ戻す"), Mesh->GetOverlayMaterial() == OriginalOverlay);
	return true;
}

// 中断：形成の途中でDirectorが消えても（Level遷移・タイムアウト）、元の表示・Overlayへ戻し代理Meshを残さない。完了は通知しない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLobbyArrivalDirectorCancelTest, "REBoarGetch.Spec.LobbyArrival.Director.Cancel",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLobbyArrivalDirectorCancelTest::RunTest(const FString& Parameters)
{
	using namespace LobbyArrivalTests;

	FTestWorld TestWorld;
	if (!TestNotNull(TEXT("検証World"), TestWorld.World))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Controller = TestWorld.World->SpawnActor<ABoarPlayerController>(Spawn);
	auto* Player = TestWorld.World->SpawnActor<ABoarPlayerCharacter>(LoadClass<ABoarPlayerCharacter>(nullptr, PlayerClassPath), FTransform::Identity, Spawn);
	ALobbyArrivalPresentationDirector* Director = SpawnDirector(*this, TestWorld.World, ELobbyArrivalSource::Stage);
	if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("Player"), Player) || !Director)
		return false;

	Controller->Possess(Player);
	USkeletalMeshComponent* Mesh = Player->GetMesh();
	UMaterialInterface* const OriginalOverlay = Mesh->GetOverlayMaterial();
	const int32 MeshCount = CountSkeletalMeshes(Player);

	int32 CompletionCount = 0;
	Director->BeginPresentation(Controller, FSimpleDelegate::CreateLambda([&CompletionCount] { ++CompletionCount; }));
	Director->TickPresentation(0.f);
	Director->TickPresentation(.05f);
	TestTrue(TEXT("中断前は形成中"), CountSkeletalMeshes(Player) > MeshCount);

	// 検証WorldのActorは初期化済みにならずDestroyからEndPlayが呼ばれないため、Level遷移・タイムアウトでの破棄と同じEndPlayを直接通す。
	Director->EndPlay(EEndPlayReason::Destroyed);
	Director->Destroy();
	TestTrue(TEXT("中断で元のMeshを表示"), Mesh->IsVisible());
	TestTrue(TEXT("中断で元のOverlayへ戻す"), Mesh->GetOverlayMaterial() == OriginalOverlay);
	TestEqual(TEXT("中断で代理Meshを残さない"), CountSkeletalMeshes(Player), MeshCount);
	TestEqual(TEXT("中断では完了を通知しない"), CompletionCount, 0);
	return true;
}
#endif
