#include "Misc/AutomationTest.h"
#include "ACFCameraProfiler.h"

#if WITH_DEV_AUTOMATION_TESTS && ACF_WITH_PROFILER

#include "ACFCameraTestEnvironment.h"
#include "Core/ACFCameraTestUtils.h"
#include "ACFCameraZone.h"
#include "ACFCameraZoneComponent.h"
#include "ACFCameraZoneSubsystem.h"
#include "Components/BoxComponent.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

/**
 * カメラゾーンのフレーム処理（UACFCameraZoneSubsystem::Tick）の、0 / 10 / 50 / 100 / 250 / 500 個のゾーンと 1 / 2 人のローカル
 * プレイヤーでの負荷（README のカメラゾーンの章「性能」）。回帰テストではない: -ACFProfile のとき（profile のコンテキスト）だけ動き、
 * 結果を Saved/ACFProfile/ に書く。安定したフレームが確保したときだけ失敗する。
 *
 * 実際のプレイヤーの Pawn を、マップのずっと下にある箱のゾーンの格子に入れる。サブシステムの Tick を直接呼ぶ（間に Engine のフレーム
 * は無い）ので、各標本はちょうど全てのプレイヤーのゾーンの更新1回分。シナリオ:
 *   Inside  - 全ての Pawn が2〜3個の重なったゾーンの中にいて、選択とゾーンの要求は変わらない（普通のフレーム）
 *   Outside - 全ての Pawn が全てのゾーンの外（全ての形を判定し、候補は無い）
 *   Walking - 最初の Pawn が格子を1フレームに 6 cm ずつ歩く（選択・要求の変化がときどき起きる）
 * 時間: 60 回の暖機の後に 1500 回の更新を計り、Tick の周りで FPlatformTime::Cycles64。ゾーンの負荷の数（形・Resolver・要求、
 * UACFCameraZoneSubsystem::SetCostRecording）は別の回で。確保: Profiler のスコープの下で、ACF の確保の数え方
 * （FACFCameraAllocationCounter）で 300 回の更新。
 */
namespace ACFZoneBench
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	const FVector Origin(0.0, 0.0, -400000.0);
	constexpr double Cell = 1000.0;
	constexpr int32 Columns = 25;
	constexpr float Dt = 1.f / 60.f;

	struct FRow
	{
		int32 Players = 0;
		int32 Zones = 0;
		FString Scenario;
		FACFCameraProfileStats TickUs;
		double GeometryUs = 0.0;
		double ResolverUs = 0.0;
		double RequestUs = 0.0;
		double ZonesTested = 0.0;
		double Candidates = 0.0;
		uint32 Allocations = 0;
		bool bCountedAllocations = false;
	};

	static FVector CellCenter(int32 Index)
	{
		return Origin + FVector((Index % Columns) * Cell, (Index / Columns) * Cell, 0.0);
	}

	/** N 個のゾーン: 1マスに1つ、半分の Extent は 450..700 cm（隣と重なる）、優先度は 0..2。 */
	static void SpawnZones(UWorld* World, int32 Count, UACFCameraPreset* Preset, TArray<TWeakObjectPtr<AActor>>& Out)
	{
		FRandomStream Random(7300 + Count);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 I = 0; I < Count; ++I)
		{
			AACFCameraZone* Zone = World->SpawnActor<AACFCameraZone>(CellCenter(I), FRotator(0.0, Random.FRandRange(0.0, 45.0), 0.0), Params);
			Zone->GetBox()->SetBoxExtent(FVector(Random.FRandRange(450.0, 700.0), Random.FRandRange(450.0, 700.0), 400.0), false);
			Zone->GetZone()->ZonePriority = I % 3;
			Zone->GetZone()->Preset = Preset;
			Out.Add(Zone);
		}
	}

	static double CyclesToUs(uint64 Cycles) { return FPlatformTime::ToMilliseconds64(Cycles) * 1000.0; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneBenchTest, "ActionCameraFramework.Profile.Zones", ACFZoneBench::Flags)
