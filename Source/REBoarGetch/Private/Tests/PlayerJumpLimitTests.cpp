#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerJumpLimitTest, "REBoarGetch.Spec.PlayerJumpLimit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerJumpLimitTest::RunTest(const FString& Parameters)
{
	// 上限0は制限なし（キャラクターの設定どおり）、正の上限は設定を超えない範囲で回数を絞る。
	TestEqual(TEXT("上限0は設定どおり"), ABoarPlayerCharacter::ResolveJumpMaxCount(2, 0), 2);
	TestEqual(TEXT("上限1で二段ジャンプなし"), ABoarPlayerCharacter::ResolveJumpMaxCount(2, 1), 1);
	TestEqual(TEXT("上限が設定より大きくても設定を超えない"), ABoarPlayerCharacter::ResolveJumpMaxCount(2, 3), 2);
	TestEqual(TEXT("設定が0以下でも最低1回は跳べる"), ABoarPlayerCharacter::ResolveJumpMaxCount(0, 0), 1);

	// 既定のControllerは制限しない（Stageでは二段ジャンプを使う）。
	TestEqual(TEXT("ControllerのC++既定は制限なし"), GetDefault<ABoarPlayerController>()->GetMaxJumpCountLimit(), 0);

	// LobbyのControllerは二段ジャンプを禁止する。
	const UClass* LobbyController = LoadClass<ABoarPlayerController>(nullptr, TEXT("/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby.BP_PC_Lobby_C"));
	if (TestNotNull(TEXT("BP_PC_Lobbyを読み込める"), LobbyController))
		TestEqual(TEXT("Lobbyは1回だけ跳べる"), LobbyController->GetDefaultObject<ABoarPlayerController>()->GetMaxJumpCountLimit(), 1);

	// Stageで使うControllerは制限しない。
	const UClass* StageController = LoadClass<ABoarPlayerController>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_BoarPlayerController.BP_BoarPlayerController_C"));
	if (TestNotNull(TEXT("BP_BoarPlayerControllerを読み込める"), StageController))
		TestEqual(TEXT("Stageは制限なし"), StageController->GetDefaultObject<ABoarPlayerController>()->GetMaxJumpCountLimit(), 0);
	return true;
}
#endif
