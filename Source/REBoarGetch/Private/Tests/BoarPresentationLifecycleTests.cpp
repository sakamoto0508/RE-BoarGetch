#if WITH_DEV_AUTOMATION_TESTS
#include "BoarPresentationTestDirectors.h"
#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationComponent.h"
#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerController.h"
#include "Presentation/Common/BoarPresentationTiming.h"
#include "Presentation/StageFlow/StageClearPresentationDirector.h"
#include "Presentation/StageFlow/StageIntroductionPresentationDirector.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPresentationLifecycleTest, "REBoarGetch.Spec.StagePresentation.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPresentationLifecycleTest::RunTest(const FString& Parameters)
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
	if (!PC || !Player)
		return false;
	PC->SetAsLocalPlayerController();
	PC->SetPawn(Player);

	// 通知の途中で再度完了を要求し、その場でDirectorを破棄しても通知は一度だけ。
	auto* Probe = World->SpawnActor<ABoarEndTestDirector>();
	if (!Probe)
		return false;
	int32 Notifications = 0;
	Probe->BeginPresentation(PC, FSimpleDelegate::CreateLambda([&]
	{
		++Notifications;
		Probe->FinishPresentation();
		Probe->Destroy();
	}));
	Probe->FinishPresentation();
	TestEqual(TEXT("同期破棄を伴う完了通知は一度だけ"), Notifications, 1);
	TestFalse(TEXT("通知中に破棄済み"), IsValid(Probe));

	auto* Over = PC->GameOverPresentation.Get();
	Over->DirectorClass = AGameOverPresentationDirector::StaticClass();
	TestFalse(TEXT("抽象クラスは生成できない"), Over->StartPresentation());
	TestFalse(TEXT("失敗後は監視しない"), Over->IsComponentTickEnabled());
	Over->DirectorClass = ABoarEarlyTestDirector::StaticClass();
	TestTrue(TEXT("Construction内の完了を取り込む"), Over->StartPresentation() &&
		Over->Phase == EGameOverPresentationPhase::Finished && !Over->IsComponentTickEnabled());
	Over->CancelPresentation();

	Over->DirectorClass = ABoarEndTestDirector::StaticClass();
	if (!TestTrue(TEXT("通常開始"), Over->StartPresentation()))
		return false;
	TestFalse(TEXT("二重開始を拒否"), Over->StartPresentation());
	const TWeakObjectPtr<AGameOverPresentationDirector> Old(Over->Director.Get());
	Over->CancelPresentation();
	TestFalse(TEXT("中断したDirectorは破棄"), Old.IsValid());
	if (!TestTrue(TEXT("中断後は再開可能"), Over->StartPresentation()))
		return false;
	Over->FinishFromDirector(Old);
	TestTrue(TEXT("中断前の通知を拒否"), Over->IsPresentationActive());
	auto* Current = Over->Director.Get();
	Current->FinishPresentation();
	Current->FinishPresentation();
	const float OriginalTimeout = Over->SafetyTimeout;
	Over->SafetyTimeout = 0.f;
	Over->TickComponent(0.f, LEVELTICK_All, &Over->PrimaryComponentTick);
	TestTrue(TEXT("完了優先でUI用Directorを保持"), Over->Director == Current &&
		Over->Phase == EGameOverPresentationPhase::Finished && !Over->IsComponentTickEnabled());
	Over->CancelPresentation();

	AddExpectedMessage(TEXT("[GameOver] 演出がタイムアウト"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2, false);
	for (bool bDestroy : {false, true})
	{
		Over->SafetyTimeout = bDestroy ? OriginalTimeout : 0.f;
		if (!Over->StartPresentation())
			return false;
		Current = Over->Director.Get();
		if (bDestroy)
			Current->Destroy();
		Over->TickComponent(0.f, LEVELTICK_All, &Over->PrimaryComponentTick);
		if (!bDestroy)
			Current->FinishPresentation();
		TestTrue(TEXT("監視終了後の遅延通知は無害"), Over->Phase == EGameOverPresentationPhase::Finished &&
			!Over->IsComponentTickEnabled());
		Over->CancelPresentation();
	}

	// 通常のCharacterでは実体化対象がないため、本番Directorが開始関数の中で完了する。
	auto* Intro = PC->StageIntroductionPresentation.Get();
	Intro->DirectorClass = LoadClass<AStageIntroductionPresentationDirector>(nullptr,
		TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageIntroductionPresentation.BP_StageIntroductionPresentation_C"));
	AddExpectedMessage(TEXT("[StageIntro] Playerが無い"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	TestTrue(TEXT("開始中の同期完了"), Intro->StartPresentation() && Intro->State == EStageIntroductionRequestState::Finished);
	TestFalse(TEXT("完了後の再要求は拒否"), Intro->StartPresentation());
	Intro->CancelPresentation();

	auto* Clear = PC->StageClearPresentation.Get();
	Clear->DirectorClass = LoadClass<AStageClearPresentationDirector>(nullptr,
		TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageClearPresentation.BP_StageClearPresentation_C"));
	TestTrue(TEXT("捕獲待ちでは未生成"), Clear->StartPresentation() && !Clear->Director &&
		Clear->Phase == EStageClearPresentationPhase::WaitingCapture);
	constexpr float HitchSeconds = 1.f;
	Clear->TickComponent(HitchSeconds, LEVELTICK_All, &Clear->PrimaryComponentTick);
	TestEqual(TEXT("待機時間に上限を適用"), Clear->TotalAge, BoarPresentationTiming::MaxFrameDeltaTime);
	if (!TestNotNull(TEXT("待機後のDirector"), Clear->Director.Get()))
		return false;
	Clear->Director->FinishPresentation();
	TestTrue(TEXT("Result用に保持"), Clear->Phase == EStageClearPresentationPhase::Finished && !Clear->IsComponentTickEnabled());
	Clear->CancelPresentation();

	auto* Arrival = PC->LobbyArrivalPresentation.Get();
	Arrival->DirectorClass = ABoarArrivalTestDirector::StaticClass();
	PC->SetStageInputBlocked(true);
	Arrival->StartPresentation();
	if (!TestTrue(TEXT("到着演出とTimerが有効"), Arrival->IsPresentationActive() &&
		World->GetTimerManager().IsTimerActive(Arrival->TimeoutTimer)))
		return false;
	Arrival->Director->FinishPresentation();
	Arrival->HandleTimeout();
	TestTrue(TEXT("到着完了で既存のロックを解除しない"), PC->IsMoveInputIgnored() && PC->IsLookInputIgnored());
	TestFalse(TEXT("完了でTimerを解除"), World->GetTimerManager().TimerExists(Arrival->TimeoutTimer));
	Arrival->StartPresentation();
	TestFalse(TEXT("到着演出は一度だけ"), Arrival->IsPresentationActive());
	PC->SetStageInputBlocked(false);
	TestFalse(TEXT("最後の解除で移動可能"), PC->IsMoveInputIgnored());

	auto* Timed = NewObject<ULobbyArrivalPresentationComponent>(PC);
	Timed->RegisterComponent();
	Timed->DirectorClass = ABoarArrivalTestDirector::StaticClass();
	Timed->StartPresentation();
	const TWeakObjectPtr<ALobbyArrivalPresentationDirector> Late(Timed->Director.Get());
	AddExpectedMessage(TEXT("秒以内に完了しなかったため"), ELogVerbosity::Warning);
	Timed->HandleTimeout();
	Timed->FinishFromDirector(Late);
	TestTrue(TEXT("時間切れで到着演出を打ち切る"), !Late.IsValid() && !PC->IsMoveInputIgnored()
		&& !World->GetTimerManager().TimerExists(Timed->TimeoutTimer));

	// 別の到着要求ではステージ側を先に解除し、Level終了で残りのロックを戻す。
	auto* Pending = NewObject<ULobbyArrivalPresentationComponent>(PC);
	Pending->RegisterComponent();
	Pending->BeginPlay();
	Pending->DirectorClass = ABoarArrivalTestDirector::StaticClass();
	Pending->StartPresentation();
	PC->SetStageInputBlocked(true);
	PC->SetStageInputBlocked(false);
	TestTrue(TEXT("到着演出分のロックは残る"), PC->IsMoveInputIgnored());
	const TWeakObjectPtr<ALobbyArrivalPresentationDirector> Active(Pending->Director.Get());
	Pending->EndPlay(EEndPlayReason::LevelTransition);
	TestTrue(TEXT("EndPlayで破棄・解除"), !Active.IsValid() && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored()
		&& !World->GetTimerManager().TimerExists(Pending->TimeoutTimer));
	return true;
}
#endif
