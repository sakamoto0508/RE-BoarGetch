#include "Presentation/PlayerMaterialization.h"

#include "Player/BoarPlayerCharacter.h"
#include "Presentation/PlayerTransferProfile.h"
#include "Presentation/StageIntroductionTimeline.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"

namespace BoarPlayerMaterialization
{
	/** CapsuleのサイズがとれないときのHalf Height・半径（cm）。 */
	constexpr float DefaultCapsuleHalfHeight = 90.f;
	constexpr float DefaultCapsuleRadius = 35.f;

	/** Meshが無いときに形成・発光の範囲として使う高さ（cm）。 */
	constexpr float FallbackFormHeight = 180.f;
}

void FBoarPlayerMaterialization::HidePlayer(ABoarPlayerCharacter* InPlayer, const UBoarPlayerTransferProfile* InProfile)
{
	// 再生の途中から呼び直されても、前回隠したMeshを戻してから集め直す（表示が戻らないMeshを作らない）。
	RestoreVisuals();
	DestroyVFX();
	bTransferStarted = bFormStarted = bSolidifyStarted = false;
	AfterglowStart = 0.f;

	Profile = InProfile;
	Player = InPlayer;
	FormMinZ = 0.f;
	FormHeight = BoarPlayerMaterialization::FallbackFormHeight;
	if (!InPlayer)
		return;

	// 網などの装備はMesh Socketへ子Actorとしてアタッチされている。孫Actorまで辿り、本体と装備を同じ順序で隠す・戻す。
	TArray<AActor*> Actors = {InPlayer};
	for (int32 I = 0; I < Actors.Num(); ++I)
	{
		TArray<AActor*> Attached;
		Actors[I]->GetAttachedActors(Attached, false);
		for (AActor* A : Attached)
			Actors.AddUnique(A);
	}

	FBox Bounds(ForceInit);
	for (AActor* A : Actors)
	{
		TArray<UMeshComponent*> Found;
		A->GetComponents<UMeshComponent>(Found);

		for (UMeshComponent* Mesh : Found)
		{
			// 既に非表示のMesh（未装備のガジェット等）は対象外にし、復元で勝手に表示しない。
			const bool bSupportedMesh = Cast<USkeletalMeshComponent>(Mesh) || Cast<UStaticMeshComponent>(Mesh);
			if (!Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame || !bSupportedMesh)
				continue;

			FBoarMaterializingMesh& Entry = Meshes.AddDefaulted_GetRef();
			Entry.Source = Mesh;
			Entry.OriginalOverlay = Mesh->GetOverlayMaterial();
			Bounds += Mesh->Bounds.GetBox();
			Mesh->SetVisibility(false, false);
		}
	}

	// 形成は足元から頭（網の先端）までを0→1にする。
	if (Bounds.IsValid)
	{
		FormMinZ = Bounds.Min.Z;
		FormHeight = FMath::Max(1.f, Bounds.Max.Z - Bounds.Min.Z);
	}
	else if (const UCapsuleComponent* Capsule = InPlayer->GetCapsuleComponent())
	{
		FormMinZ = InPlayer->GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
	}
}

