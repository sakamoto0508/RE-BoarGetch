#include "Cage/CageVisualComponent.h"
#include "REBoarGetch.h"

#include "Cage/Cage.h"
#include "UI/CageHealthWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Presentation/BoarImpactShockwave.h"
#include "UObject/ConstructorHelpers.h"
#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraSubsystem.h"
#include "Effects/ACFCameraEffect.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "GameFramework/PlayerController.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"

DEFINE_LOG_CATEGORY_STATIC(LogCageVisual, Log, All);

namespace CageVisual
{
	/** 状態演出VFXのScaleの下限（0除算を避ける）。 */
	constexpr float MinStateVFXScale = .01f;

	/** 見た目の更新間隔（秒）。HP表示なので毎フレームである必要はない。 */
	constexpr float TickInterval = .05f;

	/** 残像がHPに追いついたとみなす差。 */
	constexpr float TrailEpsilon = .001f;

	/** 全部消すMeshの切断高さを、Meshの下端からさらに下げる量（cm）。下端の面が切断面と重なって残らないようにする。 */
	constexpr float BelowMeshMargin = 1.f;

	/** 柵が全部見えるときの切断高さを、Meshの上端からさらに上げる量（cm）。上端の面が欠けないようにする。 */
	constexpr float AboveMeshMargin = 1.f;

	/** 状態表示MaterialのParameter名（M_CageFrameState）。 */
	namespace Param
	{
		const FName Tint(TEXT("Tint"));
		const FName IsLamp(TEXT("IsLamp"));
		const FName IsWarningLamp(TEXT("IsWarningLamp"));
		const FName LampTint(TEXT("LampTint"));
		const FName LampIntensity(TEXT("LampIntensity"));
		const FName BaseZ(TEXT("BaseZ"));
		const FName CutHeight(TEXT("CutHeight"));
		const FName HologramHeight(TEXT("HologramHeight"));
		const FName HologramOpacity(TEXT("HologramOpacity"));
		const FName ShortCircuit(TEXT("ShortCircuit"));
		const FName Disabled(TEXT("Disabled"));
		const FName Warning(TEXT("Warning"));
		const FName Reboot(TEXT("Reboot"));
		const FName CutEdge(TEXT("CutEdge"));
	}

	/** 演出量が前回と同じか（同じならMaterialへ設定し直さない）。 */
	bool SameFrame(const FCageStatePresentationFrame& A, const FCageStatePresentationFrame& B)
	{
		return A.ShortCircuit == B.ShortCircuit && A.FrameRemain == B.FrameRemain && A.CutEdge == B.CutEdge &&
			A.Disabled == B.Disabled && A.Warning == B.Warning && A.Reboot == B.Reboot && A.Hologram == B.Hologram &&
			A.bReconstructing == B.bReconstructing;
	}
}

