#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "UI/StageSelect/BoarStagePreviewActor.h"

// Stage選択ジオラマの撮影負荷の計測。値の合否は判定せず、ログへ出すだけ（実GPUの -game で実行する）。
//   UnrealEditor.exe <uproject> /Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign -game -windowed -ResX=1920 -ResY=1080
//     "-ExecCmds=Automation RunTests REBoarGetch.Perf.StageDioramaCapture" "-TestExit=Automation Test Queue Empty"
// 回転を止めた状態（従来の静止画と同じ負荷）を基準に、毎フレーム撮影・30回/秒・15回/秒の差を比べる。

namespace StageDioramaCapturePerf
{
	/** 計測するジオラマ（部品が多く背の高いStage 1）。 */
	const TCHAR* DioramaClass = TEXT("/Game/REBoarGetch/UI/StagePreview/BP_Stage01_Diorama.BP_Stage01_Diorama_C");
	/** ゲームと同じく画面外に置く位置（cm）。 */
	const FVector SpawnLocation(0, 0, -100000);
	/** 生成直後の撮り直しが終わるまで待つフレーム数。 */
	constexpr int32 SettleFrames = 180;
	/** 設定を切り替えてから計測を始めるまでのフレーム数。 */
	constexpr int32 WarmupFrames = 60;
	/** 1条件あたりの計測フレーム数。 */
	constexpr int32 SampleFrames = 600;

	/** 計測条件。CaptureRateが負なら回転を止める。 */
	struct FMode
	{
		const TCHAR* Name;
		float CaptureRate;
	};
	const FMode Modes[] = {{TEXT("回転停止（従来の静止画と同じ）"), -1.f}, {TEXT("回転・毎フレーム撮影"), 0.f},
		{TEXT("回転・30回/秒撮影"), 30.f}, {TEXT("回転・15回/秒撮影"), 15.f}, {TEXT("回転停止（再確認）"), -1.f}};

	class FMeasureCommand : public IAutomationLatentCommand
	{
	public:
		explicit FMeasureCommand(FAutomationTestBase* InTest) : Test(InTest) {}

		virtual bool Update() override
		{
			if (!bSpawned)
			{
				bSpawned = true;
				return Spawn();
			}

			if (!Actor.IsValid())
			{
				Test->AddError(TEXT("計測中にジオラマが破棄されました。"));
				return true;
			}

			if (++Frame <= (Mode == INDEX_NONE ? SettleFrames : WarmupFrames))
				return false;

			if (Mode != INDEX_NONE)
			{
				// stat unitの各フレームの生の値（ms）。平滑化済みの値は条件の切り替えをまたいで尾を引くため使わない。
				const FStatUnitData* Unit = Viewport.IsValid() ? Viewport->GetStatUnitData() : nullptr;
				if (!Unit)
				{
					Test->AddError(TEXT("stat unitの値を取得できません。"));
					Actor->Destroy();
					return true;
				}
				Gpu += Unit->RawGPUFrameTime[0];
				Game += Unit->RawGameThreadTime;
				Render += Unit->RawRenderThreadTime;
				Delta += Unit->RawFrameTime;
				if (++Samples < SampleFrames)
					return false;

				const FString Line = FString::Printf(TEXT("[DioramaPerf] %s: GPU %.3f ms, Game %.3f ms, Render %.3f ms, Frame %.3f ms"),
					Modes[Mode].Name, Gpu / Samples, Game / Samples, Render / Samples, Delta / Samples);
				Test->AddInfo(Line);
				UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
			}

			if (++Mode >= UE_ARRAY_COUNT(Modes))
			{
				Actor->Destroy();
				return true;
			}

			// 計測条件を切り替える。回転の再開は最初のTickで撮影するため、切り替え直後は計測しない。
			Actor->TurntableCaptureRate = FMath::Max(Modes[Mode].CaptureRate, 0.f);
			Actor->SetTurntableActive(Modes[Mode].CaptureRate >= 0.f);
			Frame = Samples = 0;
			Gpu = Game = Render = Delta = 0.;
			return false;
		}

	private:
		bool Spawn()
		{
			UWorld* World = nullptr;
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
				if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
					World = Context.World();

			UClass* Class = LoadClass<ABoarStagePreviewActor>(nullptr, DioramaClass);
			if (!World || !Class)
			{
				Test->AddError(TEXT("ゲームWorldまたはジオラマのClassがありません。-gameで実行してください。"));
				return true;
			}

			// 垂直同期とフレーム上限があるとGPU時間ではなく待ち時間を測ってしまうため外す。stat unitは計測値の更新に必要。
			for (const TCHAR* Command : {TEXT("r.VSync 0"), TEXT("t.MaxFPS 0"), TEXT("stat unit")})
				GEngine->Exec(World, Command);
			Viewport = World->GetGameViewport();

			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Actor = World->SpawnActor<ABoarStagePreviewActor>(Class, SpawnLocation, FRotator::ZeroRotator, Params);
			if (!Actor.IsValid() || !Actor->CreatePreview())
			{
				Test->AddError(TEXT("ジオラマの撮影を開始できませんでした。"));
				return true;
			}

			Frame = 0;
			return false;
		}

		FAutomationTestBase* Test;
		TWeakObjectPtr<ABoarStagePreviewActor> Actor;
		/** stat unitの値を持つゲーム画面。 */
		TWeakObjectPtr<UGameViewportClient> Viewport;
		bool bSpawned = false;
		int32 Mode = INDEX_NONE;
		int32 Frame = 0;
		int32 Samples = 0;
		double Gpu = 0.;
		double Game = 0.;
		double Render = 0.;
		double Delta = 0.;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaCapturePerfTest, "REBoarGetch.Perf.StageDioramaCapture",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)

bool FStageDioramaCapturePerfTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(StageDioramaCapturePerf::FMeasureCommand(this));
	return true;
}
#endif
