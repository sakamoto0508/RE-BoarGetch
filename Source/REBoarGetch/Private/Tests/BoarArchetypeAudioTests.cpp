#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarArchetypeAudioTest, "REBoarGetch.Spec.Boar.ArchetypeTiredLoop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarArchetypeAudioTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	ABoarBase* Boar = World->SpawnActor<ABoarBase>();
	if (!TestNotNull(TEXT("Boar"), Boar))
		return false;
	Boar->SetBoarArchetype(EBoarArchetype::EscapeSpecialist);
	const FBoarStaminaSettings Exhaustion{1.f, 1.f, 1.f, .5f, true, false};
	Boar->Stamina.Reset(Exhaustion.MaxStamina);
	Boar->Stamina.Update(1.f, true, true, Exhaustion);
	if (!TestTrue(TEXT("切替前は疲労回復中"), Boar->Stamina.IsRecovering()))
		return false;

	// 実デバイスに依存せず、疲労開始時にBoarが追跡する再生参照を設定する。
	Boar->TiredLoopComponent = NewObject<UAudioComponent>(Boar);
	Boar->SetBoarArchetype(EBoarArchetype::Normal);
	TestFalse(TEXT("種別切替で疲労状態を解除する"), Boar->Stamina.IsRecovering());
	TestNull(TEXT("旧種別の再生参照を解放する"), Boar->TiredLoopComponent.Get());
	Boar->SetBoarArchetype(EBoarArchetype::PlayerAttacker);
	TestNull(TEXT("通常時の種別切替も安全"), Boar->TiredLoopComponent.Get());
	return true;
}
#endif