UCageVisualComponent::UCageVisualComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = CageVisual::TickInterval;

	// 見た目専用のMesh。Collision・Navigation・Overlapには一切関与させない。
	CageMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CageMesh"));
	CageMeshComponent->SetupAttachment(this);
	CageMeshComponent->bUseDefaultCollision = false;
	CageMeshComponent->SetCollisionProfileName(TEXT("NoCollision"));
	CageMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CageMeshComponent->SetCanEverAffectNavigation(false);
	CageMeshComponent->SetGenerateOverlapEvents(false);

	// 頭上のHPゲージ。必要なときだけ手動で再描画する。
	Gauge = CreateDefaultSubobject<UWidgetComponent>(TEXT("CageHPGauge"));
	Gauge->SetupAttachment(this);
	Gauge->SetWidgetSpace(EWidgetSpace::World);
	Gauge->SetDrawSize(GaugeDrawSize);
	Gauge->SetPivot(FVector2D(.5, .5));
	Gauge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gauge->SetCanEverAffectNavigation(false);
	Gauge->SetGenerateOverlapEvents(false);
	Gauge->SetTwoSided(true);
	Gauge->SetManuallyRedraw(true);
	Gauge->SetTickWhenOffscreen(false);

	// 既定のVFX。BP_CageのCagePresentation（Details）で差し替え・解除できる。命中はプレイヤー被弾と同じ衝撃波を共有する。
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> HitFinder(TEXT("/Game/REBoarGetch/Art/VFX/Player/NS_PlayerHitImpact"));
	HitVFX = HitFinder.Object;
	static ConstructorHelpers::FObjectFinder<UACFCameraEffectPreset> CameraFinder(TEXT("/Game/DataAssets/Camera/DA_PlayerHitCameraEffect"));
	BreakCameraEffect = CameraFinder.Object;

	// 破壊・復旧の状態演出の既定Asset（SourceArt/CageState/Scripts/ue_setup_cage_state.pyで生成）。
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FrameStateFinder(TEXT("/Game/Art/Materials/Cage/MI_CageFrameState"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ShortCircuitFinder(TEXT("/Game/REBoarGetch/Art/VFX/Cage/NS_CageShortCircuit"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ReconstructFinder(TEXT("/Game/REBoarGetch/Art/VFX/Cage/NS_CageReconstruct"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> RingFinder(TEXT("/Game/REBoarGetch/Art/VFX/Cage/NS_CageRestoreRing"));
	FrameStateMaterial = FrameStateFinder.Object;
	ShortCircuitVFX = ShortCircuitFinder.Object;
	ReconstructVFX = ReconstructFinder.Object;
	RestoreRingVFX = RingFinder.Object;

	SourceColorParameterNames = {TEXT("Tint"), TEXT("DiffuseColor")};
	// SM_Cageの黄色いキャップ（Slot 2）。下段の4隅のキャップが台座に残り、赤い警告灯になる。
	WarningLampMaterialSlots = {2};
}

void UCageVisualComponent::OnRegister()
{
	Super::OnRegister();

	CageMeshComponent->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform);

	if (!CageMeshComponent->IsRegistered())
	{
		CageMeshComponent->RegisterComponent();
	}

	ApplyVisualSource();

	Gauge->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform);

	// 代替Widgetは使わない。未設定ならWidgetを生成せず、BeginPlayでErrorを出す。
	Gauge->SetWidgetClass(GaugeWidgetClass);
	if (GaugeMaterial)
		Gauge->SetMaterial(0, GaugeMaterial);
	Gauge->SetDrawSize(GaugeDrawSize);
	Gauge->SetRelativeLocation(FVector(0, 0, GaugeHeight));
	Gauge->SetRelativeScale3D(FVector(GaugeWorldScale));

	if (!Gauge->IsRegistered())
	{
		Gauge->RegisterComponent();
	}
}

void UCageVisualComponent::BeginPlay()
{
	Super::BeginPlay();

	Cage = Cast<ACage>(GetOwner());
	if (!Cage)
	{
		SetComponentTickEnabled(false);
		return;
	}

	RestRelativeLocation = GetRelativeLocation();

#if WITH_EDITOR
	// エディタでは保存済みのNiagaraのコンパイル結果が古いと、初回の再生時にコンパイル待ちになり、
	// 檻が壊れた瞬間の演出が約1秒遅れる（見逃す）。プレイ開始時に済ませておく（Cook済みのゲームでは不要）。
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		for (UNiagaraSystem* System : {HitVFX.Get(), ShortCircuitVFX.Get(), ReconstructVFX.Get(), RestoreRingVFX.Get()})
		{
			if (System)
				System->WaitForCompilationComplete(false, false);
		}
	}
#endif

	// 代替の見た目は作らない。未設定なら見た目（ランプ含む）だけを無効化し、HP・破壊処理は継続する。
	if (!CageMesh)
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[CageVisual] %s.%s: CageMesh（SM_Cage）が未設定です。檻の見た目とランプを省きます（HP・破壊処理は継続します）。"),
			*GetNameSafe(GetOwner()), *GetName());
	}
	else
	{
		for (int32 Slot : LampMaterialSlots)
		{
			if (Slot >= 0 && Slot < CageMeshComponent->GetNumMaterials())
			{
				Lamps.Add(CageMeshComponent->CreateDynamicMaterialInstance(Slot));
			}
		}
	}

	InitGauge();

	Fraction = FMath::Clamp(Cage->GetHP() / FMath::Max(Cage->GetMaxHP(), 1.f), 0.f, 1.f);
	Trail = Fraction;

	Cage->OnHealthChanged.AddUniqueDynamic(this, &UCageVisualComponent::HealthChanged);
	Cage->OnCageDestroyed.AddUniqueDynamic(this, &UCageVisualComponent::Destroyed);
	Cage->OnRespawned.AddUniqueDynamic(this, &UCageVisualComponent::Respawned);
	bDestroyed = Cage->GetIsCageDestroyed();
}