void FBoarPlayerMaterialization::BeginTransfer(UObject* Owner, const FVector& Foot, float Duration)
{
	using namespace BoarPlayerMaterialization;

	if (bTransferStarted)
		return;

	bTransferStarted = true;
	if (!Profile || !Profile->TransferVFX || !Owner)
		return;

	const ABoarPlayerCharacter* P = Player.Get();
	const UCapsuleComponent* Capsule = P ? P->GetCapsuleComponent() : nullptr;
	const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : DefaultCapsuleRadius;
	const float Height = FMath::Max(FormHeight, 2.f * (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : DefaultCapsuleHalfHeight));
	// 設定が下限未満・順序逆転でも、MeshとNiagaraが同じ輪郭形成・実体化の時刻（秒）を使うようにする。
	const FStageIntroductionTransferTiming Timing = FStageIntroductionTimeline::ResolveTransferTiming(Profile->Timing);
	const float ClampedDuration = FMath::Max(0.f, Duration);
	const float FlashTime = ClampedDuration * Timing.SolidifyStart;
	const float ScanDuration = ClampedDuration - FlashTime;
	const float TailDuration = ScanDuration + Profile->VFXTailDuration;

	// 展開（データの塊→横へ広がる→縦に戻る）は実体化の時刻に終える。収まらなければ速めて、転送の開始から始める。
	const float ExpandDuration = Profile->Arrival.GetDuration();
	TransferDuration = ClampedDuration;
	ExpandStart = FMath::Max(0.f, FlashTime - ExpandDuration);
	ExpandSpeed = (ExpandDuration > FlashTime && FlashTime > KINDA_SMALL_NUMBER) ? ExpandDuration / FlashTime : 1.f;
	ExpandPivot = FVector(Foot.X, Foot.Y, FormMinZ + FormHeight * Profile->Arrival.Shape.PivotHeight);
	// 収束の光は展開の開始まで流れ込み、光柱もそこで引く（データが届く所を見せる）。
	const float FormTime = ExpandStart;
	SpawnExpandVFX(Owner, Radius, Height);

	// 終了は所有者がDestroyVFXで決めるため、自動破棄・Poolは使わない（中断時に確実に消せるように）。
	VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Owner, Profile->TransferVFX, Foot + FVector(0, 0, Profile->VFXLift),
		FRotator::ZeroRotator, FVector::OneVector, false, false, ENCPoolMethod::None, true);
	if (!VFX)
		return;

	// 最初のBurstから設定を使えるよう、Activateより先にNiagaraへ値を渡す。
	VFX->SetVariableLinearColor(BoarPlayerTransferParam::Color, Profile->Color);
	VFX->SetVariableLinearColor(BoarPlayerTransferParam::CoreColor, Profile->CoreColor);
	VFX->SetVariableFloat(BoarPlayerTransferParam::Radius, Radius * Profile->VFXScale);
	VFX->SetVariableFloat(BoarPlayerTransferParam::Height, Height * Profile->VFXScale);
	VFX->SetVariableFloat(BoarPlayerTransferParam::FormTime, FormTime);
	VFX->SetVariableFloat(BoarPlayerTransferParam::FlashTime, FlashTime);
	VFX->SetVariableFloat(BoarPlayerTransferParam::ScanTime, FlashTime);
	VFX->SetVariableFloat(BoarPlayerTransferParam::ScanDuration, ScanDuration);
	VFX->SetVariableFloat(BoarPlayerTransferParam::TailDuration, TailDuration);
	VFX->Activate(true);
}

bool FBoarPlayerMaterialization::Update(UObject* Owner, float Alpha)
{
	if (!Profile)
		return false;

	const FStageIntroductionTransferSample Sample = FStageIntroductionTimeline::SampleTransfer(Profile->Timing, Alpha);

	// データの塊が届いたら、グリッドの輪郭を塊の大きさから広げて元の大きさへ戻す。
	const float ExpandAge = (FMath::Clamp(Alpha, 0.f, 1.f) * TransferDuration - ExpandStart) * ExpandSpeed;
	if (ExpandAge >= 0.f && !bFormStarted && !bSolidifyStarted)
		BeginForm(Owner);

	if (bFormStarted && !bSolidifyStarted)
	{
		const FBoarPlayerTransferArrival& A = Profile->Arrival;
		ExpandRig.SetScale(FBoarDataSquashCurves::Expand(A.Shape, A.Decompress, A.Unsquash, ExpandAge));
		if (HologramMID)
		{
			const float Remaining = 1.f - ExpandAge / FMath::Max(KINDA_SMALL_NUMBER, A.GetDuration());
			HologramMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, FBoarDataSquashCurves::Glow(A.Shape, Remaining));
		}
	}

	bool bSolidifiedNow = false;
	if (Sample.SolidifyAlpha > 0.f && !bSolidifyStarted)
	{
		BeginSolidify(Owner);
		bSolidifiedNow = true;
	}

	// 頭から足元へスキャンが下り、通った所から実体化する。スキャンの間は通った所を強く光らせたままにする。
	if (GlowMID)
	{
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, Sample.SolidifyAlpha);
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);
		AfterglowStart = 1.f;
	}

	return bSolidifiedNow;
}

