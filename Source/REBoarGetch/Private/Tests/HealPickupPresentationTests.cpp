#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Item/HealPickupPresentationComponent.h"
#include "Component/HealthComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Item/HealPickup.h"
#include "Components/CapsuleComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/BoarPlayerCharacter.h"
#include "Item/HealPickupMotion.h"

// 回復アイテム（ミニバッテリーセル）の出現・待機・吸い込み演出の回帰テスト。
// 見た目（跳ね方・光り方・気持ちよさ）はPIEで確認する。ここでは動きの段階、位置がずれないこと、
// 回復は接触の瞬間に確定し、Actorは吸い込みを終えてから消えることを検証する。

/** Componentの保護されたTickを直接進めるためのテスト専用の窓口（HealPickupPresentationComponent.hでfriend指定）。 */
struct FHealPickupPresentationTestAccess
{
	/** DeltaTime秒だけTickを進めます。 */
	static void Tick(UHealPickupPresentationComponent* Component, float DeltaTime)
	{
		Component->TickComponent(DeltaTime, LEVELTICK_All, nullptr);
	}

	/** プレイヤーの接触を直接通知します（物理なしのWorldではOverlapが起きないため）。 */
	static void Touch(AHealPickup* Pickup, AActor* Other)
	{
		Pickup->OnPickupBeginOverlap(nullptr, Other, nullptr, 0, false, FHitResult());
	}

	/** 待機に移ったか。 */
	static bool IsIdle(const UHealPickupPresentationComponent* Component)
	{
		return Component->Phase == UHealPickupPresentationComponent::EPhase::Idle;
	}
};