bool FACFZoneBenchTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneBench;
	if (!FParse::Param(FCommandLine::Get(), TEXT("ACFProfile")))
	{
		AddInfo(TEXT("Skipped: camera zone measurement, run with -ACFProfile."));
		return true;
	}
	UWorld* World = ACFTestEnvironment::FindGameWorld();
	UACFCameraZoneSubsystem* Zones = World ? World->GetSubsystem<UACFCameraZoneSubsystem>() : nullptr;
	APlayerController* PC1 = World ? World->GetFirstPlayerController() : nullptr;
	if (!Zones || !PC1 || !PC1->GetPawn() || Zones->GetNumZones() > 10)
	{
		AddWarning(TEXT("Skipped: needs a game World with the first player's pawn (and no more than the sample zones)."));
		return true;
	}
	ACFTestEnvironment::ExpectHostWidgetErrorForExtraLocalPlayers(*this);
	const int32 BaseZones = Zones->GetNumZones(); // L_ACFCameraTest のサンプルのゾーン。格子から遠い
	TStrongObjectPtr<UACFCameraPreset> Preset(ACFTests::MakeFixedPreset(Origin + FVector(0.0, 0.0, 1500.0), 70.f));
	const bool bCounter = FACFCameraAllocationCounter::Install();
	FACFCameraProfiler Profiler;
	uint64 ProfileFrame = 90000000ull;

	struct FSaved { TWeakObjectPtr<APawn> Pawn; FVector Location; FRotator Rotation; };
	TArray<FSaved> Saved;
	Saved.Add({ PC1->GetPawn(), PC1->GetPawn()->GetActorLocation(), PC1->GetPawn()->GetActorRotation() });
	ULocalPlayer* Second = nullptr;
	TArray<FRow> Rows;
	const int32 Counts[] = { 0, 10, 50, 100, 250, 500 };

	for (int32 NumPlayers = 1; NumPlayers <= 2; ++NumPlayers)
	{
		if (NumPlayers == 2)
		{
			FString Error;
			Second = World->GetGameInstance()->CreateLocalPlayer(FPlatformUserId::CreateFromInternalId(1), Error, true);
			APawn* Pawn2 = Second && Second->PlayerController ? Second->PlayerController->GetPawn() : nullptr;
			if (!Pawn2)
			{
				AddWarning(FString::Printf(TEXT("No second local player with a pawn (%s): 2-player rows skipped."), *Error));
				break;
			}
		}
		TArray<APawn*> Pawns = { PC1->GetPawn() };
		if (NumPlayers == 2)
		{
			Pawns.Add(Second->PlayerController->GetPawn());
		}
		for (const int32 Count : Counts)
		{
			TArray<TWeakObjectPtr<AActor>> Spawned;
			SpawnZones(World, Count, Preset.Get(), Spawned);
			for (const TCHAR* Scenario : { TEXT("Inside"), TEXT("Outside"), TEXT("Walking") })
			{
				const bool bInside = FCString::Strcmp(Scenario, TEXT("Inside")) == 0;
				const bool bWalking = FCString::Strcmp(Scenario, TEXT("Walking")) == 0;
				auto Place = [&](int32 Step)
				{
					for (int32 P = 0; P < Pawns.Num(); ++P)
					{
						FVector Where = bInside && Count > 0 ? CellCenter(FMath::Min(P * 7 + 1, Count - 1)) + FVector(Cell * 0.5, 0.0, 0.0) // 2つのマスの間: 重なっている
							: Origin + FVector(-5000.0, -5000.0 - P * 1000.0, 0.0);
						if (bWalking && P == 0)
						{
							Where = Origin + FVector(-600.0 + Step * 6.0, Cell * 0.5, 0.0); // 最初の行に沿って1フレームに 6 cm
						}
						Pawns[P]->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
					}
				};
				int32 Step = 0;
				for (int32 I = 0; I < 60; ++I) // 暖機: 移動の後の最初の更新はテレポートで、要求が出る
				{
					Place(Step++);
					Zones->Tick(Dt);
				}
				TArray<double> Us;
				Us.Reserve(1500);
				for (int32 I = 0; I < 1500; ++I)
				{
					Place(Step++);
					const uint64 T0 = FPlatformTime::Cycles64();
					Zones->Tick(Dt);
					Us.Add(CyclesToUs(FPlatformTime::Cycles64() - T0));
				}
				FRow Row;
				Row.Players = NumPlayers;
				Row.Zones = Count;
				Row.Scenario = Scenario;
				Row.TickUs = FACFCameraProfileStats::Compute(Us);
				// 内訳の回（数えるものが自分の Cycles64 の呼び出しを足すので、上の合計には使わない）。
				Zones->SetCostRecording(true);
				for (int32 I = 0; I < 500; ++I)
				{
					Place(Step++);
					Zones->Tick(Dt);
				}
				const FACFCameraZoneCost Cost = Zones->GetCost();
				Zones->SetCostRecording(false);
				const double Updates = FMath::Max(Cost.Updates, 1);
				Row.GeometryUs = CyclesToUs(Cost.GeometryCycles) / Updates;
				Row.ResolverUs = CyclesToUs(Cost.ResolverCycles) / Updates;
				Row.RequestUs = CyclesToUs(Cost.RequestCycles) / Updates;
				Row.ZonesTested = Cost.ZonesTested / Updates;
				Row.Candidates = Cost.Candidates / Updates;
				if (bCounter && !bWalking)
				{
					Profiler.Start(512);
					FACFCameraAllocationCounter::SetCounting(true);
					for (int32 I = 0; I < 300; ++I)
					{
						Place(Step++);
						FACFCameraProfiler::FActiveScope Scope(&Profiler, ProfileFrame++, Dt, /*bIsEvaluation*/ true, /*bBackground*/ false);
						Zones->Tick(Dt);
					}
					FACFCameraAllocationCounter::SetCounting(false);
					for (int32 I = 0; I < Profiler.Num(); ++I)
					{
						Row.Allocations += Profiler.GetFrame(I).Allocations;
					}
					Profiler.Stop();
					Row.bCountedAllocations = true;
					TestEqual(FString::Printf(TEXT("%d player(s), %d zones, %s: no allocation in 300 steady updates"), NumPlayers, Count, Scenario), Row.Allocations, 0u);
				}
				Rows.Add(Row);
			}
			for (const TWeakObjectPtr<AActor>& Actor : Spawned)
			{
				if (Actor.IsValid())
				{
					Actor->Destroy();
				}
			}
			TestEqual(FString::Printf(TEXT("%d zones removed"), Count), Zones->GetNumZones(), BaseZones);
		}
	}

	// 戻す: Pawn を元の場所に、2人目のプレイヤーを外し、もう1回の更新でゾーンの要求を解放する。
	for (const FSaved& S : Saved)
	{
		if (S.Pawn.IsValid())
		{
			S.Pawn->SetActorLocation(S.Location, false, nullptr, ETeleportType::TeleportPhysics);
			S.Pawn->SetActorRotation(S.Rotation);
		}
	}
	if (Second)
	{
		Zones->RemovePlayer(Second);
		ACFTestEnvironment::RemoveLocalPlayer(Second);
	}
	Zones->Tick(Dt);

	FString Table;
	for (const FRow& R : Rows)
	{
		Table += FString::Printf(TEXT("| %d | %d | %s | %.2f | %.2f | %.2f | %.2f | %.2f | %.2f | %.0f | %.1f | %s |\n"), R.Players, R.Zones, *R.Scenario, R.TickUs.Median, R.TickUs.P95, R.TickUs.Max,
			R.GeometryUs, R.ResolverUs, R.RequestUs, R.ZonesTested, R.Candidates, R.bCountedAllocations ? *FString::FromInt(R.Allocations) : TEXT("-"));
	}
	const FString Text = FString::Printf(TEXT("# Camera Zone frame driver cost\n\n")
		TEXT("Environment: %s, map %s, %s. Development editor binary (not Shipping). UACFCameraZoneSubsystem::Tick called directly; 1500 measured updates per row after 60 warm-up updates; ")
		TEXT("breakdown from 500 more updates with the cost counters (per player update); allocations from 300 updates with the ACF allocation counter. The %d sample zones of the map are registered too (far away).\n\n")
		TEXT("| players | zones | scenario | Tick p50 us | p95 | max | geometry us / update | resolver us | request us | zones tested / update | candidates / update | allocations (300 updates) |\n")
		TEXT("|---|---|---|---|---|---|---|---|---|---|---|---|\n%s"),
		GIsEditor ? TEXT("editor") : TEXT("-game"), *World->GetMapName(), FApp::CanEverRender() ? TEXT("rendering") : TEXT("-NullRHI"), BaseZones, *Table);
	FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("ACFProfile") / TEXT("Zone_Cost.md")));
	AddInfo(Text);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && ACF_WITH_PROFILER