void FBoarPlayerMaterialization::UpdateAfterglow(float Alpha)
{
	if (!GlowMID)
		return;

	// 実体化を終えたMeshに残る発光を、残留区間の前半で大きく引き、終わりで0にする（二乗）。
	const float Remaining = 1.f - FMath::Clamp(Alpha, 0.f, 1.f);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, 1.f);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, AfterglowStart * Remaining * Remaining);
}

void FBoarPlayerMaterialization::BeginForm(UObject* Owner)
{
	using namespace BoarPlayerMaterialization;

	bFormStarted = true;
	if (!Profile || !Profile->HologramMaterial || !Owner)
		return;

	HologramMID = UMaterialInstanceDynamic::Create(Profile->HologramMaterial, Owner);
	HologramMID->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, Profile->Color);
	HologramMID->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, FormMinZ);
	HologramMID->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, FormHeight);
	// 展開の間は全身がグリッドの輪郭（セルは全て点いた状態）で、明るさだけ塊から戻るにつれて落とす。
	HologramMID->SetScalarParameterValue(BoarPlayerTransferParam::DissolveProgress, 1.f);
	HologramMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, Profile->Arrival.Shape.CompressedGlow);

	for (FBoarMaterializingMesh& M : Meshes)
	{
		UMeshComponent* Source = Cast<UMeshComponent>(M.Source.Get());
		if (!Source)
			continue;

		// 元Mesh・元Materialは変えず、同じ姿勢の一時的な代理MeshへホログラムMaterialを掛ける。
		UMeshComponent* Proxy = nullptr;
		if (auto* Skel = Cast<USkeletalMeshComponent>(Source); Skel && Skel->GetSkeletalMeshAsset())
		{
			auto* P = NewObject<USkeletalMeshComponent>(Source->GetOwner(), NAME_None, RF_Transient);
			P->SetSkeletalMeshAsset(Skel->GetSkeletalMeshAsset());
			P->SetLeaderPoseComponent(Skel);
			Proxy = P;
		}
		else if (auto* Static = Cast<UStaticMeshComponent>(Source); Static && Static->GetStaticMesh())
		{
			auto* P = NewObject<UStaticMeshComponent>(Source->GetOwner(), NAME_None, RF_Transient);
			P->SetStaticMesh(Static->GetStaticMesh());
			Proxy = P;
		}

		if (!Proxy)
			continue;

		Proxy->SetMobility(EComponentMobility::Movable);
		Proxy->SetupAttachment(Source->GetAttachParent(), Source->GetAttachSocketName());
		Proxy->SetRelativeTransform(Source->GetRelativeTransform());
		Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Proxy->SetGenerateOverlapEvents(false);
		Proxy->SetCanEverAffectNavigation(false);
		Proxy->SetCastShadow(false);

		for (int32 Slot = 0; Slot < FMath::Max(1, Source->GetNumMaterials()); ++Slot)
			Proxy->SetMaterial(Slot, HologramMID);

		Proxy->RegisterComponent();
		if (!Source->GetAttachParent())
			Proxy->SetWorldTransform(Source->GetComponentTransform());

		M.HologramProxy = Proxy;
	}

	// 代理Meshをまとめて広げるため、広がる中心の親へ付け替え、データの塊の大きさから始める。
	TArray<UMeshComponent*> Proxies;
	for (const FBoarMaterializingMesh& M : Meshes)
	{
		if (IsValid(M.HologramProxy))
			Proxies.Add(M.HologramProxy);
	}
	ExpandRig.Attach(Proxies, ExpandPivot);
	ExpandRig.SetScale(FVector(Profile->Arrival.Shape.CompressedSize));
}

