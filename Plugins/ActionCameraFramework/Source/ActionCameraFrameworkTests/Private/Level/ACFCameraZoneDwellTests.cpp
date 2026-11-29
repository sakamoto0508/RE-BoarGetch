#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ACFCameraTestEnvironment.h"
#include "Core/ACFCameraTestUtils.h"
#include "ACFCameraTuning.h"
#include "ACFCameraZone.h"
#include "ACFCameraZoneComponent.h"
#include "ACFCameraZoneSettings.h"
#include "ACFCameraZoneSubsystem.h"
#include "Components/BoxComponent.h"
#include "UObject/StrongObjectPtr.h"

/**
 * Enter / Exit Delay（Pending Candidate）、テレポート、Pawn の変化のテスト（README のカメラゾーンの章）。
 * 同期のテストは、実際のゲームの World で、選んだ位置・ゲーム時間・Pawn で UpdatePlayer を呼ぶ（間にフレームは動かない）。最初の
 * プレイヤーの実際のカメラがゾーンの要求を数える。Latent のテストは実際の Pawn を動かす。
 */
namespace ACFZoneDwellTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	const FVector Far(0.0, 0.0, -300000.0);

	struct FSync
	{
		UWorld* World = nullptr;
		UACFCameraZoneSubsystem* Zones = nullptr;
		ULocalPlayer* Player = nullptr;
		UACFCameraSubsystem* Acf = nullptr;
		TArray<TWeakObjectPtr<AActor>> Spawned;
		TArray<TStrongObjectPtr<UObject>> Keep;
		int32 RequestsAtStart = 0;
		/** 見た、別々のゾーンの要求のハンドル（それぞれがゾーンのサブシステムが出した要求）。 */
		TArray<FACFCameraRequestHandle> Seen;

		bool Init(FAutomationTestBase& Test)
		{
			World = ACFTestEnvironment::FindGameWorld();
			Zones = World ? World->GetSubsystem<UACFCameraZoneSubsystem>() : nullptr;
			Player = World && World->GetGameInstance() ? World->GetGameInstance()->GetFirstGamePlayer() : nullptr;
			Acf = Player ? Player->GetSubsystem<UACFCameraSubsystem>() : nullptr;
			if (!World || !World->HasBegunPlay() || !Zones || !Acf)
			{
				Test.AddWarning(TEXT("Skipped: needs a game World with the first local player (run with -game)."));
				return false;
			}
			RequestsAtStart = Acf->GetDirector()->GetNumRequests();
			return true;
		}

		AACFCameraZone* Box(const FVector& Center, const FVector& Extent, int32 Priority, float EnterDelay, float ExitDelay, double Margin = 50.0)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AACFCameraZone* Zone = World->SpawnActor<AACFCameraZone>(Center, FRotator::ZeroRotator, Params);
			Zone->GetBox()->SetBoxExtent(Extent, false);
			UACFCameraZoneComponent* Component = Zone->GetZone();
			Component->ZonePriority = Priority;
			Component->EnterDelay = EnterDelay;
			Component->ExitDelay = ExitDelay;
			Component->ExitMargin = Margin;
			UACFCameraPreset* Preset = ACFTests::MakeFixedPreset(Center + FVector(0.0, 0.0, 500.0), 70.f);
			Keep.Emplace(Preset);
			Component->Preset = Preset;
			Spawned.Add(Zone);
			return Zone;
		}

		AActor* Dummy(const FVector& Location)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location), Params);
			Spawned.Add(Actor);
			return Actor;
		}

		/** ゾーンの軸に沿った X での1回の更新（Far + (X, 0, 0)）。 */
		UACFCameraZoneComponent* At(const FVector& Location, float Dt, const AActor* Pawn = nullptr, bool bTeleport = false, ULocalPlayer* Who = nullptr)
		{
			FACFCameraZonePlayerUpdate Update;
			Update.Location = &Location;
			Update.DeltaTime = Dt;
			Update.Pawn = Pawn;
			Update.bTeleport = bTeleport;
			UACFCameraZoneComponent* Selected = Zones->UpdatePlayer(Who ? Who : Player, Update);
			const FACFCameraRequestHandle Handle = Zones->GetZoneRequest(Player);
			if (Handle.IsValid() && !Seen.Contains(Handle))
			{
				Seen.Add(Handle);
			}
			return Selected;
		}

		UACFCameraZoneComponent* Selected(ULocalPlayer* Who = nullptr) const { return Zones->GetSelectedZone(Who ? Who : Player); }

		bool Pending(UACFCameraZoneComponent*& Zone, float& Elapsed, ULocalPlayer* Who = nullptr) const { return Zones->GetPendingZone(Who ? Who : Player, Zone, Elapsed); }

		/** 全てのゾーンを離れ（Pawn なし）、テストのゾーンを外す。プレイヤーの要求はテストの前と同じになる。 */
		void Cleanup(FAutomationTestBase& Test)
		{
			Zones->UpdatePlayer(Player, static_cast<const FVector*>(nullptr));
			for (const TWeakObjectPtr<AActor>& Actor : Spawned)
			{
				if (Actor.IsValid() && !Actor->IsActorBeingDestroyed())
				{
					Actor->Destroy();
				}
			}
			Spawned.Reset();
			Test.TestEqual(TEXT("Cleanup: the player's requests as before the test"), Acf->GetDirector()->GetNumRequests(), RequestsAtStart);
		}
	};
}

