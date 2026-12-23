#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Core/BoarFacilityGameMode.h"
#include "Core/BoarGameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "GadgetDataAsset.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Player/BoarPlayerController.h"
#include "Save/BoarSaveGame.h"
#include "Stage/BoarLevelDestination.h"
#include "Stage/HubPortal.h"
#include "Stage/StageConfig.h"
#include "Stage/StageRunData.h"
#include "Tutorial/BoarGadgetLabTutorialComponent.h"
#include "Tutorial/BoarStage01TutorialComponent.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Gameplay/BoarDestinationMarkerWidget.h"
#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "UObject/Package.h"

// 左上の「今の目的」の判定だけを確かめる（Worldもセーブも使わない）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarObjectiveGuideEvaluateTest, "REBoarGetch.Spec.ObjectiveGuide.Evaluate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarObjectiveGuideEvaluateTest::RunTest(const FString& Parameters)
{
	using enum EBoarObjectiveGuide;
	auto Expect = [this](const TCHAR* What, const FBoarObjectiveGuideState& State, EBoarObjectiveGuide Expected)
	{
		TestTrue(What, BoarObjectiveGuide::Evaluate(State) == Expected);
	};

	FBoarObjectiveGuideState State;
	State.bRadarAvailable = true;
	Expect(TEXT("最初のStageが未クリア"), State, GoToFirstStage);
	State.bFirstStageCleared = true;
	Expect(TEXT("ギアチップ不足では解放を求めない"), State, CollectGearChips);
	State.bRadarUnlockable = true;
	Expect(TEXT("解放できる：研究所へ"), State, GoToGadgetLab);
	State.bInGadgetLab = true;
	Expect(TEXT("研究所の中：解放"), State, UnlockRadar);
	State.bRadarUnlocked = true;
	State.bRadarUnlockable = false;
	Expect(TEXT("解放後：装備"), State, EquipRadar);
	State.bRadarEquipDone = true;
	Expect(TEXT("装備済みなら試用対象の選択"), State, SelectRadarTrial);
	State.bRadarTestSelected = true;
	Expect(TEXT("選んだだけでは試用完了にしない"), State, StartRadarTrial);
	State.bRadarTrialCompleted = true;
	Expect(TEXT("試用完了：次のStageへ"), State, GoToNextStage);
	State.bNextStageReached = true;
	Expect(TEXT("次のStageに挑戦したら案内を終える"), State, None);

	// 古いセーブ・自由な進み方。
	State.bRadarEquipDone = false;
	State.bRadarTestSelected = false;
	Expect(TEXT("試用まで済んでいれば未装備でも戻らない"), State, None);
	FBoarObjectiveGuideState Ahead;
	Ahead.bRadarAvailable = Ahead.bFirstStageCleared = Ahead.bNextStageReached = Ahead.bRadarUnlockable = true;
	Expect(TEXT("先に次のStageへ進んでも、解放の目的は残る"), Ahead, GoToGadgetLab);
	Ahead.bRadarAvailable = false;
	Ahead.bNextStageReached = false;
	Expect(TEXT("レーダーの無い構成では次のStageだけ"), Ahead, GoToNextStage);

	// 文言の誤り。
	FBoarObjectiveGuideText Entry;
	TArray<FText> Errors;
	UBoarTutorialCatalog::CollectObjectiveGuideErrors({Entry}, Errors);
	TestEqual(TEXT("Noneの行は誤り"), Errors.Num(), 1);
	Entry.Objective = EquipRadar;
	Entry.Title = FText::FromString(TEXT("T"));
	Errors.Reset();
	UBoarTutorialCatalog::CollectObjectiveGuideErrors({Entry, Entry}, Errors);
	TestEqual(TEXT("重複は誤り"), Errors.Num(), 1);
	return true;
}

