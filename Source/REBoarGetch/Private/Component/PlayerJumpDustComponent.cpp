#include "Component/PlayerJumpDustComponent.h"

#include "Components/CapsuleComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace PlayerJumpDust
{
	/** 地面を探すTraceの開始位置をCapsule下端より少し上（cm）にして、接地中の微小なめり込みでも当たるようにする。 */
	constexpr float GroundTraceStartOffset = 15.0f;
}

FPlayerJumpDustSettings FPlayerJumpDustSettings::Lerp(const FPlayerJumpDustSettings& A, const FPlayerJumpDustSettings& B, float Alpha)
{
	FPlayerJumpDustSettings Result;
	Result.SpawnCount = FMath::RoundToInt(FMath::Lerp(static_cast<float>(A.SpawnCount), static_cast<float>(B.SpawnCount), Alpha));
	Result.SizeScale = FMath::Lerp(A.SizeScale, B.SizeScale, Alpha);
	Result.Lifetime = FMath::Lerp(A.Lifetime, B.Lifetime, Alpha);
	Result.OutwardSpeed = FMath::Lerp(A.OutwardSpeed, B.OutwardSpeed, Alpha);
	Result.VerticalSpeed = FMath::Lerp(A.VerticalSpeed, B.VerticalSpeed, Alpha);
	Result.SpawnRadius = FMath::Lerp(A.SpawnRadius, B.SpawnRadius, Alpha);
	Result.Spread = FMath::Lerp(A.Spread, B.Spread, Alpha);
	Result.DustColor = FMath::Lerp(A.DustColor, B.DustColor, Alpha);
	Result.LocationOffset = FMath::Lerp(A.LocationOffset, B.LocationOffset, Alpha);
	return Result;
}

UPlayerJumpDustComponent::UPlayerJumpDustComponent()
{
	// 通知を受けたときだけ動くため、毎フレームの更新は不要。
	PrimaryComponentTick.bCanEverTick = false;

	// 既定のアセット。BPのComponent（Details）で差し替え・解除できる。
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DustFinder(TEXT("/Game/REBoarGetch/Art/VFX/Player/NS_PlayerJumpDust"));
	DustSystem = DustFinder.Object;

	// 初期値はデザイン仕様（地上ジャンプ：4〜6粒・直径40〜60cm・0.30秒、二段：3〜5粒・30〜50cm・0.25秒、
	// 着地：8〜12粒・70〜120cm・0.45秒）に合わせた目安。最終値はBPのDetailsでPIEを見て調整する。
	GroundJump = FPlayerJumpDustSettings(/*SpawnCount=*/5, /*SizeScale=*/0.55f, /*Lifetime=*/0.30f, /*OutwardSpeed=*/110.0f, /*VerticalSpeed=*/45.0f, /*SpawnRadius=*/6.0f);

	// 空気を蹴った感覚を地上の土煙と区別するため、下向きに吹き出し、小さく白く短くする。
	AirJump = FPlayerJumpDustSettings(/*SpawnCount=*/4, /*SizeScale=*/0.42f, /*Lifetime=*/0.25f, /*OutwardSpeed=*/80.0f, /*VerticalSpeed=*/-110.0f, /*SpawnRadius=*/4.0f);
	AirJump.DustColor = FLinearColor(0.99f, 0.99f, 0.97f, 1.0f);

	// 着地は地面に沿って放射状に広げるため、上向き速度を抑えて外向きを強くする。
	LandingMin = FPlayerJumpDustSettings(/*SpawnCount=*/7, /*SizeScale=*/0.55f, /*Lifetime=*/0.38f, /*OutwardSpeed=*/150.0f, /*VerticalSpeed=*/25.0f, /*SpawnRadius=*/8.0f);
	LandingFull = FPlayerJumpDustSettings(/*SpawnCount=*/12, /*SizeScale=*/0.80f, /*Lifetime=*/0.50f, /*OutwardSpeed=*/280.0f, /*VerticalSpeed=*/40.0f, /*SpawnRadius=*/12.0f);
}

bool UPlayerJumpDustComponent::CanSpawnDust() const
{
	const UWorld* World = GetWorld();
	if (!bEnabled || !DustSystem || !World || !World->IsGameWorld())
		return false;

	// Capture演出・クリア・GameOver・中断中は出さない（GameModeが無いテスト用Levelでは出す）。
	return ABoarGameMode::IsStageProgressAllowed(this);
}