void UCageVisualComponent::InitGauge()
{
	bGaugeAvailable = false;

	// 欠けているものを1つだけ特定してErrorに出す。
	FString Missing;

	// 基底C++クラスはレイアウトを持たないため、WBP（非Native）の指定を必須にする。
	if (!GaugeWidgetClass || GaugeWidgetClass->HasAnyClassFlags(CLASS_Native))
	{
		Missing = TEXT("GaugeWidgetClass（WBP_CageHealth）");
	}
	else
	{
		Gauge->InitWidget();
		const auto* Widget = Cast<UCageHealthWidget>(Gauge->GetUserWidgetObject());
		if (!Widget)
		{
			Missing = FString::Printf(TEXT("%s のWidgetインスタンス"), *GaugeWidgetClass->GetName());
		}
		else if (!Widget->HasRequiredBindings())
		{
			Missing = FString::Printf(TEXT("%s.HealthBar（ProgressBarのBinding）"), *GaugeWidgetClass->GetName());
		}
	}

	if (!Missing.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[CageVisual] %s.%s: %s がありません。HPゲージを省きます（HP・破壊処理は継続します）。"),
			*GetNameSafe(GetOwner()), *GetName(), *Missing);
		Gauge->SetWidget(nullptr);
		Gauge->SetVisibility(false);
		return;
	}

	bGaugeAvailable = true;
}

// 専用Meshを表示します。未設定なら何も表示しません（BeginPlayでErrorを出します）。
void UCageVisualComponent::ApplyVisualSource()
{
	CageMeshComponent->SetStaticMesh(CageMesh);
	CageMeshComponent->SetRelativeTransform(CageMeshTransform);
	CageMeshComponent->SetVisibility(CageMesh != nullptr);
}

void UCageVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Cage)
	{
		Cage->OnHealthChanged.RemoveDynamic(this, &UCageVisualComponent::HealthChanged);
		Cage->OnCageDestroyed.RemoveDynamic(this, &UCageVisualComponent::Destroyed);
		Cage->OnRespawned.RemoveDynamic(this, &UCageVisualComponent::Respawned);
	}

	// Retry（Level再読込）・Level遷移・Actor破棄で、再構築中のVFXや差し替えたMaterialを残さない。
	StopReconstructVFX();
	RestoreFramePresentation();

	Super::EndPlay(Reason);
}

void UCageVisualComponent::HealthChanged(float Hp, float MaxHp)
{
	const float Next = FMath::Clamp(Hp / FMath::Max(MaxHp, 1.f), 0.f, 1.f);

	// 減ったときだけ被弾フラッシュを出す。
	if (Next < Fraction)
	{
		FlashRemaining = DamageFlashDuration;
	}

	Fraction = Next;

	// 回復したときは残像も即座に追いつかせる。
	if (Fraction > Trail)
	{
		Trail = Fraction;
	}

	bRedraw = true;
}

void UCageVisualComponent::Destroyed()
{
	bDestroyed = true;
	FlashRemaining = 0;
	Gauge->SetVisibility(false);

	// 破壊はACageで確定済み（収容個体の解放・Respawn Timerの開始はこの後ACage側で続く）。
	// ここでは見た目の進行を最初からやり直すだけなので、復旧直後の再破壊でも前回の演出を引き継がない。
	BreakElapsed = 0.f;
	bReconstructStarted = false;
	StopReconstructVFX();
	// 演出の短縮率は復旧待ちの設定値（ACageのRespawnDelay）から決める。Timerはこの通知の後に開始されるため、ここでは残り時間を読まない。
	StateTimeScale = FCageStatePresentationTimeline::ComputeTimeScale(Timings, Cage ? Cage->GetRespawnDelay() : 0.f);

	ApplyFramePresentation();
	PlayShortCircuitVFX();
	UpdateBrokenPresentation(0.f);
	SetComponentTickEnabled(true);
}

void UCageVisualComponent::Respawned()
{
	bDestroyed = false;
	Trail = Fraction;
	FlashRemaining = 0;
	bRedraw = true;

	// Gameplayの復旧成立で必ず通常の見た目へ収束させる（再構築の途中・短縮・省略のどこからでも）。
	StopReconstructVFX();
	RestoreFramePresentation();
	LastStateFrame = FCageStatePresentationFrame();
	PlayRestoreRingVFX();
	RefreshTickInterval(false);
}

void UCageVisualComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(Dt, Type, TickFunction);

	UpdateHitShake(Dt);

	if (!Cage)
		return;

	if (bDestroyed)
	{
		UpdateBrokenPresentation(Dt);
		return;
	}

	auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera)
		return;

	// ゲージは一定距離内でだけ表示し、常にカメラの方を向ける。
	if (bGaugeAvailable)
	{
		const FVector Delta = Camera->GetCameraLocation() - Gauge->GetComponentLocation();
		const bool bGaugeVisible = DisplayDistance <= 0 || Delta.SizeSquared() <= FMath::Square(DisplayDistance);
		Gauge->SetVisibility(bGaugeVisible);

		if (bGaugeVisible)
		{
			Gauge->SetWorldRotation(Delta.Rotation());
		}
	}

	const bool bAnimating = FlashRemaining > 0 || Trail > Fraction + CageVisual::TrailEpsilon || Fraction <= LowThreshold;
	FlashRemaining = FMath::Max(0.f, FlashRemaining - Dt);
	Trail = FMath::FInterpConstantTo(Trail, Fraction, Dt, TrailCatchUpSpeed);

	if (!bRedraw && !bAnimating)
		return;

	// 低HP中は0〜1で点滅させる。
	const bool bLow = Fraction > 0 && Fraction <= LowThreshold;
	const float Pulse = bLow ? .5f + .5f * FMath::Sin(GetWorld()->GetTimeSeconds() * LowHealthPulseSpeed) : 0.f;

	FLinearColor Color = GaugeHighColor;

	if (bLow)
	{
		Color = GaugeLowColor;
	}
	else if (Fraction <= MediumThreshold)
	{
		Color = GaugeMediumColor;
	}

	const float Flash = FlashRemaining / DamageFlashDuration;

	if (bGaugeAvailable)
	{
		if (auto* W = Cast<UCageHealthWidget>(Gauge->GetUserWidgetObject()))
		{
			W->SetPresentation(Fraction, Trail, Color, Flash, Pulse);
		}

		Gauge->RequestRedraw();
	}

	for (UMaterialInstanceDynamic* M : Lamps)
	{
		if (!M)
			continue;

		const FLinearColor BaseTint = bLow ? LampLowTint : LampNormalTint;
		M->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(BaseTint, FLinearColor::White, Flash));
		M->SetScalarParameterValue(TEXT("Intensity"), bLow ? LampLowIntensity + Pulse * LampLowPulseIntensity : LampNormalIntensity);
	}

	bRedraw = false;
}

//-------------------------------------------------
// VFX（演出のみ）
//-------------------------------------------------

FVector UCageVisualComponent::GetCageCenter() const
{
	if (CageMesh && CageMeshComponent && CageMeshComponent->IsRegistered())
		return CageMeshComponent->Bounds.Origin;

	return GetComponentLocation() + FVector(0, 0, 100);
}

void UCageVisualComponent::PlayHitVFX(const FVector& Location, const FVector& Direction)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
		return;
	if (!HitVFX)
	{
		UE_LOG(LogCageVisual, Warning, TEXT("[CageVFX] %s: HitVFXが未設定のため攻撃命中VFXを出しません。"), *GetNameSafe(GetOwner()));
		return;
	}

	// 複数のBoarが同時に当たっても、同じ瞬間に何重にも重ねない。
	const double Now = World->GetTimeSeconds();
	if (Now - LastHitVFXTime < MinHitVFXInterval)
		return;

	// 押し込む向きが分からない（BP・テストからのApplyDamage）ときは、カメラから檻へ向かう向きにする。
	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	FVector PushDirection = Direction.GetSafeNormal2D();
	if (PushDirection.IsNearlyZero() && Camera)
		PushDirection = (Location - Camera->GetCameraLocation()).GetSafeNormal2D();

	// 揺れは連続ヒットの間引きと関係なく、攻撃が通るたびに出す。
	StartHitShake(PushDirection);

	FBoarImpactShockwaveParams Params;
	Params.Scale = HitVFXScale;
	Params.Color = HitVFXColor;
	Params.RingCameraBias = HitVFXRingCameraBias;
	Params.bOverrideSparkColor = true;
	Params.SparkColor = HitVFXSparkColor;
	Params.StreakCount = HitVFXStreakCount;
	Params.ParticleCount = HitVFXParticleCount;
	Params.MaxRadius = HitVFXMaxRadius;
	Params.Lifetime = HitVFXLifetime;

	// 柵の内側に埋もれないよう、命中位置を攻撃側（押し込む向きの逆）へ寄せる。
	// 突進したBoarの体の陰にならないよう背中より上（床からHitVFXMinHeight以上）に上げ、さらにカメラ側へ少し寄せる。
	FVector SpawnLocation = Location - PushDirection * HitVFXSurfaceOffset;
	const float FloorZ = GetOwner() ? GetOwner()->GetActorLocation().Z : GetComponentLocation().Z;
	SpawnLocation.Z = FMath::Max(SpawnLocation.Z, FloorZ + HitVFXMinHeight);
	if (Camera)
		SpawnLocation += (Camera->GetCameraLocation() - SpawnLocation).GetSafeNormal() * HitVFXCameraPull;

	const bool bSpawned = BoarImpactShockwave::Spawn(World, HitVFX, SpawnLocation, PushDirection, Camera, Params) != nullptr;
	UE_LOG(LogCageVisual, Log, TEXT("[CageVFX] %s 攻撃命中VFX %s at %s"), *GetNameSafe(GetOwner()),
		bSpawned ? TEXT("再生") : TEXT("生成失敗"), *SpawnLocation.ToCompactString());
	if (bSpawned)
	{
		LastHitVFXTime = Now;
		++HitVFXSpawnCount;
	}
}