// 2つのゾーン（Enter / Exit Delay 0.3 秒、Exit Margin 50 cm）の境界を、30 / 60 / 120 fps で待ち時間より速く行き来する: 選択は変わらず、
// 要求も無い。片側に留まると、どのフレームレートでも待ち時間の後で切り替わる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellFrameRateTest, "ActionCameraFramework.Zone.Dwell.BoundaryJitterAtFrameRates", ACFZoneDwellTests::Flags)
bool FACFZoneDwellFrameRateTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	FSync S;
	if (!S.Init(*this))
	{
		return true;
	}
	AACFCameraZone* A = S.Box(Far + FVector(-500.0, 0.0, 0.0), FVector(500.0, 500.0, 500.0), 0, 0.3f, 0.3f); // x in [-1000, 0]
	AACFCameraZone* B = S.Box(Far + FVector(500.0, 0.0, 0.0), FVector(500.0, 500.0, 500.0), 0, 0.3f, 0.3f);  // x in [0, 1000]
	int32 Changes = 0;
	const FDelegateHandle Handle = S.Zones->OnZoneSelectionChanged.AddLambda([&Changes, &S](ULocalPlayer* Player, UACFCameraZoneComponent*, UACFCameraZoneComponent*)
	{
		Changes += Player == S.Player ? 1 : 0;
	});
	for (const int32 Fps : { 30, 60, 120 })
	{
		const float Dt = 1.f / Fps;
		S.At(Far + FVector(-300.0, 0.0, 0.0), Dt, nullptr, /*bTeleport*/ true); // A ですぐに始める
		TestTrue(FString::Printf(TEXT("%d fps: in A"), Fps), S.Selected() == A->GetZone());
		Changes = 0;
		const int32 Requests = S.Seen.Num();
		// 0.2 秒ごとに境界の +-100 cm: 一度に約 0.07 秒、A の Margin の外にいる（B が候補）。
		const int32 Frames = 2 * Fps;
		for (int32 I = 0; I < Frames; ++I)
		{
			const double X = 100.0 * FMath::Sin(2.0 * UE_DOUBLE_PI * (I * Dt) / 0.2);
			S.At(Far + FVector(X, 0.0, 0.0), Dt);
		}
		TestEqual(FString::Printf(TEXT("%d fps: 2 s of jitter on the boundary, no selection change"), Fps), Changes, 0);
		TestEqual(FString::Printf(TEXT("%d fps: no new request"), Fps), S.Seen.Num(), Requests);
		TestTrue(FString::Printf(TEXT("%d fps: still A"), Fps), S.Selected() == A->GetZone());

		// B に 100 cm 入ったまま: max(A の Exit Delay, B の Enter Delay) = 0.3 秒の後で B。
		int32 Waited = 0;
		while (S.At(Far + FVector(100.0, 0.0, 0.0), Dt) != B->GetZone() && Waited < 4 * Fps)
		{
			++Waited;
		}
		const float Seconds = Waited * Dt;
		TestTrue(FString::Printf(TEXT("%d fps: B after %.4f s (0.3 s, at most one frame later)"), Fps, Seconds), Seconds >= 0.3f - 1e-3f && Seconds <= 0.3f + Dt + 1e-3f);
		TestEqual(FString::Printf(TEXT("%d fps: one request for B"), Fps), S.Seen.Num(), Requests + 1);
		S.At(Far, 0.f, nullptr, true);
		S.Zones->UpdatePlayer(S.Player, static_cast<const FVector*>(nullptr));
	}
	S.Zones->OnZoneSelectionChanged.Remove(Handle);
	S.Cleanup(*this);
	return true;
}

