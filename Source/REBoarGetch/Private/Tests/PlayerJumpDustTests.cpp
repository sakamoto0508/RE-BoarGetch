#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/PlayerAirNetDropComponent.h"
#include "Player/PlayerJumpDustComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BoarPlayerCharacter.h"

// ジャンプ・二段ジャンプ・着地の土煙の発生契機の回帰テスト。
// 見た目（量・広がり・タイミング）はPIEで確認する。ここでは「成立した動作に対応する種類が1回だけ出る」ことと、
// 落下速度による着地の強さの解決だけを検証する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerJumpDustTest, "REBoarGetch.Spec.PlayerJumpDust",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerJumpDustTest::RunTest(const FString& Parameters)
{
	// 着地の強さ：しきい値未満は出さず、範囲内は補間、上限以上は最大で頭打ち。
	{
		const UPlayerJumpDustComponent* Defaults = GetDefault<UPlayerJumpDustComponent>();
		TestFalse(TEXT("小さな段差（しきい値未満）では出さない"), Defaults->ResolveLandingSettings(Defaults->MinLandingFallSpeed - 1.0f).IsSet());

		const TOptional<FPlayerJumpDustSettings> Weak = Defaults->ResolveLandingSettings(Defaults->MinLandingFallSpeed);
		const TOptional<FPlayerJumpDustSettings> Strong = Defaults->ResolveLandingSettings(Defaults->FullLandingFallSpeed * 2.0f);
		if (TestTrue(TEXT("しきい値ちょうどで出す"), Weak.IsSet()) && TestTrue(TEXT("高所落下で出す"), Strong.IsSet()))
		{
			TestEqual(TEXT("しきい値ではLandingMinの粒数"), Weak->SpawnCount, Defaults->LandingMin.SpawnCount);
			TestEqual(TEXT("上限以上はLandingFullの粒数"), Strong->SpawnCount, Defaults->LandingFull.SpawnCount);
			TestTrue(TEXT("着地は地上ジャンプより粒が多い"), Weak->SpawnCount > Defaults->GroundJump.SpawnCount);
		}
		TestTrue(TEXT("二段ジャンプの煙は下向き"), Defaults->AirJump.VerticalSpeed < 0.0f);
		TestTrue(TEXT("叩き付けの足元は高所の着地より大きい"), Defaults->AirNetSlamFeet.SizeScale > Defaults->LandingFull.SizeScale);
		TestTrue(TEXT("叩き付けの足元は高所の着地より広がる"), Defaults->AirNetSlamFeet.OutwardSpeed > Defaults->LandingFull.OutwardSpeed);
	}

	// 網の土煙の位置：先頭が網の先、続いて棒の上を網の先から根元へ等間隔（根元は足元と重なるので含めない）。
	{
		const FVector Handle(0, 0, 0);
		const FVector Head(0, 0, 180);
		const TArray<FVector> Points = UPlayerJumpDustComponent::MakeNetSlamDustPoints(Handle, Head, 2);
		if (TestEqual(TEXT("網の先1点 + 棒2点"), Points.Num(), 3))
		{
			TestEqual(TEXT("先頭は網の先"), Points[0], Head);
			TestEqual(TEXT("棒の1点目は網の先寄り（2/3）"), Points[1], FVector(0, 0, 120));
			TestEqual(TEXT("棒の2点目は根元寄り（1/3）"), Points[2], FVector(0, 0, 60));
		}
		TestEqual(TEXT("棒0点なら網の先だけ"), UPlayerJumpDustComponent::MakeNetSlamDustPoints(Handle, Head, 0).Num(), 1);
		TestEqual(TEXT("負の数は0点扱い"), UPlayerJumpDustComponent::MakeNetSlamDustPoints(Handle, Head, -3).Num(), 1);
	}

	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;

	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass))
		return false;

	ABoarPlayerCharacter* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Player"), Player))
		return false;

	UPlayerJumpDustComponent* Dust = Player->FindComponentByClass<UPlayerJumpDustComponent>();
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	if (!TestNotNull(TEXT("Player BPにJumpDustComponentがある"), Dust) || !TestNotNull(TEXT("Movement"), Move))
		return false;

	if (!TestNotNull(TEXT("Player BPに保存された土煙Niagara"), Dust->DustSystem.Get()))
		return false;

	ACharacter* Character = Player;
	const auto Count = [Dust](EPlayerJumpDustKind Kind) { return Dust->GetDustSpawnCount(Kind); };

	// CheckJumpInputと同じく、成立後に加算済みのJumpCurrentCountでOnJumpedを呼ぶ。
	Character->JumpCurrentCount = 1;
	Character->OnJumped();
	TestEqual(TEXT("地上ジャンプで地上の土煙が1回"), Count(EPlayerJumpDustKind::GroundJump), 1);
	TestEqual(TEXT("地上ジャンプでは空中の煙を出さない"), Count(EPlayerJumpDustKind::AirJump), 0);

	Character->JumpCurrentCount = 2;
	Character->OnJumped();
	TestEqual(TEXT("二段ジャンプで空中の煙が1回"), Count(EPlayerJumpDustKind::AirJump), 1);
	TestEqual(TEXT("二段ジャンプでは地上の土煙を出さない"), Count(EPlayerJumpDustKind::GroundJump), 1);

	// 着地：Landedは接地直前の速度で呼ばれる（Velocity.Zは着地後に0へ戻る）。
	FHitResult Floor;
	Floor.bBlockingHit = true;
	Floor.ImpactPoint = FVector(0, 0, 10);
	Floor.ImpactNormal = FVector::UpVector;

	Move->Velocity = FVector(0, 0, -(Dust->MinLandingFallSpeed * 0.5f));
	Character->Landed(Floor);
	TestEqual(TEXT("小さな段差の着地では出さない"), Count(EPlayerJumpDustKind::Landing), 0);

	Move->Velocity = FVector(0, 0, -(Dust->MinLandingFallSpeed + 100.0f));
	Character->Landed(Floor);
	TestEqual(TEXT("通常の着地で1回"), Count(EPlayerJumpDustKind::Landing), 1);
	TestEqual(TEXT("着地はジャンプの煙を増やさない"), Count(EPlayerJumpDustKind::GroundJump) + Count(EPlayerJumpDustKind::AirJump), 2);

	// 空中アミの急降下からの着地：Landedは移動モードがWalkingへ切り替わる前（段階が急降下のまま）に呼ばれる。
	UPlayerAirNetDropComponent* AirNet = Player->GetAirNetDropComponent();
	if (TestNotNull(TEXT("空中アミComponent"), AirNet))
	{
		AirNet->Phase = EAirNetDropPhase::Drop;
		Move->Velocity = FVector(0, 0, -AirNet->MaxFallSpeed);
		Character->Landed(Floor);
		AirNet->Phase = EAirNetDropPhase::None;
		// 検証Worldには網を装備しておらず物理Sceneも無いため、足元の1か所だけになる。
		TestEqual(TEXT("空中アミの急降下からの着地は叩き付けの土煙を出す"), Count(EPlayerJumpDustKind::AirNetSlam), 1);
		TestEqual(TEXT("叩き付けでは通常の着地の土煙を出さない"), Count(EPlayerJumpDustKind::Landing), 1);
	}

	// 演出無効時はどの契機でも出さない（Gameplay側の処理は変わらない）。
	Dust->bEnabled = false;
	Character->JumpCurrentCount = 1;
	Character->OnJumped();
	Character->Landed(Floor);
	TestEqual(TEXT("無効時は地上ジャンプの土煙を出さない"), Count(EPlayerJumpDustKind::GroundJump), 1);
	TestEqual(TEXT("無効時は着地の土煙を出さない"), Count(EPlayerJumpDustKind::Landing), 1);
	return true;
}
#endif