void UCageVisualComponent::StartHitShake(const FVector& WorldDirection)
{
	if (HitShakeAmplitude <= 0.f)
		return;

	// 揺れ始めるときだけ静止位置を覚える（揺れの途中で次が当たっても、ずれた位置を基準にしない）。
	if (ShakeRemaining <= 0.f)
		RestRelativeLocation = GetRelativeLocation();

	const FVector Dir = WorldDirection.IsNearlyZero() ? FVector::ForwardVector : WorldDirection.GetSafeNormal();
	const USceneComponent* Parent = GetAttachParent();
	ShakeLocalDirection = Parent ? Parent->GetComponentTransform().InverseTransformVectorNoScale(Dir) : Dir;
	ShakeRemaining = HitShakeDuration;

	// 普段は0.05秒間隔のTickなので、揺れている間だけ毎フレームTickにする。
	SetComponentTickInterval(0.f);
	SetComponentTickEnabled(true);
}

void UCageVisualComponent::UpdateHitShake(float Dt)
{
	if (ShakeRemaining <= 0.f)
		return;

	ShakeRemaining = FMath::Max(0.f, ShakeRemaining - Dt);
	if (ShakeRemaining <= 0.f || bDestroyed)
	{
		ShakeRemaining = 0.f;
		SetRelativeLocation(RestRelativeLocation);
		RefreshTickInterval(false);
		return;
	}

	// 押し込まれる向きへ一度大きく凹み、減衰しながら数回揺れて戻る。
	const float T = 1.f - ShakeRemaining / HitShakeDuration;
	const float Offset = HitShakeAmplitude * FMath::Square(1.f - T) * FMath::Sin(T * HitShakeOscillations * UE_TWO_PI);
	SetRelativeLocation(RestRelativeLocation + ShakeLocalDirection * Offset);
}

//-------------------------------------------------
// 破壊・機能停止・復旧の状態演出（演出のみ）
//-------------------------------------------------

void UCageVisualComponent::ApplyFramePresentation()
{
	AActor* Owner = GetOwner();
	if (bFramePresentationApplied || !Owner)
		return;

	bFramePresentationApplied = true;
	// 次のApplyStateFrameで必ず全Parameterを書き直させる（FrameRemainは負にならない）。
	LastStateFrame = FCageStatePresentationFrame();
	LastStateFrame.FrameRemain = -1.f;

	// 状態表示Materialが無ければ台座も残せないので、檻のMeshを丸ごと隠す（Collision・収容判定はACage側で別に止まる）。
	if (!FrameStateMaterial)
	{
		UE_LOG(LogCageVisual, Warning, TEXT("[CageState] %s: FrameStateMaterialが未設定のため、破壊中は檻のMeshを非表示にします。"), *GetNameSafe(Owner));
		TArray<UStaticMeshComponent*> Meshes;
		Owner->GetComponents<UStaticMeshComponent>(Meshes);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh && Mesh->GetStaticMesh() && Mesh->IsVisible() && !Mesh->ComponentHasTag(KeepVisibleWhenBrokenTag))
			{
				Mesh->SetVisibility(false);
				FallbackHiddenMeshes.Add(Mesh);
			}
		}
		MeasureFrame();
		return;
	}

	// MIDは最初の破壊で作って使い回す（破壊のたびに作るとGCまで溜まる）。
	if (FrameBindings.IsEmpty())
	{
		TArray<UStaticMeshComponent*> Meshes;
		Owner->GetComponents<UStaticMeshComponent>(Meshes);
		const float RootZ = Owner->GetActorLocation().Z;

		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (!Mesh || !Mesh->GetStaticMesh() || !Mesh->IsVisible() || Mesh->ComponentHasTag(KeepVisibleWhenBrokenTag))
				continue;

			// 台座（DisabledBaseHeight以下）を残すのは専用MeshのSM_Cageだけ。旧格子など他のMeshは機能停止中すべて消す。
			const bool bFrameMesh = Mesh == CageMeshComponent;
			const float RemainHeight = bFrameMesh
				? DisabledBaseHeight
				: static_cast<float>(Mesh->Bounds.GetBox().Min.Z - RootZ) - CageVisual::BelowMeshMargin;

			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				UMaterialInterface* Original = Mesh->GetMaterial(Slot);
				UMaterialInstanceDynamic* State = UMaterialInstanceDynamic::Create(FrameStateMaterial, this);
				if (!State)
					continue;

				const bool bLamp = bFrameMesh && LampMaterialSlots.Contains(Slot);
				const bool bWarningLamp = bFrameMesh && WarningLampMaterialSlots.Contains(Slot);

				// 見た目の色は元Materialから引き継ぎ、ホログラムでも今の檻と同じ配色の形が組み上がるようにする。
				FLinearColor Tint = bLamp ? LampNormalTint : FallbackFrameTint;
				if (!bLamp && Original)
				{
					for (const FName& Name : SourceColorParameterNames)
					{
						FLinearColor Value;
						if (Original->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), Value))
						{
							Tint = Value;
							break;
						}
					}
				}

				State->SetVectorParameterValue(CageVisual::Param::Tint, Tint);
				State->SetScalarParameterValue(CageVisual::Param::IsLamp, bLamp ? 1.f : 0.f);
				State->SetScalarParameterValue(CageVisual::Param::IsWarningLamp, bWarningLamp ? 1.f : 0.f);
				State->SetVectorParameterValue(CageVisual::Param::LampTint, LampNormalTint);
				State->SetScalarParameterValue(CageVisual::Param::LampIntensity, LampNormalIntensity);

				FCageFrameMaterialBinding& Binding = FrameBindings.AddDefaulted_GetRef();
				Binding.Mesh = Mesh;
				Binding.Slot = Slot;
				Binding.State = State;
				Binding.RemainHeight = RemainHeight;
			}
		}
	}

	// 切断高さはActor原点からの高さで渡す。檻がどこに置かれても同じ台座の高さで切れるよう、基準Zは毎回渡し直す。
	const float BaseZ = Owner->GetActorLocation().Z;
	for (FCageFrameMaterialBinding& Binding : FrameBindings)
	{
		if (!Binding.Mesh || !Binding.State)
			continue;

		Binding.Original = Binding.Mesh->GetMaterial(Binding.Slot);
		Binding.State->SetScalarParameterValue(CageVisual::Param::BaseZ, BaseZ);
		Binding.Mesh->SetMaterial(Binding.Slot, Binding.State);
	}

	MeasureFrame();
}

