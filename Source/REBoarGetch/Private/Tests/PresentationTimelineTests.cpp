#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/Common/BoarPresentationDirector.h"
#include "Presentation/StageFlow/GameOverPresentationDirector.h"
#include "Presentation/StageFlow/StageClearPresentationDirector.h"
#include "Sound/SoundBase.h"

#if WITH_EDITOR
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_CallFunction.h"
#endif

// 演出の段階（MakePresentationSteps）の進め方と、本番のクリア・ゲームオーバー演出の段取りを確かめる。
// 各段階の中身（カメラ・Montage・VFX）はPlayerとWorldが要るため、ここでは順番・時刻・設定だけを見る。

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationTimelineStepTest, "REBoarGetch.Spec.PresentationTimeline.FindStepEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationTimelineStepTest::RunTest(const FString& Parameters)
{
	const TArray<FBoarPresentationStep> Steps = {
		{ TEXT("A"), 0.f, nullptr },
		{ TEXT("B"), .5f, nullptr },
		{ TEXT("C"), .5f, nullptr },
		{ TEXT("D"), 1.f, nullptr },
	};

	TestEqual(TEXT("0秒の段階は開始と同時に実行する"), ABoarPresentationDirector::FindStepEnd(Steps, 0, 0.f), 1);
	TestEqual(TEXT("時刻前の段階は実行しない"), ABoarPresentationDirector::FindStepEnd(Steps, 1, .49f), 1);
	TestEqual(TEXT("同じ時刻の段階はまとめて実行する"), ABoarPresentationDirector::FindStepEnd(Steps, 1, .5f), 3);
	TestEqual(TEXT("大きく進んだら残りを全部実行する"), ABoarPresentationDirector::FindStepEnd(Steps, 1, 10.f), 4);
	TestEqual(TEXT("実行済みより前には戻らない"), ABoarPresentationDirector::FindStepEnd(Steps, 3, 0.f), 3);
	return true;
}

namespace PresentationTimelineTests
{
	/** 演出BPのグラフに残っている関数呼び出しの数（段取りはC++にあるので0のはず）。 */
	int32 CountGraphCalls(UClass* Class)
	{
		int32 Count = 0;
#if WITH_EDITOR
		if (const UBlueprint* BP = Class ? Cast<UBlueprint>(Class->ClassGeneratedBy) : nullptr)
			for (const UEdGraph* Graph : BP->UbergraphPages)
				if (Graph)
					for (const UEdGraphNode* Node : Graph->Nodes)
						Count += Cast<UK2Node_CallFunction>(Node) != nullptr;
#endif
		return Count;
	}

	/** 段階を名前の並びにします。 */
	FString JoinNames(const TArray<FBoarPresentationStep>& Steps)
	{
		TArray<FString> Names;
		for (const FBoarPresentationStep& Step : Steps)
			Names.Add(Step.Name.ToString());
		return FString::Join(Names, TEXT(","));
	}

	/** 時刻が前の段階より戻っていないか。 */
	bool IsInTimeOrder(const TArray<FBoarPresentationStep>& Steps)
	{
		for (int32 Index = 1; Index < Steps.Num(); ++Index)
			if (Steps[Index].Time < Steps[Index - 1].Time)
				return false;
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationTimelineAssetsTest, "REBoarGetch.Spec.PresentationTimeline.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationTimelineAssetsTest::RunTest(const FString& Parameters)
{
	using namespace PresentationTimelineTests;

	UClass* ClearClass = LoadClass<AStageClearPresentationDirector>(nullptr,
		TEXT("/Game/REBoarGetch/BP/Presentation/BP_StageClearPresentation.BP_StageClearPresentation_C"));
	if (TestNotNull(TEXT("本番のクリア演出BP"), ClearClass))
	{
		// 段階を作るだけで実行はしない（ActionはCDOを捕まえるが呼ばない）。
		auto* Clear = GetMutableDefault<AStageClearPresentationDirector>(ClearClass);
		const TArray<FBoarPresentationStep> Steps = Clear->MakePresentationSteps();
		TestEqual(TEXT("クリア演出の段階の順番"), JoinNames(Steps),
			FString(TEXT("VictoryShot,VictoryPose,VictoryJumpSound,StarBurst,Glow,Dissolve,CameraRetreat,ScreenFadeOut,Finish")));
		TestTrue(TEXT("クリア演出の時刻が順に並ぶ"), IsInTimeOrder(Steps));
		TestTrue(TEXT("データ化は後退より前に終わる"),
			Clear->Timeline.DissolveTime + Clear->Timeline.DissolveDuration <= Clear->Timeline.CameraRetreatTime);
		TestTrue(TEXT("暗転が終わってから演出を終える"),
			Clear->Timeline.ScreenFadeOutTime + Clear->Timeline.ScreenFadeOutDuration <= Clear->Timeline.FinishTime);
		TestNotNull(TEXT("クリアのジングル"), Clear->VictoryJingle.Get());
		TestNotNull(TEXT("勝利ポーズのジャンプ音"), Clear->VictoryJumpSound.Get());
		TestNotNull(TEXT("転送完了の音"), Clear->TransferCompleteSound.Get());
		TestEqual(TEXT("クリア演出BPのグラフに処理が残っていない"), CountGraphCalls(ClearClass), 0);
	}

	UClass* OverClass = LoadClass<AGameOverPresentationDirector>(nullptr,
		TEXT("/Game/REBoarGetch/BP/Presentation/BP_GameOverPresentation.BP_GameOverPresentation_C"));
	if (TestNotNull(TEXT("本番のゲームオーバー演出BP"), OverClass))
	{
		auto* Over = GetMutableDefault<AGameOverPresentationDirector>(OverClass);
		const TArray<FBoarPresentationStep> Steps = Over->MakePresentationSteps();
		TestEqual(TEXT("ゲームオーバー演出の段階の順番"), JoinNames(Steps),
			FString(TEXT("Impact,Noise,DownAnimation,GadgetGlowAndHUD,Warning,SystemDownSound,CameraPullBack,BodyFall,Finish")));
		TestTrue(TEXT("ゲームオーバー演出の時刻が順に並ぶ"), IsInTimeOrder(Steps));
		TestNotNull(TEXT("衝撃音"), Over->ImpactSound.Get());
		TestNotNull(TEXT("ノイズ音"), Over->NoiseSound.Get());
		TestNotNull(TEXT("システムダウン音"), Over->SystemDownSound.Get());
		TestNotNull(TEXT("倒れ込む音"), Over->BodyFallSound.Get());
		TestEqual(TEXT("ゲームオーバー演出BPのグラフに処理が残っていない"), CountGraphCalls(OverClass), 0);
	}
	return true;
}
#endif