void FBoarPlayerMaterialization::SpawnExpandVFX(UObject* Owner, float Radius, float Height)
{
	const FBoarPlayerTransferArrival& A = Profile->Arrival;
	if (!A.ExpandVFX || !Owner)
		return;

	ExpandVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(Owner, A.ExpandVFX, ExpandPivot, FRotator::ZeroRotator, FVector::OneVector,
		false, false, ENCPoolMethod::None, true);
	if (!ExpandVFX)
		return;

	ExpandVFX->SetVariableLinearColor(BoarPlayerTransferParam::Color, Profile->Color);
	ExpandVFX->SetVariableLinearColor(BoarPlayerTransferParam::CoreColor, Profile->CoreColor);
	ExpandVFX->SetVariableFloat(BoarPlayerTransferParam::Radius, Radius * Profile->VFXScale);
	ExpandVFX->SetVariableFloat(BoarPlayerTransferParam::Height, Height * Profile->VFXScale);
	ExpandVFX->SetVariableFloat(BoarPlayerTransferParam::ArriveTime, ExpandStart);
	ExpandVFX->SetVariableFloat(BoarPlayerTransferParam::ExpandDuration, A.GetDuration() / ExpandSpeed);
	ExpandVFX->SetVariableFloat(BoarPlayerTransferParam::TailDuration, Profile->VFXTailDuration);
	ExpandVFX->Activate(true);
}

void FBoarPlayerMaterialization::BeginSolidify(UObject* Owner)
{
	using namespace BoarPlayerMaterialization;

	bSolidifyStarted = true;

	// 元のMeshを表示し、スキャン線より下はグリッドの輪郭、通った所は白に近い発光で覆う（Overlay）。
	if (Profile && Profile->GlowMaterial && Owner)
	{
		GlowMID = UMaterialInstanceDynamic::Create(Profile->GlowMaterial, Owner);
		GlowMID->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, Profile->CoreColor);
		GlowMID->SetVectorParameterValue(BoarPlayerTransferParam::GridColor, Profile->Color);
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, FormMinZ);
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, FormHeight);
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, 0.f);
		GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);
	}

	for (FBoarMaterializingMesh& M : Meshes)
	{
		if (IsValid(M.HologramProxy))
			M.HologramProxy->DestroyComponent();
		M.HologramProxy = nullptr;

		if (auto* Mesh = Cast<UMeshComponent>(M.Source.Get()))
		{
			Mesh->SetVisibility(true, false);
			if (GlowMID)
				Mesh->SetOverlayMaterial(GlowMID);
		}
	}

	HologramMID = nullptr;
	ExpandRig.Release();
}

void FBoarPlayerMaterialization::RestoreVisuals()
{
	for (FBoarMaterializingMesh& M : Meshes)
	{
		if (IsValid(M.HologramProxy))
			M.HologramProxy->DestroyComponent();

		// 隠したのは演出前に表示されていたMeshだけなので、表示へ戻す。
		if (auto* Mesh = Cast<UMeshComponent>(M.Source.Get()))
		{
			Mesh->SetOverlayMaterial(M.OriginalOverlay);
			Mesh->SetVisibility(true, false);
		}
	}

	Meshes.Reset();
	ExpandRig.Release();
	HologramMID = nullptr;
	GlowMID = nullptr;
	AfterglowStart = 0.f;
}

void FBoarPlayerMaterialization::DestroyVFX()
{
	if (IsValid(VFX))
		VFX->DestroyComponent();

	VFX = nullptr;

	if (IsValid(ExpandVFX))
		ExpandVFX->DestroyComponent();

	ExpandVFX = nullptr;
}
