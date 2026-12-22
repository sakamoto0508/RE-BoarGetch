#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Capture/CaptureComponent.h"
#include "Core/BoarInitializationContext.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Gadget/BoarRadarGadget.h"
#include "Gadget/BoarRadarMath.h"
#include "Gadget/GadgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "TimerManager.h"

namespace BoarRadarTests
{
	constexpr float Tolerance = 1.0e-4f;

	UWorld* CreateTestWorld()
	{
		const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Initialization);
		if (World)
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		return World;
	}

	void DestroyTestWorld(UWorld* World)
	{
		if (!World)
			return;
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	}

	FBoarRadarCandidate MakeCandidate(const AActor* Actor, float Strength, float Distance = 1000.0f)
	{
		FBoarRadarCandidate Candidate;
		Candidate.Actor = Actor;
		Candidate.Signal.Distance = Distance;
		Candidate.Signal.Strength = Strength;
		return Candidate;
	}
}

// 探知強度の計算：距離係数（3D直線距離の線形減衰）×方向係数（水平の内積補間・真上/真下は中立値）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarMathTest, "REBoarGetch.Spec.Radar.Math",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarMathTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarTests;
	const FBoarRadarSignalSettings Settings;
	const FVector Origin = FVector::ZeroVector;
	const FVector Forward = FVector::ForwardVector;
	auto Strength = [&](const FVector& Target, const FBoarRadarSignalSettings& Use = FBoarRadarSignalSettings())
	{
		return FBoarRadarMath::ComputeSignal(Origin, Forward, Target, Use).Strength;
	};

	TestEqual(TEXT("初期の最大探知距離は4000cm"), Settings.MaxDetectionRange, 4000.0f);
	TestEqual(TEXT("初期の背後係数は0.3"), Settings.MinDirectionFactor, 0.3f);

	// 20mの各方向。
	TestEqual(TEXT("20m・正面は0.5"), Strength(FVector(2000, 0, 0)), 0.5f, Tolerance);
	TestEqual(TEXT("20m・側面は0.325"), Strength(FVector(0, 2000, 0)), 0.325f, Tolerance);
	TestEqual(TEXT("20m・反対側の側面も0.325"), Strength(FVector(0, -2000, 0)), 0.325f, Tolerance);
	TestEqual(TEXT("20m・背面は0.15"), Strength(FVector(-2000, 0, 0)), 0.15f, Tolerance);
	TestEqual(TEXT("20m・真上は0.325"), Strength(FVector(0, 0, 2000)), 0.325f, Tolerance);
	TestEqual(TEXT("20m・真下は0.325"), Strength(FVector(0, 0, -2000)), 0.325f, Tolerance);

	// 探知範囲の境界。
	TestEqual(TEXT("40mちょうどは0"), Strength(FVector(4000, 0, 0)), 0.0f, Tolerance);
	TestEqual(TEXT("40mより遠い対象は0"), Strength(FVector(5000, 0, 0)), 0.0f, Tolerance);
	TestEqual(TEXT("0mは距離係数1"), FBoarRadarMath::ComputeDistanceFactor(0.0f, 4000.0f), 1.0f, Tolerance);

	// 探知距離が0以下でも0除算・非数にならず、強度は0。
	for (const float Range : {0.0f, -100.0f})
	{
		FBoarRadarSignalSettings Bad;
		Bad.MaxDetectionRange = Range;
		const FBoarRadarSignal Signal = FBoarRadarMath::ComputeSignal(Origin, Forward, FVector(100, 0, 0), Bad);
		TestEqual(FString::Printf(TEXT("探知距離%.0fでは強度0"), Range), Signal.Strength, 0.0f);
		TestTrue(TEXT("非数にならない"), FMath::IsFinite(Signal.Strength) && FMath::IsFinite(Signal.DistanceFactor));
	}

	// 水平差分が極小の対象は中立値。境界の外側は中立値から向きによる値へ滑らかに補間する。
	const float Neutral = FBoarRadarMath::ComputeNeutralDirectionFactor(Settings);
	TestEqual(TEXT("中立値は側面と同じ0.65"), Neutral, 0.65f, Tolerance);
	TestEqual(TEXT("水平差分が極小なら中立値"), FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(0.001, 0, 2000), Settings), Neutral, Tolerance);
	TestEqual(TEXT("中立範囲の内側は背後でも中立値"), FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(-20, 0, 500), Settings), Neutral, Tolerance);
	const float Mid = (Settings.NeutralHorizontalRadius + Settings.FullDirectionHorizontalRadius) * 0.5f;
	TestEqual(TEXT("補間範囲の中央・正面は中立値と1の中間"), FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(Mid, 0, 500), Settings),
		FMath::Lerp(Neutral, 1.0f, 0.5f), Tolerance);
	TestEqual(TEXT("補間範囲の外側は向きだけで決まる"), FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(Settings.FullDirectionHorizontalRadius, 0, 500), Settings),
		1.0f, Tolerance);
	// 境界付近を少しずつ動かしても大きく跳ねない。
	float Previous = FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(-1, 0, 0), Settings);
	float MaxJump = 0.0f;
	for (float X = 1.0f; X <= 200.0f; X += 1.0f)
	{
		const float Factor = FBoarRadarMath::ComputeDirectionFactor(Forward, FVector(-X, 0, 0), Settings);
		MaxJump = FMath::Max(MaxJump, FMath::Abs(Factor - Previous));
		Previous = Factor;
	}
	TestTrue(TEXT("背後で水平距離が変わっても1cmごとの変化は小さい"), MaxJump < 0.02f);

	// 高低差を含めた3D距離。方向は水平だけで見る。
	const FBoarRadarSignal Slope = FBoarRadarMath::ComputeSignal(Origin, Forward, FVector(1200, 0, 1600), Settings);
	TestEqual(TEXT("3D距離は高低差を含む"), Slope.Distance, 2000.0f, 0.01f);
	TestEqual(TEXT("上下差だけでは方向係数を下げない"), Slope.DirectionFactor, 1.0f, Tolerance);
	TestEqual(TEXT("高低差を含む20m・正面は0.5"), Slope.Strength, 0.5f, Tolerance);
	TestEqual(TEXT("水平に近くても上下差で範囲外なら0"), Strength(FVector(1000, 0, 3900)), 0.0f, Tolerance);

	// 異常値。
	TestEqual(TEXT("正面がゼロベクトルなら中立値"), FBoarRadarMath::ComputeDirectionFactor(FVector::ZeroVector, FVector(2000, 0, 0), Settings), Neutral, Tolerance);
	TestEqual(TEXT("正面が真上（水平成分なし）なら中立値"), FBoarRadarMath::ComputeDirectionFactor(FVector::UpVector, FVector(2000, 0, 0), Settings), Neutral, Tolerance);
	TestEqual(TEXT("同じ位置の対象は距離1・中立値"), Strength(FVector::ZeroVector), Neutral, Tolerance);
	TestEqual(TEXT("非数の対象は強度0"), Strength(FVector(NAN, 0, 0)), 0.0f);

	// 背後係数はEditorで変えられ、側面と真上の値も連動する。
	FBoarRadarSignalSettings Tuned;
	Tuned.MinDirectionFactor = 0.5f;
	TestEqual(TEXT("背後係数0.5なら背面20mは0.25"), Strength(FVector(-2000, 0, 0), Tuned), 0.25f, Tolerance);
	TestEqual(TEXT("背後係数0.5なら真上20mは0.375"), Strength(FVector(0, 0, 2000), Tuned), 0.375f, Tolerance);
	return true;
}

