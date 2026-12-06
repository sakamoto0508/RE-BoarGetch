#include "Component/SpecialCoinPresentationComponent.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Stage/SpecialCoin.h"
#include "TimerManager.h"

namespace SpecialCoinPresentation
{
	/** 縮小し切ったときのScaleの下限。0のTransformは向きが求まらず警告の元になるため、見えない大きさで止める。 */
	constexpr float MinVisibleScale = 0.001f;

	/** 発光の強さがこれ以上変わったときだけ子のMeshへ渡す（毎フレームのRender State更新を避ける）。 */
	constexpr float GlowUpdateThreshold = 0.01f;

	/** 星の色を受け取るNiagaraのUser Parameter名（NS_CaptureImpactから複製したSystemと共通）。 */
	const FName ColorParameter(TEXT("User.Color"));
}

USpecialCoinPresentationComponent::USpecialCoinPresentationComponent()
{
	// 待機・取得演出のある間だけTickする。保存済みで出現しないコインはTickを始めない。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetCanEverAffectNavigation(false);
}

void USpecialCoinPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseRelativeTransform = GetRelativeTransform();

	// 同じ周期のコインが揃って動かないよう、初期の位相をばらす（見た目だけの乱数）。
	IdleState.SpinDegrees = FMath::FRandRange(0.f, 360.f);
	IdleState.BobPhase = FMath::FRand();

	ASpecialCoin* Coin = Cast<ASpecialCoin>(GetOwner());
	OwnerCoin = Coin;
	if (Coin == nullptr || Coin->IsCollected())
	{
		// 保存済みのコインはASpecialCoin::BeginPlayで非表示になっている。演出を始めない。
		return;
	}

	CollectRequestedHandle = Coin->OnCollectPresentationRequested().AddUObject(
		this, &USpecialCoinPresentationComponent::HandleCollectRequested);
	ApplyPose(0.f, 1.f, 0.f);
	SetComponentTickEnabled(true);
	ScheduleTwinkle();
}

void USpecialCoinPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroy・Retry・Level遷移でTimer・購読を残さない。所有コインが先にEndPlayしていても弱参照で安全に外す。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TwinkleTimer);
	}
	if (ASpecialCoin* Coin = OwnerCoin.Get())
	{
		Coin->OnCollectPresentationRequested().Remove(CollectRequestedHandle);
	}
	CollectRequestedHandle.Reset();
	OwnerCoin.Reset();
	Super::EndPlay(EndPlayReason);
}

void USpecialCoinPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                      FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bCollectFinished)
	{
		SetComponentTickEnabled(false);
		return;
	}

	if (!bPlayingCollect)
	{
		IdleState = FSpecialCoinMotion::Advance(IdleState, DeltaTime, IdleMotion);
		ApplyPose(FSpecialCoinMotion::GetBobOffset(IdleState, IdleMotion), 1.f, 0.f);
		return;
	}

	CollectElapsed += DeltaTime;
	IdleState = FSpecialCoinMotion::Advance(IdleState, DeltaTime, IdleMotion, CollectTimeline.SpinSpeedMultiplier);
	const FSpecialCoinCollectPose Pose = FSpecialCoinMotion::EvaluateCollect(CollectElapsed, CollectTimeline);

	// 星は拡大の頂点で1回だけ。Duration直前にPauseされても、再開後の最初のTickで取りこぼさない。
	if (!bCollectBurstSpawned && CollectElapsed >= CollectTimeline.PopEndTime)
	{
		bCollectBurstSpawned = true;
		if (CollectEffect)
		{
			if (UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				this, CollectEffect, GetComponentLocation(), FRotator::ZeroRotator, FVector::OneVector, true, true,
				ENCPoolMethod::AutoRelease))
			{
				Burst->SetVariableLinearColor(SpecialCoinPresentation::ColorParameter, CollectStarColor);
			}
		}
	}

	if (Pose.bFinished)
	{
		FinishCollect();
		return;
	}
	ApplyPose(CollectStartBob + Pose.Rise, Pose.Scale, Pose.Glow);
}

