#if WITH_DEV_AUTOMATION_TESTS

#include "Boar/StateTree/BoarPatrolLocation.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPatrolCageClearanceTest, "REBoarGetch.Spec.BoarPatrol.CageClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPatrolCageClearanceTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using BoarPatrolLocation::IsWithinCageClearance;

	const FBox CageBounds(FVector(100.0, -200.0, 10.0), FVector(600.0, 200.0, 500.0));
	const double BoarHeightCm = 120.0;
	const double ClearanceCm = 85.0;
	TestTrue(TEXT("檻の内側は除外する"),
		IsWithinCageClearance(CageBounds, FVector(350.0, 0.0, 0.0), BoarHeightCm, ClearanceCm));
	TestTrue(TEXT("中心から遠くても外周から85cm以内なら除外する"),
		IsWithinCageClearance(CageBounds, FVector(685.0, 0.0, 0.0), BoarHeightCm, ClearanceCm));
	TestFalse(TEXT("外周の余白を越えれば候補に残す"),
		IsWithinCageClearance(CageBounds, FVector(686.0, 0.0, 0.0), BoarHeightCm, ClearanceCm));
	TestFalse(TEXT("角から斜めに離れた地点に余白を広げすぎない"),
		IsWithinCageClearance(CageBounds, FVector(670.0, 270.0, 0.0), BoarHeightCm, ClearanceCm));
	TestFalse(TEXT("檻の下の段でボアの頭上にも檻が届かなければ候補に残す"),
		IsWithinCageClearance(CageBounds, FVector(350.0, 0.0, -120.0), BoarHeightCm, ClearanceCm));
	TestFalse(TEXT("檻より高い段も候補に残す"),
		IsWithinCageClearance(CageBounds, FVector(350.0, 0.0, 501.0), BoarHeightCm, ClearanceCm));
	return true;
}

#endif