// 目的地マーカーの置き方だけを確かめる（Worldを使わない）。画面外・カメラの後ろで反転しないことが要点。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDestinationMarkerPlacementTest, "REBoarGetch.Spec.ObjectiveGuide.MarkerPlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDestinationMarkerPlacementTest::RunTest(const FString& Parameters)
{
	const FBoarMarkerLayout Layout;
	const FVector2D View(1920.0, 1080.0);
	const FVector2D Half = Layout.BodySize * 0.5;
	auto Place = [&](bool bInFront, FVector2D Projected, FVector2D Behind)
	{
		return UBoarDestinationMarkerWidget::ComputePlacement(bInFront, Projected, Behind, View, Layout);
	};
	auto IsInside = [&](const FBoarMarkerPlacement& P)
	{
		const bool bReserved = P.Center.X - Half.X < Layout.ReservedTopLeft.X - 1.0 && P.Center.Y - Half.Y < Layout.ReservedTopLeft.Y - 1.0;
		return P.Center.X >= Half.X && P.Center.X <= View.X - Half.X && P.Center.Y >= Half.Y && P.Center.Y <= View.Y - Half.Y && !bReserved;
	};

	const FBoarMarkerPlacement Middle = Place(true, FVector2D(960.0, 600.0), FVector2D::ZeroVector);
	TestFalse(TEXT("見えている施設には矢印を出さない"), Middle.bNeedsArrow);
	TestTrue(TEXT("ピンの先を施設へ合わせる"), (Middle.Center + FVector2D(0.0, Half.Y)).Equals(FVector2D(960.0, 600.0), 0.1));

	const FBoarMarkerPlacement Left = Place(true, FVector2D(-800.0, 500.0), FVector2D::ZeroVector);
	TestTrue(TEXT("左の画面外：左寄りの画面内で左を指す"), Left.bNeedsArrow && IsInside(Left) && Left.Center.X < 400.0 && FMath::Abs(Left.ArrowAngle) > 135.f);
	const FBoarMarkerPlacement Right = Place(true, FVector2D(2600.0, 500.0), FVector2D::ZeroVector);
	TestTrue(TEXT("右の画面外：右寄りの画面内で右を指す"), Right.bNeedsArrow && IsInside(Right) && Right.Center.X > 1500.0 && FMath::Abs(Right.ArrowAngle) < 45.f);

	// カメラの後ろ：投影位置（反転した値）は使わず、向きだけで左右を決める。
	bool bInFront = true;
	const FVector2D BehindRight = UBoarDestinationMarkerWidget::GetScreenDirection(FVector::ZeroVector, FRotator::ZeroRotator, FVector(-500.0, 800.0, 0.0), bInFront);
	TestFalse(TEXT("後ろの施設は前方ではない"), bInFront);
	const FBoarMarkerPlacement Behind = Place(bInFront, FVector2D(100.0, 100.0), BehindRight);
	TestTrue(TEXT("右後ろなら右を指す"), Behind.bNeedsArrow && IsInside(Behind) && Behind.Center.X > 1500.0 && FMath::Abs(Behind.ArrowAngle) < 45.f);
	const FBoarMarkerPlacement Straight = Place(false, FVector2D::ZeroVector, FVector2D::ZeroVector);
	TestTrue(TEXT("真後ろでも位置と向きが決まる"), IsInside(Straight) && !Straight.Center.ContainsNaN() && FMath::IsNearlyEqual(Straight.ArrowAngle, 90.f, 1.f));

	const FBoarMarkerPlacement UnderObjective = Place(true, FVector2D(300.0, 250.0), FVector2D::ZeroVector);
	TestTrue(TEXT("左上の目的とは重ねず、施設の方を指す"), IsInside(UnderObjective) && UnderObjective.bNeedsArrow);

	// 全周を見回しても画面の外へ出ない。
	for (int32 Yaw = 0; Yaw < 360; Yaw += 5)
	{
		const FRotator Rotation(-8.0, Yaw, 0.0);
		const FVector Target(0.0, -1140.0, 550.0);
		const FVector From(-1450.0, 0.0, 330.0);
		const FVector2D Direction = UBoarDestinationMarkerWidget::GetScreenDirection(From, Rotation, Target, bInFront);
		const double Depth = FVector::DotProduct(Target - From, Rotation.Vector());
		const FBoarMarkerPlacement P = Place(bInFront, bInFront ? View * 0.5 + Direction * (960.0 / Depth) : FVector2D::ZeroVector, Direction);
		TestTrue(*FString::Printf(TEXT("向き%d度でも画面内"), Yaw), IsInside(P));
	}
	return true;
}