// 待っている間に候補が変わる: 待ちをやり直す。候補が選択に戻る: 待ちをやめる。ゾーン A から B は max(A の Exit Delay,
// B の Enter Delay) 待つ。2人のプレイヤーは別々に待つ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellCandidateTest, "ActionCameraFramework.Zone.Dwell.CandidateChangesWhileWaiting", ACFZoneDwellTests::Flags)
bool FACFZoneDwellCandidateTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	FSync S;
	if (!S.Init(*this))
	{
		return true;
	}
	constexpr float Dt = 0.05f;
	// A: x は [0, 2000]、優先度 0、Enter 0.5 / Exit 0.2。A の中の B: x は [800, 1200]、優先度 1、Enter 0.6 / Exit 0.4。
	AACFCameraZone* A = S.Box(Far + FVector(1000.0, 0.0, 0.0), FVector(1000.0, 500.0, 500.0), 0, 0.5f, 0.2f);
	AACFCameraZone* B = S.Box(Far + FVector(1000.0, 0.0, 0.0), FVector(200.0, 500.0, 500.0), 1, 0.6f, 0.4f);
	const FVector Out = Far + FVector(-500.0, 0.0, 0.0);
	const FVector InA = Far + FVector(300.0, 0.0, 0.0);
	const FVector InB = Far + FVector(1000.0, 0.0, 0.0);
	auto Run = [&S](const FVector& Where, float Seconds) { for (int32 I = 0; I < FMath::RoundToInt(Seconds / Dt); ++I) { S.At(Where, Dt); } };
	UACFCameraZoneComponent* Pending = nullptr;
	float Elapsed = 0.f;

	S.At(Out, Dt, nullptr, true);
	S.At(InA, Dt);
	TestTrue(TEXT("Entering A: pending A"), S.Pending(Pending, Elapsed) && Pending == A->GetZone() && S.Selected() == nullptr);
	Run(InA, 0.3f);
	TestTrue(FString::Printf(TEXT("A waited 0.3 s (%.2f)"), Elapsed), S.Pending(Pending, Elapsed) && FMath::IsNearlyEqual(Elapsed, 0.3f, 1e-3f));
	// 候補が B（A の中で、優先度が高い）になる: B の 0.6 秒で待ち直す。A は選ばれない。
	S.At(InB, Dt);
	TestTrue(TEXT("Candidate B: the wait restarts"), S.Pending(Pending, Elapsed) && Pending == B->GetZone() && Elapsed == 0.f);
	Run(InB, 0.5f);
	TestTrue(TEXT("0.5 s of B's 0.6 s: nothing selected"), S.Selected() == nullptr);
	Run(InB, 0.1f);
	TestTrue(TEXT("0.6 s: B"), S.Selected() == B->GetZone());
	TestEqual(TEXT("One request (B), none for A"), S.Seen.Num(), 1);

	// B -> A は max(B の Exit 0.4, A の Enter 0.5) = 0.5 秒待つ。0.3 秒後に B へ戻る: 変化はやめになる。
	Run(InA, 0.3f);
	TestTrue(TEXT("B -> A pending"), S.Pending(Pending, Elapsed) && Pending == A->GetZone() && S.Selected() == B->GetZone());
	S.At(InB, Dt);
	TestFalse(TEXT("Back in B: no pending change"), S.Pending(Pending, Elapsed));
	Run(InA, 0.5f); // 最初の更新で待ち始め（0 秒）、さらに9回で 0.45 秒
	TestTrue(TEXT("0.45 s of 0.5 s: still B"), S.Selected() == B->GetZone());
	S.At(InA, Dt);
	TestTrue(TEXT("0.5 s: A"), S.Selected() == A->GetZone());

	// ゾーン無しへ離れるのは A の Exit Delay（0.2 秒）待つ。
	Run(Out, 0.2f); // 0 .. 0.15 s
	TestTrue(TEXT("Leaving A: pending no zone"), S.Pending(Pending, Elapsed) && Pending == nullptr && S.Selected() == A->GetZone());
	S.At(Out, Dt);
	TestTrue(TEXT("0.2 s: no zone"), S.Selected() == nullptr);
	TestEqual(TEXT("Requests: B, A"), S.Seen.Num(), 2);
	TestFalse(TEXT("No zone request now"), S.Zones->GetZoneRequest(S.Player).IsValid());

	// 2人目のプレイヤーは別に待つ。
	TStrongObjectPtr<ULocalPlayer> Second(NewObject<ULocalPlayer>(GEngine));
	S.At(Out, Dt, nullptr, true, Second.Get());
	S.At(InA, Dt);                                    // プレイヤー 1 が A を待ち始める
	Run(InA, 0.25f);
	S.At(InB, Dt, nullptr, false, Second.Get());       // プレイヤー 2 が B を待ち始める
	TestTrue(TEXT("Player 1 waits for A"), S.Pending(Pending, Elapsed) && Pending == A->GetZone());
	TestTrue(TEXT("Player 2 waits for B, from 0"), S.Pending(Pending, Elapsed, Second.Get()) && Pending == B->GetZone() && Elapsed == 0.f);
	Run(InA, 0.25f);
	TestTrue(TEXT("Player 1: A after its 0.5 s"), S.Selected() == A->GetZone());
	TestTrue(TEXT("Player 2: nothing (no time passed for it)"), S.Selected(Second.Get()) == nullptr);
	// 素のローカルプレイヤーは明示的に削除する: その状態は GC を待たない。
	const int32 StatesBefore = S.Zones->GetNumPlayerStates();
	TestTrue(TEXT("Remove Player"), S.Zones->RemovePlayer(Second.Get()));
	TestEqual(TEXT("The second player's state is gone at once"), S.Zones->GetNumPlayerStates(), StatesBefore - 1);
	TestFalse(TEXT("Removing twice does nothing"), S.Zones->RemovePlayer(Second.Get()));
	S.Cleanup(*this);
	return true;
}

