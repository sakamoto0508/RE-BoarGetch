#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Boar/StateTree/BoarSenseTask.h"
#include "Cage/Cage.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarSenseTaskOutputTest, "REBoarGetch.Spec.BoarSenseTask.InvalidNPC",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarSenseTaskOutputTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("認識検証World"), World))
		return false;

	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ABoarBase* Boar = World->SpawnActor<ABoarBase>();
	APawn* OtherPawn = World->SpawnActor<APawn>();
	ACage* Cage = World->SpawnActor<ACage>();
	if (!TestNotNull(TEXT("Boar"), Boar) || !TestNotNull(TEXT("別種のPawn"), OtherPawn)
		|| !TestNotNull(TEXT("檻"), Cage))
		return false;

	FBoarStateTreeInstanceData Data;
	Data.NPC = Boar;
	TestTrue(TEXT("有効なBoarの認識タスクは継続する"),
		FStateTreeBoarSenseTask::UpdateSenseData(Data) == EStateTreeRunStatus::Running);
	TestTrue(TEXT("正常経路はBoarの認識結果を渡す"),
		Data.TargetPlayer == Boar->GetPerceivedPlayer() && Data.TargetCage == Boar->GetPerceivedCage());

	// 直前の認識結果をすべて残した状態で、NPCのバインドだけが失敗した経路を再現する。
	Data.NPC = OtherPawn;
	Data.TargetPlayer = OtherPawn;
	Data.TargetCage = Cage;
	Data.bHasTargetPlayer = Data.bHasTargetCage = Data.bHasTargetInSight = true;
	Data.bPreferPlayer = Data.bPreferCage = Data.bPreferEscape = true;
	Data.bCanAttackCage = Data.bIsStaminaRecovering = true;
	Data.DistanceToPlayer = 100.0f;
	Data.DistanceToCage = 200.0f;
	const FVector PatrolLocation(100.0, 0.0, 0.0);
	const FVector EscapeLocation(200.0, 0.0, 0.0);
	constexpr int32 PatrolIndex = 2;
	Data.PatrolLocation = PatrolLocation;
	Data.EscapeLocation = EscapeLocation;
	Data.CurrentPatrolIndex = PatrolIndex;

	TestTrue(TEXT("Boarを取得できなければ失敗する"),
		FStateTreeBoarSenseTask::UpdateSenseData(Data) == EStateTreeRunStatus::Failed);
	TestNull(TEXT("プレイヤー参照を解放する"), Data.TargetPlayer.Get());
	TestNull(TEXT("檻参照を解放する"), Data.TargetCage.Get());
	TestFalse(TEXT("対象フラグを消去する"), Data.bHasTargetPlayer || Data.bHasTargetCage || Data.bHasTargetInSight);
	TestFalse(TEXT("行動選択・攻撃可否・回復中フラグを消去する"),
		Data.bPreferPlayer || Data.bPreferCage || Data.bPreferEscape || Data.bCanAttackCage || Data.bIsStaminaRecovering);
	TestEqual(TEXT("プレイヤー距離を未認識値へ戻す"), Data.DistanceToPlayer, BIG_NUMBER);
	TestEqual(TEXT("檻距離を未認識値へ戻す"), Data.DistanceToCage, BIG_NUMBER);
	TestEqual(TEXT("巡回地点を保持する"), Data.PatrolLocation, PatrolLocation);
	TestEqual(TEXT("逃走地点を保持する"), Data.EscapeLocation, EscapeLocation);
	TestEqual(TEXT("巡回番号を保持する"), Data.CurrentPatrolIndex, PatrolIndex);
	return true;
}
#endif