void UCageVisualComponent::RestoreFramePresentation()
{
	if (!bFramePresentationApplied)
		return;

	bFramePresentationApplied = false;

	for (FCageFrameMaterialBinding& Binding : FrameBindings)
	{
		if (Binding.Mesh)
			Binding.Mesh->SetMaterial(Binding.Slot, Binding.Original);
		Binding.Original = nullptr;
	}

	for (UStaticMeshComponent* Mesh : FallbackHiddenMeshes)
	{
		if (Mesh)
			Mesh->SetVisibility(true);
	}
	FallbackHiddenMeshes.Reset();
}

void UCageVisualComponent::UpdateBrokenPresentation(float Dt)
{
	BreakElapsed += Dt;

	// 復旧までの残り時間はACageのRespawn Timerだけを正本にする（独自のCountdownを持たない）。
	// 破壊の通知直後はTimerがまだ無く負の値が返り、再構築側は始まらない。
	const float Remaining = Cage ? Cage->GetRespawnRemainingSeconds() : -1.f;
	const FCageStatePresentationFrame Frame = FCageStatePresentationTimeline::Evaluate(Timings, BreakElapsed, Remaining, StateTimeScale);

	if (Frame.bReconstructing && !bReconstructStarted)
	{
		bReconstructStarted = true;
		PlayReconstructPresentation(Remaining);
	}

	ApplyStateFrame(Frame);

	// 消失と再構築の間だけ毎フレーム更新する。機能停止中の警告灯の点滅はMaterialのTimeで動くので、通常の間隔で足りる。
	// 再構築の開始を取りこぼさないよう、開始の1 Tick手前から毎フレームにする。
	const bool bBreaking = BreakElapsed < FMath::Max(Timings.DissolveEndTime, 0.f) * StateTimeScale;
	const bool bNearRestore = Remaining >= 0.f && Remaining <= FMath::Max(Timings.ReconstructLeadTime, 0.f) * StateTimeScale + CageVisual::TickInterval;
	RefreshTickInterval(bBreaking || bNearRestore);
}

void UCageVisualComponent::ApplyStateFrame(const FCageStatePresentationFrame& Frame)
{
	if (CageVisual::SameFrame(Frame, LastStateFrame))
		return;

	LastStateFrame = Frame;

	for (const FCageFrameMaterialBinding& Binding : FrameBindings)
	{
		if (!Binding.State)
			continue;

		// 実体の上端は「残す高さ」から「檻の最上部」までをFrameRemainで動かす。消失は上から下へ、再構築は下から上へ進む。
		const float CutHeight = FMath::Lerp(Binding.RemainHeight, FrameTopHeight, Frame.FrameRemain);
		// ホログラムは実体の上から最上部までを描く。出ていない間は実体の上端と同じにして、何も描かせない。
		const float HologramHeight = Frame.Hologram > 0.f ? FrameTopHeight : CutHeight;

		UMaterialInstanceDynamic* State = Binding.State;
		State->SetScalarParameterValue(CageVisual::Param::CutHeight, CutHeight);
		State->SetScalarParameterValue(CageVisual::Param::HologramHeight, HologramHeight);
		State->SetScalarParameterValue(CageVisual::Param::HologramOpacity, Frame.Hologram);
		State->SetScalarParameterValue(CageVisual::Param::ShortCircuit, Frame.ShortCircuit);
		State->SetScalarParameterValue(CageVisual::Param::Disabled, Frame.Disabled);
		State->SetScalarParameterValue(CageVisual::Param::Warning, Frame.Warning);
		State->SetScalarParameterValue(CageVisual::Param::Reboot, Frame.Reboot);
		State->SetScalarParameterValue(CageVisual::Param::CutEdge, Frame.CutEdge);
	}
}