// 待っているゾーンが破棄されたら、やめになる。選んでいるゾーンが無効化・破棄・ストリーミングで除去されたら、すぐに（待たずに）
// その要求と一緒に離れる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellRemovalTest, "ActionCameraFramework.Zone.Dwell.RemovalWhileWaiting", ACFZoneDwellTests::Flags)
bool FACFZoneDwellRemovalTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	FSync S;
	if (!S.Init(*this))
	{
		return true;
	}
	constexpr float Dt = 0.05f;
	AACFCameraZone* Outer = S.Box(Far, FVector(2000.0, 2000.0, 500.0), 0, 1.f, 1.f);
	AACFCameraZone* Inner = S.Box(Far, FVector(300.0, 300.0, 500.0), 1, 1.f, 1.f);
	UACFCameraZoneComponent* Pending = nullptr;
	float Elapsed = 0.f;
	S.At(Far + FVector(1500.0, 0.0, 0.0), Dt, nullptr, true);
	TestTrue(TEXT("Outer (teleport: at once)"), S.Selected() == Outer->GetZone());
	S.At(Far, Dt);
	TestTrue(TEXT("Inner pending"), S.Pending(Pending, Elapsed) && Pending == Inner->GetZone());
	Inner->Destroy();
	TestFalse(TEXT("Pending zone destroyed: no pending change, no reference"), S.Pending(Pending, Elapsed));
	TestTrue(TEXT("Outer kept"), S.Selected() == Outer->GetZone());

	const FACFCameraRequestHandle OuterRequest = S.Zones->GetZoneRequest(S.Player);
	Outer->GetZone()->SetZoneEnabled(false);
	TestTrue(TEXT("Selected zone disabled: left at once despite its 1 s Exit Delay"), S.Selected() == nullptr);
	TestFalse(TEXT("... and its request released"), S.Acf->GetDirector()->HasRequest(OuterRequest));
	Outer->GetZone()->SetZoneEnabled(true);
	TestTrue(TEXT("Enabled again: a normal candidate (Enter Delay 1 s)"), S.Selected() == nullptr && S.Pending(Pending, Elapsed) && Pending == Outer->GetZone());
	for (int32 I = 0; I < 20; ++I)
	{
		S.At(Far, Dt);
	}
	TestTrue(TEXT("After 1 s: Outer"), S.Selected() == Outer->GetZone());
	const FACFCameraRequestHandle Again = S.Zones->GetZoneRequest(S.Player);
	Outer->RouteEndPlay(EEndPlayReason::RemovedFromWorld);
	TestTrue(TEXT("Streamed out: left at once"), S.Selected() == nullptr);
	TestFalse(TEXT("... and its request released"), S.Acf->GetDirector()->HasRequest(Again));

	AACFCameraZone* Third = S.Box(Far, FVector(500.0, 500.0, 500.0), 0, 1.f, 1.f);
	S.At(Far + FVector(0.0, 0.0, 10.0), Dt, nullptr, true);
	const FACFCameraRequestHandle ThirdRequest = S.Zones->GetZoneRequest(S.Player);
	TestTrue(TEXT("Third selected"), S.Selected() == Third->GetZone() && ThirdRequest.IsValid());
	Third->Destroy();
	TestTrue(TEXT("Destroyed: left at once"), S.Selected() == nullptr);
	TestFalse(TEXT("... and its request released"), S.Acf->GetDirector()->HasRequest(ThirdRequest));
	S.Cleanup(*this);
	return true;
}

// テレポート（同じ Pawn の飛び、指定）は待ち時間と Exit Margin を無視する。新しい Pawn は古い Pawn の待っている変化なしで始める。
// Pawn が無ければすぐに離れる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellTeleportTest, "ActionCameraFramework.Zone.Dwell.TeleportAndPawnChange", ACFZoneDwellTests::Flags)
bool FACFZoneDwellTeleportTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	FSync S;
	if (!S.Init(*this))
	{
		return true;
	}
	constexpr float Dt = 1.f / 60.f;
	AACFCameraZone* A = S.Box(Far, FVector(2000.0, 2000.0, 500.0), 0, 2.f, 2.f, 100.0);
	AACFCameraZone* B = S.Box(Far + FVector(10000.0, 0.0, 0.0), FVector(500.0, 500.0, 500.0), 0, 2.f, 2.f);
	const AActor* Pawn1 = S.Dummy(Far);
	const AActor* Pawn2 = S.Dummy(Far);
	UACFCameraZoneComponent* Pending = nullptr;
	float Elapsed = 0.f;
	const int32 Teleports = S.Zones->GetNumTeleports(S.Player);

	TestTrue(TEXT("First pawn: selected at once (no Enter Delay)"), S.At(Far, Dt, Pawn1) == A->GetZone());
	S.At(Far + FVector(500.0, 0.0, 0.0), Dt, Pawn1);
	TestTrue(TEXT("A 500 cm move of the same pawn is no teleport"), S.Zones->GetNumTeleports(S.Player) == Teleports + 1 && S.Selected() == A->GetZone());
	// B へ飛ぶ: A の Exit と B の Enter Delay なしで、すぐに選ばれる。
	TestTrue(TEXT("Teleport A -> B: B at once"), S.At(Far + FVector(10000.0, 0.0, 0.0), Dt, Pawn1) == B->GetZone());
	TestEqual(TEXT("Teleport counted"), S.Zones->GetNumTeleports(S.Player), Teleports + 2);
	// A の外 50 cm（選ばれていれば 100 cm の Exit Margin の中）へ飛んで戻る: ゾーン無し（Margin は無視する）。
	TestTrue(TEXT("Teleport out of the zones: no zone at once"), S.At(Far + FVector(2050.0, 0.0, 0.0), Dt, Pawn1) == nullptr);
	TestTrue(TEXT("Teleport into A"), S.At(Far, Dt, Pawn1) == A->GetZone());
	// 中から A の外 50 cm へ飛ぶ: 歩いてなら Exit Margin が A を保つが、テレポートなら離れる。
	TestTrue(TEXT("Teleport to within A's margin: left (margin ignored)"), S.At(Far + FVector(2050.0, 0.0, 0.0), Dt, Pawn1) == nullptr);
	// 大きな移動なしの指定（NotifyTeleport）。
	S.At(Far + FVector(2300.0, 0.0, 0.0), Dt, Pawn1);
	TestTrue(TEXT("Hint: a 250 cm move into A selects at once"), S.At(Far + FVector(1900.0, 0.0, 0.0), Dt, Pawn1, /*bTeleport*/ true) == A->GetZone());

	// Pawn 1 が A から歩いて出る（ゾーン無しを待つ。Exit Delay 2 秒）。プレイヤーが A の中の Pawn 2 を取る: 古い待っている変化は消える。
	S.At(Far + FVector(2300.0, 0.0, 0.0), Dt, Pawn1);
	S.At(Far + FVector(2300.0, 0.0, 0.0), Dt, Pawn1);
	TestTrue(TEXT("Pawn 1 leaving A: pending"), S.Pending(Pending, Elapsed) && Pending == nullptr && S.Selected() == A->GetZone());
	S.At(Far, Dt, Pawn2);
	TestFalse(TEXT("New pawn: no pending change of the old pawn"), S.Pending(Pending, Elapsed));
	TestTrue(TEXT("New pawn in A"), S.Selected() == A->GetZone());
	// Pawn 2 を B の場所に: 遠くの新しい Pawn も、すぐに決め直す。
	TestTrue(TEXT("Back to pawn 1 (at B): B at once"), S.At(Far + FVector(10000.0, 0.0, 0.0), Dt, Pawn1) == B->GetZone());
	// Pawn が無い: すぐに離れる（Exit Delay なし）。要求も消える。
	const FACFCameraRequestHandle Request = S.Zones->GetZoneRequest(S.Player);
	TestTrue(TEXT("No pawn: no zone at once"), S.Zones->UpdatePlayer(S.Player, static_cast<const FVector*>(nullptr)) == nullptr);
	TestFalse(TEXT("No pawn: request released"), S.Acf->GetDirector()->HasRequest(Request));
	TestTrue(TEXT("The same pawn again (re-possessed): at once"), S.At(Far + FVector(10000.0, 0.0, 0.0), Dt, Pawn1) == B->GetZone());
	S.Cleanup(*this);
	return true;
}