namespace HealPickupPresentationTests
{
	/** 浮動小数の比較の許容差（cm・倍率）。 */
	constexpr float Tolerance = 0.01f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHealPickupMotionTest, "REBoarGetch.Spec.HealPickupPresentation.Motion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHealPickupMotionTest::RunTest(const FString& Parameters)
{
	using namespace HealPickupPresentationTests;
	const FHealPickupAppearMotion Appear;

	// 出現：地面寄りの始点から、待機位置より少し上を通って待機位置に着く。
	const FHealPickupAppearPose Start = FHealPickupMotion::EvaluateAppear(0.f, Appear);
	TestEqual(TEXT("出現は始点の深さから"), Start.Offset, -Appear.StartDepth, Tolerance);
	TestEqual(TEXT("出現は小さく始まる"), Start.Scale, Appear.StartScale, Tolerance);

	float Peak = -BIG_NUMBER;
	for (int32 Step = 0; Step <= 100; ++Step)
		Peak = FMath::Max(Peak, FHealPickupMotion::EvaluateAppear(Appear.Duration * Step / 100.f, Appear).Offset);
	TestTrue(TEXT("待機位置より上へ跳ねる"), Peak > 0.f);
	TestTrue(TEXT("跳ね過ぎない（BounceHeight以内）"), Peak <= Appear.BounceHeight + Tolerance);

	const FHealPickupAppearPose End = FHealPickupMotion::EvaluateAppear(Appear.Duration, Appear);
	TestTrue(TEXT("Duration で出現が終わる"), End.bFinished);
	TestEqual(TEXT("出現の終点は待機位置"), End.Offset, 0.f, Tolerance);
	TestEqual(TEXT("出現の終点は等倍"), End.Scale, 1.f, Tolerance);
	const FHealPickupAppearPose JustBefore = FHealPickupMotion::EvaluateAppear(Appear.Duration * 0.999f, Appear);
	TestEqual(TEXT("出現の終わり際は待機位置へ連続する"), JustBefore.Offset, 0.f, 0.2f);

	// 待機：浮遊は0から始まり、長時間でも振れ幅と発光の脈動の範囲を外れない。
	const FHealPickupIdleMotion Idle;
	FHealPickupIdleState State;
	TestEqual(TEXT("浮遊は待機位置から始まる"), FHealPickupMotion::GetBobOffset(State, Idle), 0.f, Tolerance);
	float MaxBob = 0.f;
	float MinGlow = BIG_NUMBER;
	float MaxGlow = -BIG_NUMBER;
	for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
	{
		State = FHealPickupMotion::Advance(State, 1.f / 60.f, Idle);
		MaxBob = FMath::Max(MaxBob, FMath::Abs(FHealPickupMotion::GetBobOffset(State, Idle)));
		const float Glow = FHealPickupMotion::GetGlowScale(State, Idle);
		MinGlow = FMath::Min(MinGlow, Glow);
		MaxGlow = FMath::Max(MaxGlow, Glow);
	}
	TestTrue(TEXT("浮遊は振れ幅以内"), MaxBob <= Idle.BobAmplitude + Tolerance);
	TestTrue(TEXT("回転角は範囲内に折り返す"), State.SpinDegrees >= 0.f && State.SpinDegrees < 360.f);
	TestTrue(TEXT("発光は脈打つ"), MaxGlow - MinGlow > Idle.GlowPulseAmount);
	TestTrue(TEXT("発光は1±GlowPulseAmountの範囲"), MinGlow >= 1.f - Idle.GlowPulseAmount - Tolerance
		&& MaxGlow <= 1.f + Idle.GlowPulseAmount + Tolerance);

	// 吸い込み：明るく始まり、最後に一気に小さくなって終わる。
	const FHealPickupCollectMotion Collect;
	const FHealPickupCollectPose CollectStart = FHealPickupMotion::EvaluateCollect(0.f, Collect);
	TestFalse(TEXT("吸い込み開始"), CollectStart.bFinished);
	TestEqual(TEXT("吸い込みは元の位置から"), CollectStart.Travel, 0.f, Tolerance);
	TestEqual(TEXT("取得の瞬間が最も明るい"), CollectStart.GlowScale, Collect.GlowBoost, Tolerance);
	const FHealPickupCollectPose Half = FHealPickupMotion::EvaluateCollect(Collect.Duration * 0.5f, Collect);
	TestTrue(TEXT("前半はゆっくり進む（加速する吸い込み）"), Half.Travel < 0.5f);
	const FHealPickupCollectPose CollectEnd = FHealPickupMotion::EvaluateCollect(Collect.Duration, Collect);
	TestTrue(TEXT("Duration で吸い込みが終わる"), CollectEnd.bFinished);
	TestEqual(TEXT("吸い込み先に着く"), CollectEnd.Travel, 1.f, Tolerance);
	TestEqual(TEXT("消え切る"), CollectEnd.Scale, 0.f, Tolerance);
	TestTrue(TEXT("長い停止演出にしない（0.3秒以内）"), Collect.Duration <= 0.3f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHealPickupPresentationLifecycleTest, "REBoarGetch.Spec.HealPickupPresentation.Lifecycle",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHealPickupPresentationLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace HealPickupPresentationTests;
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

	// 出現させるBPの構成：見た目のMeshは演出Componentの子で、取得判定（Root）は演出で動かない。
	const TSubclassOf<AHealPickup> BatteryClass = LoadClass<AHealPickup>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell.BP_RecoveryBatteryCell_C"));
	if (!TestNotNull(TEXT("BP_RecoveryBatteryCell"), BatteryClass.Get()))
		return false;

	AHealPickup* Battery = World->SpawnActor<AHealPickup>(BatteryClass, FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	UHealPickupPresentationComponent* Visual = Battery ? Battery->FindComponentByClass<UHealPickupPresentationComponent>() : nullptr;
	if (!TestNotNull(TEXT("演出Component"), Visual))
		return false;

	const UStaticMeshComponent* Mesh = Battery->FindComponentByClass<UStaticMeshComponent>();
	TestTrue(TEXT("Meshは演出Componentの子"), Mesh && Mesh->GetAttachParent() == Visual);
	TestTrue(TEXT("Meshに発光スロットがある"), Mesh && Mesh->GetMaterialIndex(Visual->GlowSlotName) != INDEX_NONE);
	TestNotNull(TEXT("回復VFXを設定済み"), Visual->RestoreEffect.Get());

	// 待機まではNiagara・SEを使わずに、動きと寿命だけを確かめる（回復VFXは取得の確認で戻す）。
	UNiagaraSystem* const RestoreEffect = Visual->RestoreEffect.Get();
	Visual->RestoreEffect = nullptr;
	Visual->AppearSound = nullptr;
	Battery->DispatchBeginPlay();

	USphereComponent* Trigger = Battery->FindComponentByClass<USphereComponent>();
	if (!TestNotNull(TEXT("取得判定"), Trigger))
		return false;

	const FVector TriggerLocation = Trigger->GetComponentLocation();
	const FVector Base = Visual->GetRelativeLocation() + FVector(0.f, 0.f, Visual->AppearMotion.StartDepth);
	TestTrue(TEXT("出現は待機位置より下から始まる"), Visual->GetRelativeLocation().Z < Base.Z);

	constexpr float FrameTime = 1.f / 60.f;
	for (float Time = 0.f; Time < Visual->AppearMotion.Duration + FrameTime; Time += FrameTime)
		FHealPickupPresentationTestAccess::Tick(Visual, FrameTime);
	TestTrue(TEXT("出現の後は待機する"), FHealPickupPresentationTestAccess::IsIdle(Visual));

	float MaxDeviation = 0.f;
	for (int32 Frame = 0; Frame < 60 * 30; ++Frame)
	{
		FHealPickupPresentationTestAccess::Tick(Visual, FrameTime);
		const FVector Offset = Visual->GetRelativeLocation() - Base;
		MaxDeviation = FMath::Max(MaxDeviation, FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)));
		MaxDeviation = FMath::Max(MaxDeviation, FMath::Abs(Offset.Z) - Visual->IdleMotion.BobAmplitude);
	}
	TestTrue(TEXT("30秒待機しても基準位置からずれない"), MaxDeviation <= Tolerance);
	TestTrue(TEXT("取得判定は演出で動かない"), Trigger->GetComponentLocation().Equals(TriggerLocation));

	// 回復は接触の瞬間に確定し、Actorは吸い込みの間だけ残る。
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	auto* Player = PlayerClass ? World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(300, 0, 100), FRotator::ZeroRotator, Spawn) : nullptr;
	UHealthComponent* Health = Player ? Player->GetHealthComponent() : nullptr;
	if (!TestNotNull(TEXT("Player"), Health) || !TestTrue(TEXT("HP初期化"), Health->InitializeHealth()))
		return false;