void UCageVisualComponent::PlayShortCircuitVFX()
{
	// 復旧待ちが0秒（演出を挟む時間がない）なら、すぐ復旧リングだけを出す。
	if (StateTimeScale <= 0.f)
		return;

	const float Scale = StateTimeScale;
	if (UNiagaraComponent* VFX = SpawnStateVFX(ShortCircuitVFX))
	{
		// Arc・Burst・データ粒子の時刻は破壊側の時間配分と同じ値を渡し、柵の消失と粒子をずらさない。
		VFX->SetVariableFloat(TEXT("User.FlashTime"), FMath::Max(Timings.ElectricRunDuration, 0.f) * Scale);
		VFX->SetVariableFloat(TEXT("User.ArcDuration"), FMath::Max(Timings.BurstEndTime, 0.f) * Scale);
		VFX->SetVariableFloat(TEXT("User.DissolveStart"), FMath::Max(Timings.BurstEndTime, 0.f) * Scale);
		VFX->SetVariableFloat(TEXT("User.DissolveDuration"), FMath::Max(Timings.DissolveEndTime - Timings.BurstEndTime, 0.f) * Scale);
		VFX->Activate(true);
		++BreakVFXSpawnCount;
		UE_LOG(LogCageVisual, Log, TEXT("[CageState] %s 電気ショートVFX 再生 (時間倍率 %.2f / 高さ %.0f / 半幅 %.0f)"),
			*GetNameSafe(GetOwner()), Scale, FrameTopHeight, FrameHalfExtent);
	}
	else if (!ShortCircuitVFX)
	{
		UE_LOG(LogCageVisual, Warning, TEXT("[CageState] %s: ShortCircuitVFXが未設定のため電気ショートVFXを出しません。"), *GetNameSafe(GetOwner()));
	}

	// 破壊の揺れ（演出のみ）。檻から離れているほど弱く、範囲外では出さない。押し出しの向きは檻→カメラ。
	const FVector Root = GetOwner() ? GetOwner()->GetActorLocation() : GetComponentLocation();
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	UACFCameraSubsystem* Cameras = PC && PC->IsLocalController() ? UACFCameraBlueprintLibrary::GetCameraSubsystem(PC) : nullptr;
	if (BreakCameraEffect && Cameras && Cameras->CanPlayCameraEffects() && PC->PlayerCameraManager)
	{
		const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();
		const float Falloff = 1.f - FMath::Clamp(static_cast<float>(FVector::Dist(CameraLocation, Root)) / FMath::Max(BreakCameraEffectRadius, 1.f), 0.f, 1.f);
		if (Falloff > 0.f && BreakCameraEffectScale > 0.f)
		{
			FACFCameraEffectParams Params;
			Params.Scale = BreakCameraEffectScale * Falloff;
			Params.bUseSourceLocation = true;
			Params.SourceLocation = Root;
			Params.Direction = (CameraLocation - Root).GetSafeNormal2D();
			// このComponentが破棄されたらACF側でも止まる。短い単発Effectなので、ハンドルは保持しない。
			Params.Instigator = this;
			Cameras->PlayCameraEffect(BreakCameraEffect, Params);
		}
	}
}