// 本番のLobbyのGameModeで、Lobbyの案内（ギアチップの説明・左上の目的・目的地マーカー）が有効になることを確かめる。
// Lobbyの状態を直接代入せず、実際の判定（BeginPlay）を通す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarLobbyDetectionTest, "REBoarGetch.Spec.ObjectiveGuide.LobbyDetection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarLobbyDetectionTest::RunTest(const FString& Parameters)
{
	auto RunCase = [this](const TCHAR* What, const TCHAR* GameModePath, bool bSameLevel, bool bExpectLobby)
	{
		auto* Instance = NewObject<UGameInstance>(GEngine);
		Instance->InitializeStandalone();
		UWorld* World = Instance->GetWorld();
		ON_SCOPE_EXIT
		{
			Instance->Shutdown();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		};

		World->SetGameMode(FURL(nullptr, *FString::Printf(TEXT("?game=%s"), GameModePath), TRAVEL_Absolute));
		auto* PC = World->SpawnActor<ABoarPlayerController>();
		if (!TestTrue(What, World->GetAuthGameMode() && World->GetAuthGameMode()->GetClass()->GetPathName() == GameModePath && PC))
			return;
		PC->InitPlayerState();
		PC->SetAsLocalPlayerController();
		const FString Package = World->GetOutermost()->GetName();
		PC->LobbyLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(bSameLevel
			? Package + TEXT(".") + FPackageName::GetShortName(Package) : FString(TEXT("/Game/Automation/L_Other.L_Other"))));

		UBoarStage01TutorialComponent* Chips = PC->Stage01Tutorial;
		UBoarGadgetLabTutorialComponent* Lab = PC->GadgetLabTutorial;
		auto* LabLevel = NewObject<UBoarLevelDestination>(Instance);
		LabLevel->Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Automation/L_AutomationLab.L_AutomationLab")));
		Lab->GadgetLabDestination = LabLevel;
		Chips->BeginPlay();
		Lab->BeginPlay();
		TestTrue(*FString::Printf(TEXT("%s：ギアチップの説明"), What), Chips->IsLobbyActive() == bExpectLobby);
		TestTrue(*FString::Printf(TEXT("%s：左上の目的とマーカー"), What), Lab->IsLobbyActive() == bExpectLobby);
		Lab->EndPlay(EEndPlayReason::RemovedFromWorld);
		Chips->EndPlay(EEndPlayReason::RemovedFromWorld);
	};

	const TCHAR* LobbyMode = TEXT("/Game/REBoarGetch/BP/Lobby/BP_GM_Lobby.BP_GM_Lobby_C");
	RunCase(TEXT("本番のLobbyのGameMode"), LobbyMode, true, true);
	RunCase(TEXT("LobbyLevelではないLevel"), LobbyMode, false, false);
	RunCase(TEXT("Stage"), TEXT("/Script/REBoarGetch.BoarGameMode"), true, false);
	return true;
}