// 対象の選択：最寄りではなく最強の1体。僅差では切り替えず、現在対象が消えたら即座に選び直す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarTargetSelectionTest, "REBoarGetch.Spec.Radar.TargetSelection",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarTargetSelectionTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarTests;
	UWorld* World = CreateTestWorld();
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	ON_SCOPE_EXIT { DestroyTestWorld(World); };

	AActor* A = World->SpawnActor<AActor>();
	AActor* B = World->SpawnActor<AActor>();
	AActor* C = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("A"), A) || !TestNotNull(TEXT("B"), B) || !TestNotNull(TEXT("C"), C))
		return false;

	const FBoarRadarTargetSwitchSettings Settings;
	TestEqual(TEXT("初期の切替しきい値"), Settings.SwitchThreshold, 0.15f);
	TestEqual(TEXT("初期の切替待ち"), Settings.SwitchDelay, 0.25f);
	TestEqual(TEXT("初期の最短保持"), Settings.MinTargetHoldTime, 0.35f);

	// 1) 最も近い個体ではなく、最も強く反応する個体を選ぶ。
	{
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Candidates[] = {MakeCandidate(A, 0.3f, 300.0f), MakeCandidate(B, 0.6f, 2000.0f)};
		TestTrue(TEXT("近いAではなく強いBを選ぶ"), Selector.Update(Candidates, 0.0f, Settings) == B);
		TestEqual(TEXT("強度は選んだ対象の値"), Selector.GetSignal().Strength, 0.6f);
	}

	// 2) 僅差では切り替えない。差が交互に入れ替わる程度でも切り替えない。
	{
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Start[] = {MakeCandidate(A, 0.3f), MakeCandidate(B, 0.6f)};
		Selector.Update(Start, 0.0f, Settings);
		for (int32 Step = 0; Step < 20; ++Step)
		{
			const FBoarRadarCandidate Close[] = {MakeCandidate(A, 0.7f), MakeCandidate(B, 0.6f)};
			Selector.Update(Close, 0.1f, Settings);
		}
		TestTrue(TEXT("しきい値未満の差では対象を保つ"), Selector.GetTarget() == B);
		TestEqual(TEXT("保持中の強度は現在の対象の値"), Selector.GetSignal().Strength, 0.6f);

		for (int32 Step = 0; Step < 20; ++Step)
		{
			const FBoarRadarCandidate Flicker[] = {MakeCandidate(A, Step % 2 ? 0.8f : 0.5f), MakeCandidate(B, 0.6f)};
			Selector.Update(Flicker, 0.1f, Settings);
		}
		TestTrue(TEXT("優勢が続かなければ切り替えない"), Selector.GetTarget() == B);
	}

	// 3) 十分に強い候補が切替待ちの間続けば切り替える。待ちの途中では切り替えない。
	{
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Start[] = {MakeCandidate(A, 0.3f), MakeCandidate(B, 0.6f)};
		Selector.Update(Start, 0.0f, Settings);
		const FBoarRadarCandidate Strong[] = {MakeCandidate(A, 0.8f), MakeCandidate(B, 0.6f)};
		for (int32 Step = 0; Step < 3; ++Step)
			Selector.Update(Strong, 0.1f, Settings);
		TestTrue(TEXT("切替待ち（0.25秒）の途中は保つ"), Selector.GetTarget() == B);
		TestTrue(TEXT("切替候補を記録している"), Selector.GetChallenger() == A);
		Selector.Update(Strong, 0.1f, Settings);
		TestTrue(TEXT("待ちを超えたら切り替える"), Selector.GetTarget() == A);
		TestEqual(TEXT("切替後の強度"), Selector.GetSignal().Strength, 0.8f);
	}

	// 4) 選んだ直後は最短保持時間まで切り替えない。
	{
		FBoarRadarTargetSwitchSettings NoDelay = Settings;
		NoDelay.SwitchDelay = 0.0f;
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Start[] = {MakeCandidate(B, 0.6f)};
		Selector.Update(Start, 0.0f, NoDelay);
		const FBoarRadarCandidate Strong[] = {MakeCandidate(A, 0.9f), MakeCandidate(B, 0.6f)};
		for (int32 Step = 0; Step < 3; ++Step)
			Selector.Update(Strong, 0.1f, NoDelay);
		TestTrue(TEXT("最短保持（0.35秒）の間は保つ"), Selector.GetTarget() == B);
		Selector.Update(Strong, 0.1f, NoDelay);
		TestTrue(TEXT("最短保持を過ぎたら切り替える"), Selector.GetTarget() == A);
	}

	// 5) 現在の対象が候補から消えた（収容）・範囲外（強度0）・破棄なら、待たずに選び直す。
	{
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Start[] = {MakeCandidate(A, 0.8f), MakeCandidate(B, 0.3f), MakeCandidate(C, 0.2f)};
		Selector.Update(Start, 0.0f, Settings);
		TestTrue(TEXT("最初はA"), Selector.GetTarget() == A);

		const FBoarRadarCandidate Housed[] = {MakeCandidate(B, 0.3f), MakeCandidate(C, 0.2f)};
		TestTrue(TEXT("現在の対象が候補から消えたら即座に次の最強へ"), Selector.Update(Housed, 0.1f, Settings) == B);

		const FBoarRadarCandidate OutOfRange[] = {MakeCandidate(B, 0.0f), MakeCandidate(C, 0.2f)};
		TestTrue(TEXT("範囲外（強度0）になったら即座にCへ"), Selector.Update(OutOfRange, 0.1f, Settings) == C);

		const FBoarRadarCandidate Again[] = {MakeCandidate(A, 0.25f), MakeCandidate(C, 0.2f)};
		Selector.Update(Again, 0.1f, Settings);
		C->Destroy();
		TestTrue(TEXT("破棄された対象からは即座に選び直す"), Selector.Update(Again, 0.1f, Settings) == A);
	}

	// 6) 候補がいなければ対象なし・強度0。
	{
		FBoarRadarTargetSelector Selector;
		const FBoarRadarCandidate Start[] = {MakeCandidate(A, 0.5f)};
		Selector.Update(Start, 0.0f, Settings);
		TestNull(TEXT("候補なしで対象なし"), Selector.Update({}, 0.1f, Settings));
		TestEqual(TEXT("候補なしで強度0"), Selector.GetSignal().Strength, 0.0f);
		TestNull(TEXT("切替候補も残らない"), Selector.GetChallenger());
	}
	return true;
}