void UCageVisualComponent::PlayReconstructPresentation(float RespawnRemaining)
{
	const float Scale = StateTimeScale;
	if (UNiagaraComponent* VFX = SpawnStateVFX(ReconstructVFX))
	{
		// 粒子は実体化ラインの上昇（ホログラムの出現から組み上がりまで）に合わせる。開始は今のTimer残りから逆算する。
		const float HologramLead = FMath::Clamp(Timings.HologramLeadTime, 0.f, Timings.ReconstructLeadTime) * Scale;
		const float BuildLead = FMath::Clamp(Timings.BuildCompleteLeadTime, 0.f, Timings.HologramLeadTime) * Scale;
		VFX->SetVariableFloat(TEXT("User.Duration"), FMath::Max(HologramLead - BuildLead, 0.f));
		VFX->SetVariableFloat(TEXT("User.Delay"), FMath::Max(RespawnRemaining - HologramLead, 0.f));
		VFX->Activate(true);
		ReconstructVFXComponent = VFX;
	}

	if (ReconstructSound && GetOwner())
	{
		const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		if (auto* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
			Audio->PlayWorldSoundEffect(GetOwner(), ReconstructSound, GetOwner()->GetActorLocation());
	}

	UE_LOG(LogCageVisual, Log, TEXT("[CageState] %s 再構築開始 (復旧まで %.2f秒 / 時間倍率 %.2f)"), *GetNameSafe(GetOwner()), RespawnRemaining, Scale);
}

void UCageVisualComponent::PlayRestoreRingVFX()
{
	if (UNiagaraComponent* VFX = SpawnStateVFX(RestoreRingVFX))
	{
		VFX->SetVariableFloat(TEXT("User.Duration"), FMath::Max(Timings.RestoreRingDuration, 0.f));
		VFX->Activate(true);
		++RestoreVFXSpawnCount;
	}
}

void UCageVisualComponent::StopReconstructVFX()
{
	// 復旧成立・再破壊・EndPlayの時点で、再構築の粒子を1つも残さない。
	if (UNiagaraComponent* VFX = ReconstructVFXComponent.Get())
		VFX->DeactivateImmediate();
	ReconstructVFXComponent.Reset();
}

UNiagaraComponent* UCageVisualComponent::SpawnStateVFX(UNiagaraSystem* System) const
{
	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!System || !Owner || !World || !World->IsGameWorld())
		return nullptr;

	// 檻の足元（Actor原点）に出す。EmitterはWorld Spaceで、渡した檻の大きさから四隅・外周の位置をWorldの軸に沿って決める
	// （檻は正方形に近いので、置かれている90度単位の向きなら柵の位置と一致する）。
	// Poolは使わない。再構築VFXは弱参照で止めるので、Poolへ戻った後に別の檻の再生へ使い回されたComponentを誤って止めないよう、終わったら破棄させる。
	UNiagaraComponent* VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World, System, Owner->GetActorLocation(), FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::None);
	if (!VFX)
		return nullptr;

	// 大きさはUser.Scaleで一括で拡縮されるので、檻の寸法はScaleで割って渡す。
	const float Scale = FMath::Max(StateVFXScale, CageVisual::MinStateVFXScale);
	VFX->SetVariableFloat(TEXT("User.Scale"), Scale);
	VFX->SetVariableFloat(TEXT("User.FrameHalfExtent"), FrameHalfExtent / Scale);
	VFX->SetVariableFloat(TEXT("User.FrameHeight"), FrameTopHeight / Scale);
	VFX->SetVariableFloat(TEXT("User.BaseHeight"), DisabledBaseHeight / Scale);
	return VFX;
}

void UCageVisualComponent::MeasureFrame()
{
	const AActor* Owner = GetOwner();
	if (!Owner)
		return;

	const float RootZ = Owner->GetActorLocation().Z;
	FrameTopHeight = DisabledBaseHeight;
	FrameHalfExtent = 0.f;

	auto Accumulate = [this, RootZ](const UStaticMeshComponent* Mesh)
	{
		if (!Mesh)
			return;
		FrameTopHeight = FMath::Max(FrameTopHeight, static_cast<float>(Mesh->Bounds.GetBox().Max.Z - RootZ) + CageVisual::AboveMeshMargin);
	};
	for (const FCageFrameMaterialBinding& Binding : FrameBindings)
		Accumulate(Binding.Mesh);
	for (const UStaticMeshComponent* Mesh : FallbackHiddenMeshes)
		Accumulate(Mesh);

	// 水平の大きさは専用MeshのLocal Boundsから取る（回転したWorld Boundsは対角方向に膨らむため）。
	if (CageMesh && CageMeshComponent)
	{
		const FVector Extent = CageMesh->GetBoundingBox().GetExtent() * CageMeshComponent->GetComponentScale().GetAbs();
		FrameHalfExtent = static_cast<float>(FMath::Max(Extent.X, Extent.Y));
	}
	else
	{
		FrameHalfExtent = static_cast<float>(FMath::Max(Owner->GetComponentsBoundingBox().GetExtent().X, Owner->GetComponentsBoundingBox().GetExtent().Y));
	}
}

void UCageVisualComponent::RefreshTickInterval(bool bAnimating)
{
	// 揺れ・消失・再構築の間だけ毎フレーム。それ以外はHP表示と警告灯の更新で足りる間隔に戻す。
	SetComponentTickInterval(bAnimating || ShakeRemaining > 0.f ? 0.f : CageVisual::TickInterval);
}