// -------------------------------------------------------------------------------------------------
// 実際の Pawn でのフレーム処理: テレポートはゾーンのカメラをカットする。画面にある Lock-On / フィニッシャーは画面を握ったまま。
// NotifyTeleport。Pause は待ちを保つ。Possess・Pawn の破棄。

namespace ACFZoneDwellTests
{
	struct FFlow
	{
		FAutomationTestBase* Test = nullptr;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<UACFCameraZoneSubsystem> Zones;
		TWeakObjectPtr<APlayerController> Controller;
		TWeakObjectPtr<UACFCameraSubsystem> Acf;
		TWeakObjectPtr<APawn> OriginalPawn;
		ACFTestEnvironment::FGlobalStateGuard Guard;
		TArray<TWeakObjectPtr<AActor>> Spawned;
		TArray<TStrongObjectPtr<UObject>> Keep;
		FVector Origin = FVector::ZeroVector;
		FRotator SavedControlRotation = FRotator::ZeroRotator;
		bool bStarted = false;
		uint64 Mark = 0;
		int32 Count = 0;
		int32 TeleportsMark = 0;
		float ElapsedMark = 0.f;
		double TimeMark = 0.0;
		bool bPaused = false;
		TWeakObjectPtr<AACFCameraZone> A;
		TWeakObjectPtr<AACFCameraZone> B;
		TWeakObjectPtr<APawn> NewPawn;
		FACFCameraRequestHandle Explore;
		FACFCameraRequestHandle LockOn;
		FACFCameraSequenceHandle Finisher;

		ULocalPlayer* Player() const { return Controller.IsValid() ? Controller->GetLocalPlayer() : nullptr; }
		UACFCameraDirector* Director() const { return Acf.IsValid() ? Acf->GetDirector() : nullptr; }
		APawn* Pawn() const { return Controller.IsValid() ? Controller->GetPawn() : nullptr; }
		APlayerCameraManager* PCM() const { return Controller.IsValid() ? Controller->PlayerCameraManager.Get() : nullptr; }
		bool Waited(uint64 Frames) const { return GFrameCounter >= Mark + Frames; }
		FACFCameraRequestHandle ZoneRequest() const { return Zones->GetZoneRequest(Player()); }

		bool Start(FAutomationTestBase& InTest)
		{
			Test = &InTest;
			World = ACFTestEnvironment::FindGameWorld();
			Zones = World.IsValid() ? World->GetSubsystem<UACFCameraZoneSubsystem>() : nullptr;
			Controller = World.IsValid() ? World->GetFirstPlayerController() : nullptr;
			Acf = Player() ? Player()->GetSubsystem<UACFCameraSubsystem>() : nullptr;
			if (!World.IsValid() || !World->HasBegunPlay() || !Zones.IsValid() || !Acf.IsValid() || !Pawn() || !PCM())
			{
				InTest.AddWarning(TEXT("Skipped: needs a game World with the first player's pawn and camera (run with -game)."));
				return false;
			}
			Guard.Capture(World.Get());
			SavedControlRotation = Controller->GetControlRotation();
			ACFTestEnvironment::BeginScenario(*Acf);
			OriginalPawn = Pawn();
			Origin = Pawn()->GetActorLocation();
			bStarted = true;
			return true;
		}

		UACFCameraPreset* Fixed(const FVector& Location)
		{
			UACFCameraPreset* Preset = ACFTests::MakeFixedPreset(Location, 70.f);
			Keep.Emplace(Preset);
			return Preset;
		}