// 探知の実行：檻に収容されていないボアだけを対象にし、収容・解放・破棄・非表示に追従する。Timerは手動で進める。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarGadgetTest, "REBoarGetch.Spec.Radar.Detection",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarGadgetTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarTests;
	UWorld* World = CreateTestWorld();
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	ON_SCOPE_EXIT { DestroyTestWorld(World); };

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// RootComponentを持たないActorは原点・+X向き。探知の基準（所有者）として使う。
	AActor* Holder = World->SpawnActor<AActor>();
	ACage* Cage = World->SpawnActor<ACage>(FVector(1500, 0, 0), FRotator::ZeroRotator, Spawn);
	ABoarBase* Near = World->SpawnActor<ABoarBase>(FVector(-500, 0, 0), FRotator::ZeroRotator, Spawn);
	ABoarBase* Far = World->SpawnActor<ABoarBase>(FVector(2000, 0, 0), FRotator::ZeroRotator, Spawn);
	FActorSpawnParameters Owned = Spawn;
	Owned.Owner = Holder;
	ABoarRadarGadget* Radar = World->SpawnActor<ABoarRadarGadget>(ABoarRadarGadget::StaticClass(), FTransform::Identity, Owned);
	if (!TestNotNull(TEXT("Holder"), Holder) || !TestNotNull(TEXT("Cage"), Cage) || !TestNotNull(TEXT("Near"), Near)
		|| !TestNotNull(TEXT("Far"), Far) || !TestNotNull(TEXT("Radar"), Radar))
		return false;
	Cage->InitializeForStage();

	FTimerManager& Timers = World->GetTimerManager();
	auto TickTimers = [&](float DeltaSeconds)
	{
		++GFrameCounter;
		Timers.Tick(DeltaSeconds);
	};
	TickTimers(0.0f);
	// FTimerManagerは期限を「超えた」Tickで呼ぶ。探知間隔ちょうどの刻みでは呼ばれないTickが混じるため、間隔より長く進める。
	const float ScanStep = Radar->ScanInterval * 1.5f;

	TestTrue(TEXT("Hold型"), Radar->GetUseStyle() == EGadgetUseStyle::Hold);
	TestTrue(TEXT("使用中も移動できる"), Radar->CanMoveWhileUsing());
	TestEqual(TEXT("探知距離の初期値は4000cm"), Radar->GetSignalSettings().MaxDetectionRange, 4000.0f);
	TestFalse(TEXT("使用前は探知しない"), Radar->IsRadarActive());
	TestFalse(TEXT("使用前は探知Timerがない"), Timers.TimerExists(Radar->ScanTimerHandle));

	// 1) 使用開始で探知を始め、最寄り（背後のNear）ではなく正面のFarを選ぶ。
	Radar->BeginUse(Holder);
	TestTrue(TEXT("使用開始で探知中"), Radar->IsRadarActive());
	TestTrue(TEXT("使用開始で探知Timerが動く"), Timers.IsTimerActive(Radar->ScanTimerHandle));
	TestTrue(TEXT("最も強いFarを選ぶ"), Radar->GetDetectedTarget() == Far);
	TestEqual(TEXT("20m正面の強度"), Radar->GetSignalStrength(), 0.5f, Tolerance);
	TestTrue(TEXT("対象あり"), Radar->HasDetectedTarget());

	// 2) 捕獲演出中（捕獲済みだが檻へ未収容）は対象に残る。
	UCaptureComponent* FarCapture = Far->FindComponentByClass<UCaptureComponent>();
	if (TestNotNull(TEXT("Farの捕獲Component"), FarCapture) && TestTrue(TEXT("Farを捕獲状態にする"), FarCapture->Capture(nullptr)))
	{
		TickTimers(ScanStep);
		TestTrue(TEXT("捕獲済みでも未収容なら探知対象"), ABoarRadarGadget::IsDetectableBoar(Far));
		TestTrue(TEXT("未収容のFarを保つ"), Radar->GetDetectedTarget() == Far);

		// 3) 檻へ収容したら対象外になり、待たずに次の候補へ切り替える。
		Cage->CollectBoar(Far);
		TestTrue(TEXT("檻が収容を報告する"), Cage->IsBoarHoused(Far));
		TestFalse(TEXT("収容個体は探知対象外"), ABoarRadarGadget::IsDetectableBoar(Far));
		TickTimers(ScanStep);
		TestTrue(TEXT("収容後はすぐNearへ"), Radar->GetDetectedTarget() == Near);
		TestEqual(TEXT("背後5mの強度"), Radar->GetSignalStrength(), (1.0f - 500.0f / 4000.0f) * 0.3f, Tolerance);

		// 4) 檻の破壊で解放された個体は再び探知できる。
		Cage->ApplyDamage(Cage->GetMaxHP());
		TestFalse(TEXT("破壊で収容が解除される"), Cage->IsBoarHoused(Far));
		TestTrue(TEXT("解放された個体は探知対象"), ABoarRadarGadget::IsDetectableBoar(Far));
		for (int32 Step = 0; Step < 10; ++Step)
			TickTimers(ScanStep);
		TestTrue(TEXT("解放後、強く反応するFarへ戻る"), Radar->GetDetectedTarget() == Far);
	}

	// 5) 破棄・非表示の個体は追跡しない。
	Far->Destroy();
	TickTimers(ScanStep);
	TestTrue(TEXT("破棄された対象からNearへ"), Radar->GetDetectedTarget() == Near);
	Near->SetActorHiddenInGame(true);
	TestFalse(TEXT("位置を追えない（非表示）個体は対象外"), ABoarRadarGadget::IsDetectableBoar(Near));
	TickTimers(ScanStep);
	TestNull(TEXT("候補がいなければ対象なし"), Radar->GetDetectedTarget());
	TestEqual(TEXT("候補がいなければ強度0"), Radar->GetSignalStrength(), 0.0f);
	TestTrue(TEXT("対象がいなくても使用中は探知を続ける"), Radar->IsRadarActive());
	Near->SetActorHiddenInGame(false);
	TickTimers(ScanStep);
	TestTrue(TEXT("再表示で再び探知"), Radar->GetDetectedTarget() == Near);

	// 6) 使用終了でTimer・対象・強度を初期化する。重複した終了でも不正な状態にならない。
	Radar->EndUse(Holder);
	TestFalse(TEXT("終了で探知停止"), Radar->IsRadarActive());
	TestFalse(TEXT("終了でTimerを止める"), Timers.TimerExists(Radar->ScanTimerHandle));
	TestNull(TEXT("終了で対象参照を消す"), Radar->GetDetectedTarget());
	TestEqual(TEXT("終了で強度0"), Radar->GetSignalStrength(), 0.0f);
	Radar->EndUse(Holder);
	TestFalse(TEXT("重複した終了でも停止のまま"), Radar->IsRadarActive() || Radar->IsUsing());
	TickTimers(1.0f);
	TestNull(TEXT("使用していない間は探知しない"), Radar->GetDetectedTarget());

	// 7) Cooldownなし：すぐ再使用できる。
	TestTrue(TEXT("終了直後も使用できる"), Radar->CanUse());
	Radar->BeginUse(Holder);
	TestTrue(TEXT("連続使用できる"), Radar->IsRadarActive() && Radar->GetDetectedTarget() == Near);

	// 8) 使用中にActorが破棄されてもTimerを残さない。
	// 検証用Worldの Actor は初期化されていないため、Destroy は EndPlay を呼ばない。本番の破棄と同じく先に EndPlay を通す。
	const FTimerHandle Handle = Radar->ScanTimerHandle;
	Radar->EndPlay(EEndPlayReason::Destroyed);
	Radar->Destroy();
	TestFalse(TEXT("破棄でTimerを止める"), Timers.TimerExists(Handle));
	TickTimers(ScanStep);
	return true;
}