void UPlayerJumpDustComponent::HandleJumped(bool bAirJump)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !CanSpawnDust())
		return;

	FVector Foot = Character->GetActorLocation();
	if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		Foot.Z -= Capsule->GetScaledCapsuleHalfHeight();

	// 二段ジャンプは地上に煙を出さないため、地面を探さずに空中の足元から出す。
	if (bAirJump)
	{
		SpawnDust(EPlayerJumpDustKind::AirJump, AirJump, Foot, FVector::UpVector);
		return;
	}

	// OnJumpedは跳躍速度を入れた直後・移動前に呼ばれるため、Capsuleはまだ接地位置にある。
	// 段差の縁などで真下に地面が無い場合も、ジャンプは成立しているのでCapsule下端から出す。
	FVector Location = Foot;
	FVector Normal = FVector::UpVector;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerJumpDust), false, Character);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Foot + FVector(0.0, 0.0, PlayerJumpDust::GroundTraceStartOffset),
		Foot - FVector(0.0, 0.0, MaxGroundDistance), ECC_Visibility, Query))
	{
		Location = Hit.ImpactPoint;
		Normal = Hit.ImpactNormal;
	}

	SpawnDust(EPlayerJumpDustKind::GroundJump, GroundJump, Location, Normal);
}

TOptional<FPlayerJumpDustSettings> UPlayerJumpDustComponent::ResolveLandingSettings(float FallSpeed) const
{
	if (FallSpeed < MinLandingFallSpeed)
		return {};

	const float Range = FMath::Max(FullLandingFallSpeed - MinLandingFallSpeed, 1.0f);
	const float Alpha = FMath::Clamp((FallSpeed - MinLandingFallSpeed) / Range, 0.0f, 1.0f);
	return FPlayerJumpDustSettings::Lerp(LandingMin, LandingFull, Alpha);
}

void UPlayerJumpDustComponent::HandleLanded(const FHitResult& Hit, float FallSpeed)
{
	if (!CanSpawnDust())
		return;

	const TOptional<FPlayerJumpDustSettings> Settings = ResolveLandingSettings(FallSpeed);
	if (!Settings.IsSet())
		return;

	// 坂道でも接地面に沿って広がるよう、着地面の法線を渡す。
	const FVector Normal = Hit.ImpactNormal.IsNearlyZero() ? FVector::UpVector : Hit.ImpactNormal;
	SpawnDust(EPlayerJumpDustKind::Landing, *Settings, Hit.ImpactPoint, Normal);
}

void UPlayerJumpDustComponent::SpawnDust(EPlayerJumpDustKind Kind, const FPlayerJumpDustSettings& Settings,
	const FVector& Location, const FVector& SurfaceNormal)
{
	if (Settings.SpawnCount <= 0)
		return;

	// 描画できない環境（NullRHIのテスト・Dedicated Server）ではSpawnがnullを返すため、契機の検証用に要求の時点で数える。
	switch (Kind)
	{
	case EPlayerJumpDustKind::GroundJump: ++GroundJumpDustCount; break;
	case EPlayerJumpDustKind::AirJump: ++AirJumpDustCount; break;
	case EPlayerJumpDustKind::Landing: ++LandingDustCount; break;
	}

	// 位置を固定したWorld Spaceの単発Burst。Playerに追従させないためAttachせず、Pool返却後は参照を残さない。
	UNiagaraComponent* Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), DustSystem,
		Location + Settings.LocationOffset, FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
	if (!Dust)
		return;

	// 発生直後のBurstに効くよう、Activateの前にUser Parameterを入れる。
	Dust->SetVariableInt(TEXT("User.SpawnCount"), Settings.SpawnCount);
	Dust->SetVariableFloat(TEXT("User.SizeScale"), Settings.SizeScale);
	Dust->SetVariableFloat(TEXT("User.Lifetime"), Settings.Lifetime);
	Dust->SetVariableFloat(TEXT("User.OutwardSpeed"), Settings.OutwardSpeed);
	Dust->SetVariableFloat(TEXT("User.VerticalSpeed"), Settings.VerticalSpeed);
	Dust->SetVariableFloat(TEXT("User.SpawnRadius"), Settings.SpawnRadius);
	Dust->SetVariableFloat(TEXT("User.Spread"), Settings.Spread);
	Dust->SetVariableLinearColor(TEXT("User.DustColor"), Settings.DustColor);
	Dust->SetVariableVec3(TEXT("User.SurfaceNormal"), SurfaceNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
	Dust->Activate(true);
}

int32 UPlayerJumpDustComponent::GetDustSpawnCount(EPlayerJumpDustKind Kind) const
{
	switch (Kind)
	{
	case EPlayerJumpDustKind::GroundJump: return GroundJumpDustCount;
	case EPlayerJumpDustKind::AirJump: return AirJumpDustCount;
	case EPlayerJumpDustKind::Landing: return LandingDustCount;
	}
	return 0;
}
