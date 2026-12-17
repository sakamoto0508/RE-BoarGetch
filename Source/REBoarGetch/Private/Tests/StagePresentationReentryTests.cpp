#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Presentation/StageFlow/GameOverPresentationComponent.h"
#include "Presentation/StageFlow/StageClearPresentationComponent.h"
#include "Presentation/StageFlow/StageIntroductionPresentationComponent.h"
#include "Engine/World.h"
#include "Presentation/StageFlow/GameOverPresentationDirector.h"
#include "Presentation/StageFlow/StageClearPresentationDirector.h"
#include "Presentation/StageFlow/StageIntroductionPresentationDirector.h"
#include "Tests/ReentryTestProbe.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStagePresentationReentryTest, "REBoarGetch.Spec.StagePresentation.Reentry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStagePresentationReentryTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto Verify = [&]<typename TComponent, typename TDirector, typename TPhase>(TComponent& Component,
		TObjectPtr<TDirector>& Director, TPhase& Phase, const TCHAR* AssetPath)
	{
		UClass* Class = LoadClass<TDirector>(nullptr, AssetPath);
		if (!TestNotNull(TEXT("本番の演出BP"), Class))
			return;
		TDirector* Previous = World->SpawnActor<TDirector>(Class);
		TDirector* Current = World->SpawnActor<TDirector>(Class);
		if (!TestNotNull(TEXT("古いDirector"), Previous) || !TestNotNull(TEXT("現在のDirector"), Current))
			return;

		Director = Current;
		Phase = TPhase::Playing;
		Component.FinishFromDirector(TWeakObjectPtr<TDirector>(Previous));
		TestTrue(TEXT("生存中でも古いDirectorの通知は無視する"), Phase == TPhase::Playing);

		UReentryTestProbe* Probe = NewObject<UReentryTestProbe>();
		bool bSawDestroy = false;
		Probe->OnDestroyed = [&]
		{
			bSawDestroy = true;
			TestTrue(TEXT("破棄通知より先に状態と参照を外す"), Phase == TPhase::Idle && !Director);
			Component.FinishFromDirector(TWeakObjectPtr<TDirector>(Current));
			Component.CancelPresentation();
		};
		Current->OnDestroyed.AddUniqueDynamic(Probe, &UReentryTestProbe::HandleDestroyed);
		Component.CancelPresentation();
		TestTrue(TEXT("破棄中の完了・キャンセル再入を確認した"), bSawDestroy);
		TestTrue(TEXT("キャンセル後も完了扱いにならない"), Phase == TPhase::Idle && !Director);

		Director = Previous;
		Phase = TPhase::Playing;
		Component.FinishFromDirector(TWeakObjectPtr<TDirector>(Previous));
		Component.FinishFromDirector(TWeakObjectPtr<TDirector>(Previous));
		TestTrue(TEXT("完了後は表示に必要なDirectorを保持する"), Phase == TPhase::Finished && Director == Previous);
		Component.CancelPresentation();
	};

	auto* Clear = NewObject<UStageClearPresentationComponent>();
	auto* Over = NewObject<UGameOverPresentationComponent>();
	auto* Intro = NewObject<UStageIntroductionPresentationComponent>();
	Verify(*Clear, Clear->Director, Clear->Phase, TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageClearPresentation.BP_StageClearPresentation_C"));
	Verify(*Over, Over->Director, Over->Phase, TEXT("/Game/REBoarGetch/BP/Presentation/BP_GameOverPresentation.BP_GameOverPresentation_C"));
	Verify(*Intro, Intro->Director, Intro->State, TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageIntroductionPresentation.BP_StageIntroductionPresentation_C"));
	return true;
}
#endif