		AACFCameraZone* Zone(const FVector& Center, float EnterDelay, float BlendIn, const FVector& CameraLocation)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AACFCameraZone* Zone = World->SpawnActor<AACFCameraZone>(Center, FRotator::ZeroRotator, Params);
			Zone->GetBox()->SetBoxExtent(FVector(400.0, 400.0, 400.0), false);
			UACFCameraZoneComponent* Component = Zone->GetZone();
			Component->Preset = Fixed(CameraLocation);
			Component->EnterDelay = EnterDelay;
			Component->bOverrideBlendIn = BlendIn > 0.f;
			Component->BlendIn = ACFTests::Linear(BlendIn);
			Component->bOverrideBlendOut = true;
			Component->BlendOut = ACFTests::Linear(0.5f);
			Spawned.Add(Zone);
			return Zone;
		}

		void MovePawn(const FVector& Location)
		{
			if (APawn* P = Pawn())
			{
				P->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}

		void Cleanup()
		{
			if (!bStarted)
			{
				return;
			}
			bStarted = false;
			if (bPaused)
			{
				UGameplayStatics::SetGamePaused(World.Get(), false);
			}
			if (Controller.IsValid() && OriginalPawn.IsValid() && Controller->GetPawn() != OriginalPawn.Get())
			{
				Controller->Possess(OriginalPawn.Get());
			}
			if (OriginalPawn.IsValid())
			{
				OriginalPawn->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (NewPawn.IsValid() && !NewPawn->IsActorBeingDestroyed())
			{
				NewPawn->Destroy();
			}
			for (const TWeakObjectPtr<AActor>& Actor : Spawned)
			{
				if (Actor.IsValid() && !Actor->IsActorBeingDestroyed())
				{
					Actor->Destroy();
				}
			}
			Spawned.Reset();
			if (Acf.IsValid())
			{
				if (Finisher.IsValid())
				{
					Acf->CancelCameraSequence(Finisher);
				}
				Acf->ReleaseCamera(LockOn);
				Acf->ReleaseCamera(Explore);
			}
			if (Controller.IsValid())
			{
				Controller->SetControlRotation(SavedControlRotation);
			}
			if (Test)
			{
				Test->TestFalse(TEXT("End: no zone request left"), Zones.IsValid() && ZoneRequest().IsValid());
				ACFTestEnvironment::EndScenario(*Test, Acf.Get(), PCM(), Guard);
			}
		}
	};

	using FStep = TFunction<bool(FFlow&)>;

	class FFlowCommand : public IAutomationLatentCommand
	{
	public:
		FFlowCommand(TSharedRef<FFlow> InFlow, TArray<FStep> InSteps) : Flow(InFlow), Steps(MoveTemp(InSteps)) {}
		virtual bool Update() override
		{
			if (++Frames > 1500)
			{
				Flow->Test->AddError(FString::Printf(TEXT("Zone dwell flow: step %d timed out."), Index));
				Flow->Cleanup();
				return true;
			}
			if (!Flow->World.IsValid() || !Flow->Acf.IsValid() || !Flow->Zones.IsValid())
			{
				Flow->Test->AddError(TEXT("World, camera subsystem or zone subsystem lost during the flow."));
				Flow->Cleanup();
				return true;
			}
			if (Index < Steps.Num() && Steps[Index](*Flow))
			{
				Flow->Mark = GFrameCounter;
				++Index;
			}
			if (Index >= Steps.Num())
			{
				Flow->Cleanup();
				return true;
			}
			return false;
		}
	private:
		TSharedRef<FFlow> Flow;
		TArray<FStep> Steps;
		int32 Index = 0;
		int32 Frames = 0;
	};
}

// 実際の Pawn でのテレポート: ゾーンからゾーン、ゾーンの外への移動はカット（レベルをまたいでブレンドしない）。Lock-On の下では画面は
// Lock-On のままで、ゾーンは後のために自分の Blend In を保つ。フィニッシャーの間はフィニッシャーのまま。NotifyTeleport。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellWorldTeleportTest, "ActionCameraFramework.Zone.World.TeleportCuts", ACFZoneDwellTests::Flags)
bool FACFZoneDwellWorldTeleportTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	TSharedRef<FFlow> Flow = MakeShared<FFlow>();
	if (!Flow->Start(*this))
	{
		return true;
	}
	TArray<FStep> Steps;
	Steps.Add([](FFlow& F)
	{
		// ゲームの探索用のカメラ（優先度 0）と、長い Enter Delay と 0.5 秒のブレンドを持つ、6000 cm 離れた2つのゾーン。
		FACFCameraRequestParams Params;
		Params.DebugName = TEXT("Explore");
		F.Explore = F.Acf->RequestCamera(F.Fixed(F.Origin + FVector(-300.0, 0.0, 300.0)), Params);
		F.A = F.Zone(F.Origin + FVector(0.0, 6000.0, 0.0), 3.f, 0.5f, F.Origin + FVector(0.0, 5400.0, 300.0));
		F.B = F.Zone(F.Origin + FVector(6000.0, 6000.0, 0.0), 3.f, 0.5f, F.Origin + FVector(6000.0, 5400.0, 300.0));
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(3); });
	Steps.Add([](FFlow& F)
	{
		F.TeleportsMark = F.Zones->GetNumTeleports(F.Player());
		F.MovePawn(F.Origin + FVector(0.0, 6000.0, 0.0)); // A の中へ
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		const FACFCameraEvaluationResult Result = F.Acf->GetLastEvaluationResult();
		F.Test->TestTrue(TEXT("Teleport into A: selected at once (Enter Delay 3 s ignored)"), F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone());
		F.Test->TestTrue(TEXT("Teleport detected by distance"), F.Zones->GetNumTeleports(F.Player()) > F.TeleportsMark);
		F.Test->TestTrue(TEXT("A in control"), Result.ActiveRequest == F.ZoneRequest());
		F.Test->TestFalse(TEXT("Cut: no blend (A's 0.5 s Blend In replaced)"), Result.bIsBlending);
		F.Test->TestTrue(TEXT("The real camera at A's camera"), F.PCM()->GetCameraLocation().Equals(F.Origin + FVector(0.0, 5400.0, 300.0), 1.0));
		F.MovePawn(F.Origin + FVector(6000.0, 6000.0, 0.0)); // A -> B
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		const FACFCameraEvaluationResult Result = F.Acf->GetLastEvaluationResult();
		F.Test->TestTrue(TEXT("Teleport A -> B: B at once"), F.Zones->GetSelectedZone(F.Player()) == F.B->GetZone() && Result.ActiveRequest == F.ZoneRequest());
		F.Test->TestFalse(TEXT("A -> B is a cut"), Result.bIsBlending);
		F.Test->TestTrue(TEXT("The real camera at B's camera"), F.PCM()->GetCameraLocation().Equals(F.Origin + FVector(6000.0, 5400.0, 300.0), 1.0));
		F.MovePawn(F.Origin); // ゾーンの外へ
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		const FACFCameraEvaluationResult Result = F.Acf->GetLastEvaluationResult();
		F.Test->TestTrue(TEXT("Teleport out: no zone, exploration camera"), F.Zones->GetSelectedZone(F.Player()) == nullptr && Result.ActiveRequest == F.Explore);
		F.Test->TestFalse(TEXT("Leaving by teleport is a cut (B's 0.5 s Blend Out replaced)"), Result.bIsBlending);
		// 画面の Lock-On の後で A の中へテレポート: Lock-On が画面を保つ。
		FACFCameraRequestParams Params;
		Params.Priority = 10;
		Params.DebugName = TEXT("LockOn");
		F.LockOn = F.Acf->RequestCamera(F.Fixed(F.Origin + FVector(0.0, -500.0, 500.0)), Params);
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.MovePawn(F.Origin + FVector(0.0, 6000.0, 0.0));
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		const FACFCameraEvaluationResult Result = F.Acf->GetLastEvaluationResult();
		F.Test->TestTrue(TEXT("Under the Lock-On: A selected and requested"), F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone() && F.ZoneRequest().IsValid());
		F.Test->TestTrue(TEXT("The Lock-On keeps the screen"), Result.ActiveRequest == F.LockOn && !Result.bIsBlending);
		F.Test->TestTrue(TEXT("The real camera at the Lock-On camera"), F.PCM()->GetCameraLocation().Equals(F.Origin + FVector(0.0, -500.0, 500.0), 1.0));
		// ゲームが Lock-On を終える: A が自分の Blend In で引き継ぐ（テレポートのカットは後のために残さない）。
		F.Acf->ReleaseCamera(F.LockOn);
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(1); });
	Steps.Add([](FFlow& F)
	{
		const FACFCameraEvaluationResult Result = F.Acf->GetLastEvaluationResult();
		F.Test->TestTrue(TEXT("After the Lock-On: A"), Result.ActiveRequest == F.ZoneRequest());
		F.Test->TestTrue(TEXT("... with A's Blend In (not a cut)"), Result.bIsBlending);
		// フィニッシャーの後で B の中へテレポート: フィニッシャーが画面を保ち、B へ戻る。
		F.Finisher = F.Acf->StartFinisherCameraWithPreset(F.Fixed(F.Origin + FVector(500.0, 500.0, 500.0)), nullptr, nullptr, 0.6f, FACFCameraBlendSettings::MakeCut(), FACFCameraBlendSettings::MakeCut());
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.MovePawn(F.Origin + FVector(6000.0, 6000.0, 0.0));
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.Test->TestTrue(TEXT("During the finisher: B selected"), F.Zones->GetSelectedZone(F.Player()) == F.B->GetZone());
		F.Test->TestTrue(TEXT("The finisher keeps the screen"), F.Acf->IsCameraSequencePlaying(F.Finisher)
			&& F.PCM()->GetCameraLocation().Equals(F.Origin + FVector(500.0, 500.0, 500.0), 1.0));
		return true;
	});
	Steps.Add([](FFlow& F) { return !F.Acf->IsCameraSequencePlaying(F.Finisher) && F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.Finisher = FACFCameraSequenceHandle();
		F.Test->TestTrue(TEXT("After the finisher: B"), F.Acf->GetLastEvaluationResult().ActiveRequest == F.ZoneRequest());
		// NotifyTeleport: ゲームのテレポートの通知つきで A の中へ少し動くと、すぐに A が選ばれる（Enter Delay 3 秒）。
		F.MovePawn(F.Origin + FVector(0.0, 7000.0, 0.0)); // A の中心から 1000 cm: A（Extent 400）の外で、B からの普通の歩き
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.MovePawn(F.Origin + FVector(0.0, 6300.0, 0.0)); // 700 cm: Teleport Distance より下で、A の中へ
		F.Acf->NotifyTeleport(true);
		F.TeleportsMark = F.Zones->GetNumTeleports(F.Player());
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.Test->TestTrue(TEXT("NotifyTeleport: A at once (no 3 s Enter Delay)"), F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone());
		F.Test->TestTrue(TEXT("NotifyTeleport counted"), F.Zones->GetNumTeleports(F.Player()) > F.TeleportsMark);
		F.MovePawn(F.Origin);
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	return true;
}

// Pause は待ちを保つ（時間が進まない）。Possess した新しい Pawn は、新しい追従の対象でゾーンの要求を保つ。Pawn が破棄されると
// すぐに解放する。Possess し直すと、すぐに選ぶ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneDwellWorldPauseTest, "ActionCameraFramework.Zone.World.PauseAndPossession", ACFZoneDwellTests::Flags)
bool FACFZoneDwellWorldPauseTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneDwellTests;
	TSharedRef<FFlow> Flow = MakeShared<FFlow>();
	if (!Flow->Start(*this))
	{
		return true;
	}
	TArray<FStep> Steps;
	Steps.Add([](FFlow& F)
	{
		F.A = F.Zone(F.Origin, 0.5f, 0.f, F.Origin + FVector(-600.0, 0.0, 300.0)); // Pawn の周り: A を待つ
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(3); });
	Steps.Add([](FFlow& F)
	{
		UACFCameraZoneComponent* Pending = nullptr;
		F.Test->TestTrue(TEXT("Waiting for A"), F.Zones->GetPendingZone(F.Player(), Pending, F.ElapsedMark) && Pending == F.A->GetZone() && F.Zones->GetSelectedZone(F.Player()) == nullptr);
		F.bPaused = UGameplayStatics::SetGamePaused(F.World.Get(), true);
		if (!F.bPaused)
		{
			F.Test->AddWarning(TEXT("The game mode refused to pause: pause check skipped."));
		}
		UACFCameraZoneComponent* Unused = nullptr;
		F.Zones->GetPendingZone(F.Player(), Unused, F.ElapsedMark);
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(45); });
	Steps.Add([](FFlow& F)
	{
		UACFCameraZoneComponent* Pending = nullptr;
		float Elapsed = 0.f;
		if (F.bPaused)
		{
			F.Test->TestTrue(FString::Printf(TEXT("Paused 45 frames: the wait kept (%.3f == %.3f), nothing selected"), Elapsed, F.ElapsedMark),
				F.Zones->GetPendingZone(F.Player(), Pending, Elapsed) && Pending == F.A->GetZone() && FMath::IsNearlyEqual(Elapsed, F.ElapsedMark, 1e-4f) && F.Zones->GetSelectedZone(F.Player()) == nullptr);
			UGameplayStatics::SetGamePaused(F.World.Get(), false);
			F.bPaused = false;
		}
		F.TimeMark = F.World->GetTimeSeconds();
		return true;
	});
	// フレームではなくゲーム時間で: -NullRHI は1秒に数百フレームで動くため。
	Steps.Add([](FFlow& F) { return F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone() || F.World->GetTimeSeconds() > F.TimeMark + 3.0; });
	Steps.Add([](FFlow& F)
	{
		F.Test->TestTrue(TEXT("Resumed: A selected after its delay"), F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone() && F.ZoneRequest().IsValid());
		// A の中の新しい Pawn を Possess する。
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APawn* New = F.World->SpawnActor<APawn>(F.OriginalPawn->GetClass(), FTransform(F.Origin + FVector(0.0, 150.0, 0.0)), Params);
		if (!F.Test->TestNotNull(TEXT("New pawn"), New))
		{
			return true;
		}
		F.NewPawn = New;
		F.TeleportsMark = F.Zones->GetNumTeleports(F.Player());
		F.Count = F.ZoneRequest().GetId();
		F.Controller->Possess(New);
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		if (!F.NewPawn.IsValid())
		{
			return true;
		}
		TArray<FACFCameraRequestInfo> Infos;
		F.Director()->GetRequestInfos(Infos);
		const FACFCameraRequestHandle Handle = F.ZoneRequest();
		const FACFCameraRequestInfo* Info = Infos.FindByPredicate([Handle](const FACFCameraRequestInfo& Entry) { return Entry.Handle == Handle; });
		F.Test->TestTrue(TEXT("New pawn: seen as a pawn change"), F.Zones->GetNumTeleports(F.Player()) > F.TeleportsMark);
		F.Test->TestTrue(TEXT("Same zone: the same request kept"), Handle.IsValid() && Handle.GetId() == F.Count);
		F.Test->TestTrue(FString::Printf(TEXT("Follow target = the new pawn (%s)"), Info ? *Info->FollowTarget : TEXT("-")), Info && Info->FollowTarget.Contains(F.NewPawn->GetActorNameOrLabel()));
		F.NewPawn->Destroy(); // Controller に Pawn が無くなった
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.Test->TestTrue(TEXT("No pawn: no zone, no zone request"), F.Zones->GetSelectedZone(F.Player()) == nullptr && !F.ZoneRequest().IsValid());
		F.TeleportsMark = F.Zones->GetNumTeleports(F.Player());
		F.Controller->Possess(F.OriginalPawn.Get());
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	Steps.Add([](FFlow& F)
	{
		F.Test->TestTrue(TEXT("Re-possessed: A at once (no 0.5 s Enter Delay), requested"), F.Zones->GetSelectedZone(F.Player()) == F.A->GetZone() && F.ZoneRequest().IsValid());
		F.Test->TestTrue(TEXT("Re-possession counted as a pawn change"), F.Zones->GetNumTeleports(F.Player()) > F.TeleportsMark);
		F.A->Destroy();
		return true;
	});
	Steps.Add([](FFlow& F) { return F.Waited(2); });
	ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