// 保存済みの進行・試用対象・Tutorial設定・解放演出の変化に、左上の目的とギアチップの初回説明が従うことを確かめる。
// セーブは専用のスロットを使い、終了時に消す（ユーザーのセーブ・設定には触れない）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarObjectiveGuideTest, "REBoarGetch.Spec.ObjectiveGuide.Progress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarObjectiveGuideTest::RunTest(const FString& Parameters)
{
	using enum EBoarObjectiveGuide;
	auto* Catalog = LoadObject<UBoarTutorialCatalog>(nullptr, TEXT("/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog.DA_TutorialCatalog"));
	auto* Stage01Config = LoadObject<UStageConfig>(nullptr, TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config.DA_Stage01Config"));
	auto* Stage02Config = LoadObject<UStageConfig>(nullptr, TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig.DA_Stage02StageConfig"));
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C"));
	if (!TestTrue(TEXT("本番のAsset"), Catalog && Stage01Config && Stage02Config && NetClass && RadarClass))
		return false;

	TArray<FText> Errors;
	UBoarTutorialCatalog::CollectObjectiveGuideErrors(Catalog->ObjectiveGuides, Errors);
	TestEqual(TEXT("目的の文言に誤りが無い"), Errors.Num(), 0);
	for (const EBoarObjectiveGuide Id : {GoToFirstStage, GoToGadgetLab, UnlockRadar, CollectGearChips, EquipRadar, SelectRadarTrial, StartRadarTrial, GoToNextStage})
		TestNotNull(TEXT("すべての段階に文言がある"), Catalog->FindObjectiveGuide(Id));

	const FName NetId = NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition()->GadgetId;
	const UGadgetDataAsset* RadarDef = RadarClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	const FName RadarId = RadarDef->GadgetId;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	const FString SlotName = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->SaveSlotName = SlotName;
	Instance->GadgetCatalog = {NetClass, RadarClass};
	Instance->StageCatalog = {Stage01Config, Stage02Config};
	Instance->InitializeStandalone();
	Instance->bAutoTutorialEnabled = true;
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		UGameplayStatics::DeleteGameInSlot(SlotName, 0);
	};

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	if (!TestTrue(TEXT("施設とController"), Gadgets && Gadgets->IsInGadgetLab() && PC))
		return false;
	PC->InitPlayerState();
	PC->SetAsLocalPlayerController();
	PC->Tutorial->Catalog = Catalog;
	PC->Tutorial->BeginPlay();
	UBoarGadgetLabTutorialComponent* Lab = PC->GadgetLabTutorial;
	UBoarStage01TutorialComponent* Chips = PC->Stage01Tutorial;
	UBoarUIFlowComponent* Flow = PC->GetUIFlow();
	if (!TestTrue(TEXT("接続役"), Lab && Chips && Flow && PC->HUDPresenter))
		return false;
	Lab->BeginPlay();
	ON_SCOPE_EXIT { Lab->EndPlay(EEndPlayReason::RemovedFromWorld); };

	// 研究所へ遷移する入口と、別の施設の入口。マーカーは研究所の入口だけを指す。
	auto* LabLevel = NewObject<UBoarLevelDestination>(Instance);
	LabLevel->Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Automation/L_AutomationLab.L_AutomationLab")));
	Lab->GadgetLabDestination = LabLevel;
	auto* OtherPortal = World->SpawnActor<AHubPortal>();
	auto* LabPortal = World->SpawnActor<AHubPortal>();
	if (!TestTrue(TEXT("入口"), OtherPortal && LabPortal))
		return false;
	OtherPortal->Destination = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Automation/L_AutomationOther.L_AutomationOther")));
	LabPortal->DestinationAsset = LabLevel;
	auto ExpectMarker = [this, PC, LabPortal](const TCHAR* What, bool bShown)
	{
		TestTrue(What, PC->HUDPresenter->GetDestinationMarkerAnchor() == (bShown ? LabPortal->GetGuideMarkerAnchor() : nullptr));
	};

	auto EnterLobby = [Lab] { Lab->bLobbyActive = true; Lab->bLabActive = false; Lab->RefreshObjectiveGuide(); Lab->RefreshLabEntranceGuide(); };
	auto EnterLab = [Lab] { Lab->bLobbyActive = false; Lab->bLabActive = true; Lab->RefreshObjectiveGuide(); };
	auto Expect = [this, Lab, Catalog, PC](const TCHAR* What, EBoarObjectiveGuide Expected)
	{
		TestTrue(What, Lab->GetObjectiveGuide() == Expected);
		const FBoarObjectiveGuideText* Text = Catalog->FindObjectiveGuide(Expected);
		TestEqual(*FString::Printf(TEXT("%s（表示）"), What), PC->HUDPresenter->GetObjectiveTitle().ToString(), Text ? Text->Title.ToString() : FString());
	};
	auto ChipRequested = [PC] { return PC->Tutorial->GetQueuedTutorialIds().Contains(BoarStage01Tutorial::CoinReward)
		|| PC->Tutorial->GetActiveTutorialId() == BoarStage01Tutorial::CoinReward; };

	Lab->RefreshObjectiveGuide();
	Expect(TEXT("LobbyとGadget Lab以外では示さない"), None);
	EnterLobby();
	Expect(TEXT("新しいセーブ"), GoToFirstStage);
	ExpectMarker(TEXT("Stage 1のクリア前はマーカーを出さない"), false);

	// Clearの保存に失敗：目的もギアチップの説明も進めない。
	Chips->bLobbyActive = true;
	FStageRunData Run;
	Run.StageId = Stage01Config->StageId;
	Run.SpecialCoinIds.Add(Stage01Config->FirstClearRewardSpecialCoinId);
	AddExpectedError(TEXT("Progress could not be saved"), EAutomationExpectedErrorFlags::Contains, 0);
	Instance->bSaveLoadFailed = true;
	TestFalse(TEXT("Clearの保存に失敗"), Instance->CommitClearedRun(Run));
	Chips->EvaluateStandingRequests();
	TestFalse(TEXT("保存の失敗では初回説明を要求しない"), ChipRequested());
	Expect(TEXT("保存の失敗では進めない"), GoToFirstStage);
	ExpectMarker(TEXT("保存の失敗ではマーカーを出さない"), false);

	Instance->bSaveLoadFailed = false;
	TestTrue(TEXT("Clearを保存"), Instance->CommitClearedRun(Run));
	Chips->EvaluateStandingRequests();
	TestTrue(TEXT("Lobbyで報酬の初回説明を要求"), ChipRequested());
	TestFalse(TEXT("レーダーは未解放"), Instance->IsGadgetUnlocked(RadarId));
	if (RadarDef->RequiredSpecialCoinCount > 1)
		Expect(TEXT("不足している間は集める"), CollectGearChips);

	// 必要数までそろえる（数はガジェットの定義から）。
	for (int32 Index = 1; Index < RadarDef->RequiredSpecialCoinCount; ++Index)
		Run.SpecialCoinIds.Add(FName(*FString::Printf(TEXT("ObjectiveGuide_Chip_%d"), Index)));
	TestTrue(TEXT("ギアチップを保存"), Instance->CommitClearedRun(Run));
	Expect(TEXT("保存の通知で研究所へ"), GoToGadgetLab);
	ExpectMarker(TEXT("研究所の入口を指す"), true);
	Instance->bAutoTutorialEnabled = false;
	Instance->OnAutoTutorialEnabledChanged.Broadcast(false);
	ExpectMarker(TEXT("Tutorial OFFで消す"), false);
	Instance->bAutoTutorialEnabled = true;
	Instance->OnAutoTutorialEnabledChanged.Broadcast(true);
	ExpectMarker(TEXT("ONへ戻すと今の状態から出す"), true);
	// 研究所へのLevel遷移ではControllerごと作り直されるため、入った後の状態を作る。
	PC->HUDPresenter->SetDestinationMarker(nullptr, FText::GetEmpty());
	EnterLab();
	Expect(TEXT("研究所に入ると解放"), UnlockRadar);
	TestTrue(TEXT("必要数は定義の値を表示"), PC->HUDPresenter->GetObjectiveHint().ToString().Contains(FString::FromInt(RadarDef->RequiredSpecialCoinCount)));

	// 解放：保存の失敗では進めず、成功しても演出を閉じるまで保留する。
	Flow->bFacilityMenuOpen = true;
	Instance->bSaveLoadFailed = true;
	TestFalse(TEXT("解放の保存に失敗"), Gadgets->UnlockGadgetInLab(RadarId));
	Expect(TEXT("失敗では解放のまま"), UnlockRadar);
	Instance->bSaveLoadFailed = false;
	TestTrue(TEXT("解放を保存"), Gadgets->UnlockGadgetInLab(RadarId));
	Expect(TEXT("解放演出を閉じるまで進めない"), UnlockRadar);
	Lab->ReleaseObjectiveGuide();
	Expect(TEXT("演出を閉じたら装備"), EquipRadar);
	Flow->bFacilityMenuOpen = false;

	// 装備：後から外しても装備の案内へ戻らない。
	TArray<FName> Loadout;
	Loadout.Init(NAME_None, UGadgetComponent::GetGadgetSlotCount());
	Loadout[0] = NetId;
	Loadout[1] = RadarId;
	TestTrue(TEXT("装備を保存"), Instance->SaveGadgetLoadout(Loadout));
	Expect(TEXT("装備したら試用"), SelectRadarTrial);
	TestTrue(TEXT("装備した事実を記録"), Instance->IsTutorialCompleted(BoarGadgetLabTutorial::RadarEquipped));
	Loadout[1] = NAME_None;
	TestTrue(TEXT("外して保存"), Instance->SaveGadgetLoadout(Loadout));
	Expect(TEXT("外しても戻らない"), SelectRadarTrial);
	TestFalse(TEXT("装備画面の強調も出し直さない"), Lab->NeedsRadarEquip());

	// 試用対象の選択と試用完了は別。
	TestTrue(TEXT("試用対象に選ぶ"), Gadgets->SelectTestGadget(RadarId));
	Expect(TEXT("選んだだけなら試用へ"), StartRadarTrial);
	TestFalse(TEXT("選んだだけでは完了にしない"), Lab->IsRadarTrialCompleted());

	// Tutorial OFF/ON：OFFで元の表示、ONで今の状態から。確認済みはまとめて増やさない。
	const int32 AcknowledgedBefore = Instance->GetProgress()->AcknowledgedTutorialIds.Num();
	Instance->bAutoTutorialEnabled = false;
	Instance->OnAutoTutorialEnabledChanged.Broadcast(false);
	Expect(TEXT("OFFでは示さない"), None);
	TestTrue(TEXT("OFFの間も試用完了は記録"), Instance->SaveTutorialCompleted(Lab->TrialCompletedId));
	Expect(TEXT("OFFの間の進行でも示さない"), None);
	Instance->bAutoTutorialEnabled = true;
	Instance->OnAutoTutorialEnabledChanged.Broadcast(true);
	Expect(TEXT("ONで今の状態から"), GoToNextStage);
	TestEqual(TEXT("ONで確認済みを増やさない"), Instance->GetProgress()->AcknowledgedTutorialIds.Num(), AcknowledgedBefore);

	EnterLobby();
	Expect(TEXT("Lobbyへ戻っても同じ"), GoToNextStage);
	ExpectMarker(TEXT("解放済みならマーカーを出さない"), false);
	TestTrue(TEXT("次のStageへ挑戦"), Instance->SaveLastAttemptedStage(Stage02Config->StageId));
	Expect(TEXT("挑戦したら案内を終える"), None);

	// 古いセーブ：装備済みで記録が無くても飛ばし、読み込んだだけでは何も書き足さない。
	Instance->Progress->LastAttemptedStageId = NAME_None;
	Instance->Progress->CompletedTutorialIds.Reset();
	Instance->Progress->GadgetLoadout = {NetId, RadarId, NAME_None, NAME_None};
	Gadgets->ClearTestGadget();
	EnterLobby();
	Expect(TEXT("装備済みの古いセーブは試用から"), SelectRadarTrial);
	TestTrue(TEXT("読み込んだだけでは記録しない"), Instance->GetProgress()->CompletedTutorialIds.IsEmpty());
	return true;
}
#endif
