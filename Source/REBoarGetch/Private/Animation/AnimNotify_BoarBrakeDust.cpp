#include "Animation/AnimNotify_BoarBrakeDust.h"

#include "Boar/BoarBase.h"
#include "Core/BoarGameMode.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace
{
	/**
	 * Mesh・足ごとの最後の発生時刻（連続生成の抑制用）。弱参照なので破棄されたMeshは自然に無効になる。
	 * 左右の前脚のNotifyは約0.025秒差のため、低fpsでは同じフレームに両方が発火する。Meshだけをキーにすると片足が消えるので足も含める。
	 */
	TMap<TTuple<TWeakObjectPtr<const USkeletalMeshComponent>, FName>, double> GLastDustTime;

	/** 地面を探すTraceの開始位置を足のBoneより少し上（cm）にして、Boneが地面へ少しめり込んでいても当たるようにする。 */
	constexpr float GroundTraceStartOffset = 10.0f;

	/** 記録がこの件数を超えたら、破棄されたMeshの記録を掃除する。 */
	constexpr int32 DustTimeCleanupThreshold = 64;

	/** 土煙を広げる方向（World、地面の接平面上の単位ベクトル）を渡すNiagara User Parameter。 */
	const FName BrakeDirectionParameter(TEXT("User.BrakeDirection"));
	/** 地面の法線（World、単位ベクトル）を渡すNiagara User Parameter。 */
	const FName SurfaceNormalParameter(TEXT("User.SurfaceNormal"));
	/** 土煙全体の強さ（大きさと広がる距離の倍率）を渡すNiagara User Parameter。 */
	const FName StrengthParameter(TEXT("User.Strength"));
}

UAnimNotify_BoarBrakeDust::UAnimNotify_BoarBrakeDust()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(176, 128, 82);
#endif
}

FString UAnimNotify_BoarBrakeDust::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("BrakeDust %s"), *FootBone.ToString());
}

FVector UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(const FVector& Velocity, const FVector& FallbackForward,
	const FVector& GroundNormal, float MinSpeed)
{
	const FVector Normal = GroundNormal.GetSafeNormal(UE_KINDA_SMALL_NUMBER, FVector::UpVector);

	// 速度は水平成分で判定する（坂の上り下りや落下の縦成分で「動いている」とみなさない）。
	if (Velocity.SizeSquared2D() >= FMath::Square(MinSpeed))
	{
		const FVector FromVelocity = FVector::VectorPlaneProject(Velocity, Normal).GetSafeNormal();
		if (!FromVelocity.IsNearlyZero())
			return FromVelocity;
	}

	const FVector FromForward = FVector::VectorPlaneProject(FallbackForward, Normal).GetSafeNormal();
	if (!FromForward.IsNearlyZero())
		return FromForward;

	// 地面が壁のように立っていて正面が法線と平行な場合でも、Niagaraへゼロベクトルを渡さない。
	FVector Tangent, Bitangent;
	Normal.FindBestAxisVectors(Tangent, Bitangent);
	return Tangent;
}

void UAnimNotify_BoarBrakeDust::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (MeshComp == nullptr || DustSystem == nullptr)
		return;

	UWorld* World = MeshComp->GetWorld();
	if (World == nullptr)
		return;

	// ゲーム中は捕獲済み・ステージ進行外（Capture演出・クリア・GameOver・中断）では出さない。エディタのプレビューでは常に出す。
	AActor* Owner = MeshComp->GetOwner();

	if (World->IsGameWorld())
	{
		if (const ABoarBase* Boar = Cast<ABoarBase>(Owner); Boar != nullptr && Boar->IsCaptured())
			return;
		if (!ABoarGameMode::IsStageProgressAllowed(World))
			return;
	}

	const TTuple<TWeakObjectPtr<const USkeletalMeshComponent>, FName> DustKey(MeshComp, FootBone);
	const double Now = World->GetTimeSeconds();
	if (const double* Last = GLastDustTime.Find(DustKey); Last != nullptr && Now - *Last >= 0.0 && Now - *Last < MinInterval)
		return;

	// 足のBoneの真下に地面があるときだけ、その地面の位置から出す（空中では出さない）。
	const FVector Foot = MeshComp->DoesSocketExist(FootBone) ? MeshComp->GetSocketLocation(FootBone) : MeshComp->GetComponentLocation();
	FVector SpawnLocation = Foot;
	FVector GroundNormal = FVector::UpVector;

	if (World->IsGameWorld())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BoarBrakeDust), false, Owner);
		FHitResult Hit;

		if (!World->LineTraceSingleByChannel(Hit, Foot + FVector(0.0f, 0.0f, GroundTraceStartOffset), Foot - FVector(0.0f, 0.0f, MaxGroundDistance),
			ECC_Visibility, Params))
			return;

		SpawnLocation = Hit.ImpactPoint;
		GroundNormal = Hit.ImpactNormal;
	}

	// 方向は「減速直前の移動方向」を使う。このNotifyは切り返しの減速（Decelerate）中に置かれており、その間は
	// 新しい逃走先が経路へ反映されず（BoarEscapeTask）、向きの追従も止めている（HoldOrientRotation）ため、
	// 速度と正面のどちらも旋回前の向きを保っている。旋回はHold段階で始まるので、旋回後の向きを拾うことはない。
	// Gameplay側に方向を別途保持させないよう、ここではOwnerの現在値だけから求める。
	const FVector Forward = Owner ? Owner->GetActorForwardVector() : MeshComp->GetForwardVector();
	const FVector Velocity = Owner ? Owner->GetVelocity() : FVector::ZeroVector;
	const FVector BrakeDirection = ResolveBrakeDirection(Velocity, Forward, GroundNormal, MinDirectionSpeed);
	const FRotator Facing = FRotationMatrix::MakeFromXZ(BrakeDirection, GroundNormal).Rotator();

	SpawnLocation += Facing.RotateVector(LocationOffset);

	// 地面に残すためアタッチせずWorldへ置く（旋回・再加速するイノシシに煙が付いていかない）。
	// 粒子の位置・速度はNiagara側がUser Parameterから求めるため、Componentの拡大率は使わずStrengthで渡す。
	UNiagaraComponent* Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, DustSystem, SpawnLocation, Facing,
		FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
	if (Dust == nullptr)
		return;

	// 発生直後のBurstに効くよう、Activateの前にUser Parameterを設定する。
	Dust->SetVariableVec3(BrakeDirectionParameter, BrakeDirection);
	Dust->SetVariableVec3(SurfaceNormalParameter, GroundNormal.GetSafeNormal(UE_KINDA_SMALL_NUMBER, FVector::UpVector));
	Dust->SetVariableFloat(StrengthParameter, Scale);
	if (bOverrideParameters)
	{
		Dust->SetVariableInt(TEXT("User.SpawnCount"), SpawnCount);
		Dust->SetVariableFloat(TEXT("User.SizeScale"), SizeScale);
		Dust->SetVariableFloat(TEXT("User.Lifetime"), Lifetime);
		Dust->SetVariableLinearColor(TEXT("User.DustColor"), DustColor);
	}

	Dust->Activate(true);
	GLastDustTime.Add(DustKey, Now);

	// 破棄されたMeshの記録を時々掃除する。
	if (GLastDustTime.Num() > DustTimeCleanupThreshold)
	{
		for (auto It = GLastDustTime.CreateIterator(); It; ++It)
			if (!It.Key().Get<0>().IsValid())
				It.RemoveCurrent();
	}
}