	Health->TakeDamage(2.f);
	Visual->RestoreEffect = RestoreEffect;
	const float Before = Health->GetCurrentHealth();
	FHealPickupPresentationTestAccess::Touch(Battery, Player);
	TestEqual(TEXT("接触の瞬間に1回復"), Health->GetCurrentHealth(), Before + 1.f);
	TestTrue(TEXT("吸い込み中"), Visual->IsPlayingCollect());
	TestFalse(TEXT("吸い込みの間は消えない"), Battery->IsActorBeingDestroyed());
	TestTrue(TEXT("安全策の寿命を付ける"), Battery->GetLifeSpan() > 0.f);

	const float StartDistance = FVector::Dist(Visual->GetComponentLocation(), Player->GetActorLocation());
	FHealPickupPresentationTestAccess::Tick(Visual, Visual->CollectMotion.Duration * 0.75f);
	TestTrue(TEXT("プレイヤーへ近づく"), FVector::Dist(Visual->GetComponentLocation(), Player->GetActorLocation()) < StartDistance);

	FHealPickupPresentationTestAccess::Touch(Battery, Player);
	TestEqual(TEXT("吸い込み中に重ねて触れても回復しない"), Health->GetCurrentHealth(), Before + 1.f);

	FHealPickupPresentationTestAccess::Tick(Visual, Visual->CollectMotion.Duration);
	TestFalse(TEXT("吸い込みが終わる"), Visual->IsPlayingCollect());
	TestTrue(TEXT("吸い込みの後に消える"), Battery->IsActorBeingDestroyed());

	// 回復VFXは取得したPlayerの足元へ付けて出す（走り抜けても置いて行かれない）。
	// Poolから出たComponentはPlayerの所有にならないので、PlayerのRootに付いた子から探す。
	TArray<USceneComponent*> Attached;
	Player->GetRootComponent()->GetChildrenComponents(false, Attached);
	UNiagaraComponent* Found = nullptr;
	for (USceneComponent* Child : Attached)
	{
		UNiagaraComponent* Effect = Cast<UNiagaraComponent>(Child);
		if (Effect && Effect->GetAsset() == RestoreEffect)
			Found = Effect;
	}
	UNiagaraComponent* const* Restore = Found ? &Found : nullptr;
	// 描画の無い検証Worldでは、NiagaraがComponentを出さない（事前Culling）ことがある。そのときは付け先の確認だけを省く。
	UNiagaraComponent* Probe = UNiagaraFunctionLibrary::SpawnSystemAttached(RestoreEffect, Player->GetRootComponent(), NAME_None,
		FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, true, ENCPoolMethod::None);
	if (!Probe)
	{
		AddInfo(TEXT("この検証WorldではNiagaraを出せないため、回復VFXの付け先の確認を省きます。"));
	}
	else if (TestNotNull(TEXT("回復VFXはPlayerに付く"), Restore))
	{
		const float FeetZ = Player->GetActorLocation().Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		TestEqual(TEXT("回復VFXは足元"), static_cast<float>((*Restore)->GetComponentLocation().Z), FeetZ, 1.f);
		const FVector Moved = (*Restore)->GetComponentLocation() + FVector(500.f, 0.f, 0.f);
		Player->SetActorLocation(Player->GetActorLocation() + FVector(500.f, 0.f, 0.f));
		TestTrue(TEXT("Playerが動くと回復VFXも付いて行く"), (*Restore)->GetComponentLocation().Equals(Moved, 1.f));
	}
	return true;
}
#endif