void USpecialCoinPresentationComponent::HandleCollectRequested()
{
	if (bPlayingCollect || bCollectFinished)
		return;

	bPlayingCollect = true;
	CollectElapsed = 0.f;
	CollectStartBob = FSpecialCoinMotion::GetBobOffset(IdleState, IdleMotion);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TwinkleTimer);
	}

	// SEは取得成立の瞬間に1回だけ。音量・Pause時の扱いはAudio Managerの方針に任せる。
	if (CollectSound)
	{
		const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
		{
			Audio->PlaySoundEffectAtLocation(this, CollectSound, GetComponentLocation());
		}
	}

	// Tickが動かない状況（Componentの登録解除中など）では演出を進められないため、見た目を残さないよう即座に終える。
	if (!IsRegistered() || !PrimaryComponentTick.IsTickFunctionRegistered())
	{
		FinishCollect();
		return;
	}
	SetComponentTickEnabled(true);
}

void USpecialCoinPresentationComponent::ApplyPose(float Rise, float Scale, float Glow)
{
	const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(IdleState.SpinDegrees));
	FTransform Pose = BaseRelativeTransform;
	Pose.SetRotation(Spin * BaseRelativeTransform.GetRotation());
	Pose.AddToTranslation(FVector(0.f, 0.f, Rise));
	Pose.SetScale3D(BaseRelativeTransform.GetScale3D() * FMath::Max(Scale, SpecialCoinPresentation::MinVisibleScale));
	SetRelativeTransform(Pose);
	ApplyGlow(Glow);
}

void USpecialCoinPresentationComponent::ApplyGlow(float Glow)
{
	if (FMath::Abs(Glow - AppliedGlow) < SpecialCoinPresentation::GlowUpdateThreshold)
		return;

	AppliedGlow = Glow;
	TArray<USceneComponent*> Children;
	GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children)
	{
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Child))
		{
			Primitive->SetCustomPrimitiveDataFloat(GlowPrimitiveDataIndex, Glow);
		}
	}
}

void USpecialCoinPresentationComponent::ScheduleTwinkle()
{
	UWorld* World = GetWorld();
	if (!TwinkleEffect || bPlayingCollect || bCollectFinished || World == nullptr)
		return;

	const float Delay = FMath::FRandRange(TwinkleIntervalMin, FMath::Max(TwinkleIntervalMin, TwinkleIntervalMax));
	World->GetTimerManager().SetTimer(TwinkleTimer, this, &USpecialCoinPresentationComponent::SpawnTwinkle, Delay, false);
}

void USpecialCoinPresentationComponent::SpawnTwinkle()
{
	if (bPlayingCollect || bCollectFinished || !TwinkleEffect)
		return;

	// コインの面（ローカルYZ平面）の外周上で、表裏どちらかの手前に出す。回転に付いて回るようComponentへAttachする。
	const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
	const float Side = FMath::RandBool() ? 1.f : -1.f;
	const FVector Offset(Side * TwinkleSurfaceOffset, TwinkleRadius * FMath::Cos(Angle), TwinkleRadius * FMath::Sin(Angle));
	if (UNiagaraComponent* Twinkle = UNiagaraFunctionLibrary::SpawnSystemAttached(
		TwinkleEffect, this, NAME_None, Offset, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, true,
		ENCPoolMethod::AutoRelease))
	{
		Twinkle->SetVariableLinearColor(SpecialCoinPresentation::ColorParameter, TwinkleColor);
	}
	ScheduleTwinkle();
}

void USpecialCoinPresentationComponent::FinishCollect()
{
	if (bCollectFinished)
		return;

	bCollectFinished = true;
	bPlayingCollect = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TwinkleTimer);
	}
	if (AActor* Owner = GetOwner())
	{
		Owner->SetActorHiddenInGame(true);
	}
	SetComponentTickEnabled(false);
}