// Hold・回帰：実際のPlayer BPで、移動・空中開始・切替・装備解除・Stun・Stage停止・入力停止・Downの中断と、
// 押しっぱなし復帰の誤発動防止・静止中の旋回・アミのCooldown保持を確認する。Animation・実入力機器・カメラはPIEで確認する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarRadarHoldLifecycleTest, "REBoarGetch.Spec.Radar.HoldLifecycle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarRadarHoldLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace BoarRadarTests;
	UWorld* World = CreateTestWorld();
	if (!TestNotNull(TEXT("検証World"), World))
		return false;
	ON_SCOPE_EXIT { DestroyTestWorld(World); };

	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass) || !TestNotNull(TEXT("既存Net BP"), NetClass)
		|| !TestNotNull(TEXT("検証用Radar BP"), RadarClass))
		return false;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Boar = World->SpawnActor<ABoarBase>(FVector(2100, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Boar"), Boar) || !TestNotNull(TEXT("Controller"), PC))
		return false;

	// 装備は保存しない一時構成（Slot1=レーダー、Slot2=アミ）。本番SaveDataのLoadoutは変更しない。
	FBoarGadgetLoadoutContext Context;
	Context.bTemporary = true;
	Context.TestGadgetClass = RadarClass;
	if (!TestTrue(TEXT("レーダーを保存なしで装備"), Player->InitializeForPlay(Context)))
		return false;
	UGadgetComponent* Gadgets = Player->GetGadgetComponent();
	TestTrue(TEXT("Slot2へアミ（一時構成）"), Gadgets->SetGadgetSlot(1, NetClass));
	TestTrue(TEXT("Slot1のレーダーを持つ"), Cast<ABoarRadarGadget>(Gadgets->GetCurrentGadget()) != nullptr);

	Player->DispatchBeginPlay();
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	PC->SetPawn(Player);
	Player->Controller = PC;

	FTimerManager& Timers = World->GetTimerManager();
	auto TickTimers = [&](float DeltaSeconds)
	{
		++GFrameCounter;
		Timers.Tick(DeltaSeconds);
	};
	TickTimers(0.0f);

	// アミのCooldownはGadgetId単位でComponentが持つ。レーダーの使用・切替で消えないことを最後に確認する。
	const AGadgetBase* NetDefaults = NetClass->GetDefaultObject<AGadgetBase>();
	Gadgets->StartGadgetCooldown(NetDefaults, 60.0f);
	TestTrue(TEXT("アミのCooldownを開始"), Gadgets->IsGadgetOnCooldown(NetDefaults));

	auto Radar = [&] { return Cast<ABoarRadarGadget>(Gadgets->GetCurrentGadget()); };
	auto ExpectStopped = [&](const TCHAR* Case, ABoarRadarGadget* Used)
	{
		TestFalse(FString(Case) + TEXT("：使用状態が残らない"), Player->bIsGadgetInUse);
		TestFalse(FString(Case) + TEXT("：移動許可が残らない"), Player->bGadgetUseAllowsMovement);
		if (IsValid(Used))
		{
			TestFalse(FString(Case) + TEXT("：探知を止める"), Used->IsRadarActive());
			TestFalse(FString(Case) + TEXT("：探知Timerを残さない"), Timers.TimerExists(Used->ScanTimerHandle));
			TestEqual(FString(Case) + TEXT("：強度0"), Used->GetSignalStrength(), 0.0f);
		}
	};
	const FInputActionValue Forward(FVector2D(0.0, 1.0));

	// 1) 押下で使用開始。Hold中も移動・ダッシュ・ジャンプでき、使用は続く。
	PC->GadgetStarted();
	ABoarRadarGadget* Used = Radar();
	TestTrue(TEXT("押下で使用開始"), Player->bIsGadgetInUse && Used && Used->IsRadarActive());
	TestTrue(TEXT("ボアを探知"), Used && Used->GetDetectedTarget() == Boar);
	TestTrue(TEXT("Hold中も移動できる"), Player->CanUseMovementActions());
	TestTrue(TEXT("Hold中は移動方向へ向きを変える"), Player->GetCharacterMovement()->bOrientRotationToMovement);
	TestTrue(TEXT("Hold中もSlotを切り替えられる"), Player->CanSwitchGadgetSlot());
	TestTrue(TEXT("Hold中は別のガジェット使用・捕獲を始めない"), Player->IsActionLocked());
	PC->Move(Forward);
	TestFalse(TEXT("Hold中の移動入力を受け付ける"), Player->ConsumeMovementInputVector().IsNearlyZero());
	PC->DashStarted();
	TestTrue(TEXT("Hold中にダッシュできる"), Player->IsDashing());
	PC->DashCompleted();
	PC->JumpStarted();
	TestTrue(TEXT("Hold中にジャンプできる"), Player->bPressedJump);
	PC->JumpCompleted();
	TestTrue(TEXT("移動・ダッシュ・ジャンプ後も使用を続ける"), Player->bIsGadgetInUse && Used->IsRadarActive());
	PC->GadgetStarted();
	TestTrue(TEXT("使用中の再押下で二重に開始しない"), Radar() == Used && Used->IsRadarActive());

	// 2) 解放で終了し、Cooldownなしですぐ再使用できる。
	PC->GadgetCompleted();
	ExpectStopped(TEXT("入力解放"), Used);
	PC->GadgetCompleted();
	TestFalse(TEXT("解放の重複でも状態が崩れない"), Player->bIsGadgetInUse);
	PC->GadgetStarted();
	TestTrue(TEXT("解放直後に再使用できる"), Player->bIsGadgetInUse && Used->IsRadarActive());
	PC->GadgetCompleted();

	// 3) 空中から使用を開始でき、空中アミにはならない。
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	PC->GadgetStarted();
	TestTrue(TEXT("空中から使用開始できる"), Player->bIsGadgetInUse && Used->IsRadarActive());
	TestFalse(TEXT("レーダーは空中アミを始めない"), Player->IsAirNetDropActive());
	TestTrue(TEXT("空中でも移動できる"), Player->CanUseMovementActions());
	PC->GadgetCompleted();
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);

	// 4) 静止中はカメラの左右へ滑らかに旋回する。Lookは即座に向きを変えず、Pitchは身体に使わない。
	PC->GadgetStarted();
	Player->SetActorRotation(FRotator::ZeroRotator);
	PC->SetControlRotation(FRotator(-30.0f, 90.0f, 0.0f));
	PC->Look(FInputActionValue(FVector2D(0.0, 0.0)));
	TestEqual(TEXT("Lookだけでは身体を即座に回さない"), static_cast<float>(Player->GetActorRotation().Yaw), 0.0f, 0.01f);
	Player->TickHoldUseFacing(1.0f / 60.0f);
	const float FirstYaw = Player->GetActorRotation().Yaw;
	TestTrue(TEXT("静止中はカメラの方へ少しずつ旋回する"), FirstYaw > 0.1f && FirstYaw < 89.0f);
	for (int32 Step = 0; Step < 240; ++Step)
		Player->TickHoldUseFacing(1.0f / 60.0f);
	TestEqual(TEXT("最終的にカメラのYawへ合う"), static_cast<float>(Player->GetActorRotation().Yaw), 90.0f, 1.0f);
	TestEqual(TEXT("カメラのPitchで身体を傾けない"), static_cast<float>(Player->GetActorRotation().Pitch), 0.0f, 0.01f);
	TickTimers(Used->ScanInterval * 1.5f);
	TestTrue(TEXT("探知方向は身体の正面（+Xのボアは真横になる）"), Used->GetSignal().DirectionFactor < 0.7f);
	PC->GadgetCompleted();
	Player->SetActorRotation(FRotator::ZeroRotator);
	PC->SetControlRotation(FRotator::ZeroRotator);

	// 5) Hold中のSlot切替：使用を終えてから切り替え、新しいアミを使用しない。アミのCooldownは保持する。
	PC->GadgetStarted();
	Player->SwitchGadgetSlot(1);
	ExpectStopped(TEXT("Slot切替"), Used);
	TestTrue(TEXT("アミへ切り替わる"), Gadgets->GetCurrentGadget() && Gadgets->GetCurrentGadget()->IsA(NetClass));
	TestFalse(TEXT("旧レーダーActorは破棄される"), IsValid(Used));
	PC->GadgetCompleted();
	TestFalse(TEXT("切替後の解放でアミを使わない"), Player->bIsGadgetInUse);
	TestTrue(TEXT("アミのCooldownは保持される"), Gadgets->IsGadgetOnCooldown(NetDefaults));
	PC->GadgetStarted();
	TestFalse(TEXT("Cooldown中のアミは使えない"), Player->bIsGadgetInUse);
	Player->SwitchGadgetSlot(0);
	Used = Radar();
	TestNotNull(TEXT("レーダーへ戻る"), Used);
	if (!Used)
		return false;

	// 6) 装備解除で中断する。
	PC->GadgetStarted();
	Gadgets->UnequipGadget();
	ExpectStopped(TEXT("装備解除"), nullptr);
	TestFalse(TEXT("装備解除でレーダーActorを破棄"), IsValid(Used));
	Gadgets->SwitchGadgetBySlot(0);
	Used = Radar();
	if (!TestNotNull(TEXT("再装備"), Used))
		return false;

	// 7) Stunで中断し、回復後は再び使える。
	PC->GadgetStarted();
	Player->BeginStun();
	ExpectStopped(TEXT("Stun"), Used);
	PC->GadgetStarted();
	TestFalse(TEXT("Stun中は使用を始めない"), Player->bIsGadgetInUse);
	Player->EndStun();
	PC->GadgetStarted();
	TestTrue(TEXT("Stun回復後は使える"), Player->bIsGadgetInUse && Used->IsRadarActive());

	// 8) Stage停止（Clear・GameOver）で中断する。
	Player->SetStageStopped(true);
	ExpectStopped(TEXT("Stage停止"), Used);
	Player->SetStageStopped(false);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);

	// 9) 入力停止（Tutorial停止・Stage停止の入力ロック）で中断し、復帰後は押し直すまで使用を始めない。
	PC->GadgetStarted();
	TestTrue(TEXT("入力停止前に使用中"), Player->bIsGadgetInUse);
	PC->SetStageInputBlocked(true);
	ExpectStopped(TEXT("入力停止"), Used);
	PC->SetStageInputBlocked(false);
	TestTrue(TEXT("復帰時に押下済みキーを捨て、押し直し待ちになる"), PC->bGadgetPressNeedsRelease);
	PC->GadgetStarted();
	TestFalse(TEXT("押しっぱなしで復帰した入力では使用を始めない"), Player->bIsGadgetInUse);
	PC->bGadgetPressNeedsRelease = false; // 実機では使用ボタンの新しい押下・解放（InputKey）で解除される。
	PC->GadgetStarted();
	TestTrue(TEXT("押し直せば使用できる"), Player->bIsGadgetInUse && Used->IsRadarActive());

	// 10) Downで中断する（以後は戻らないため最後に確認する）。
	Player->EnterDowned();
	ExpectStopped(TEXT("Down"), Used);
	PC->GadgetStarted();
	TestFalse(TEXT("Down後は使用を始めない"), Player->bIsGadgetInUse);
	TestTrue(TEXT("最後までアミのCooldownは保持される"), Gadgets->IsGadgetOnCooldown(NetDefaults));
	return true;
}
#endif
