#include "Component/BoarDiscoveryIconComponent.h"

#include "Boar/BoarBase.h"
#include "Component/CaptureComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "REBoarGetch.h"

namespace BoarDiscoveryIcon
{
	/** MaterialでアイコンのUV範囲（U0, V0, U1, V1）を受け取るParameter名。 */
	const FName IconRectParameter(TEXT("IconRect"));

	/** Materialで不透明度を受け取るParameter名。 */
	const FName FadeParameter(TEXT("Fade"));

	/** 土煙など他の半透明より手前に描く順位。 */
	constexpr int32 TranslucencySortPriority = 10;
}

UBoarDiscoveryIconComponent::UBoarDiscoveryIconComponent()
{
	// 表示中だけTickする。Pause中はTickが止まり、ポップアップもその場で止まる。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
	TranslucencySortPriority = BoarDiscoveryIcon::TranslucencySortPriority;
	SetVisibleFlag(false);
}

void UBoarDiscoveryIconComponent::BeginPlay()
{
	Super::BeginPlay();
	SetVisibility(false);

	OwnerBoar = Cast<ABoarBase>(GetOwner());
	if (ABoarBase* Boar = OwnerBoar.Get())
	{
		Boar->OnPlayerDiscovered.AddUniqueDynamic(this, &UBoarDiscoveryIconComponent::HandlePlayerDiscovered);
		if (UCaptureComponent* Capture = Boar->FindComponentByClass<UCaptureComponent>())
		{
			Capture->OnCaptured.AddUniqueDynamic(this, &UBoarDiscoveryIconComponent::HandleCaptured);
		}
	}
}

void UBoarDiscoveryIconComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroy・Retry・Level遷移で表示やTickを残さない。購読は所有Boarが先に消えていても安全に外す。
	HideIcon();
	if (ABoarBase* Boar = OwnerBoar.Get())
	{
		Boar->OnPlayerDiscovered.RemoveDynamic(this, &UBoarDiscoveryIconComponent::HandlePlayerDiscovered);
		if (UCaptureComponent* Capture = Boar->FindComponentByClass<UCaptureComponent>())
		{
			Capture->OnCaptured.RemoveDynamic(this, &UBoarDiscoveryIconComponent::HandleCaptured);
		}
	}
	OwnerBoar.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UBoarDiscoveryIconComponent::ShowIcon()
{
	const UWorld* World = GetWorld();
	if (World == nullptr)
		return false;

	// 最初の表示で作る（発見されない個体は作らずに済み、BeginPlay前の検証用Worldでも表示できる）。
	if (!IconMID && IconMaterial)
	{
		IconMID = UMaterialInstanceDynamic::Create(IconMaterial, this);
	}

	if (!IconMID)
	{
		if (!bReportedMissingMaterial)
		{
			bReportedMissingMaterial = true;
			UE_LOG(LogREBoarGetch, Error,
			       TEXT("[DiscoveryIcon] %s.%s: IconMaterial（MI_BoarDiscoveryIcon）が未設定です。発見アイコンを省きます（発見・SEは継続します）。"),
			       *GetNameSafe(GetOwner()), *GetName());
		}
		return false;
	}

	const ABoarBase* Boar = OwnerBoar.Get();
	if (Boar != nullptr && Boar->IsCaptured())
		return false;

	const double Now = World->GetTimeSeconds();
	if (Now - LastShowTime < MinRetriggerInterval)
		return false;

	LastShowTime = Now;
	++ShowCount;
	Elapsed = 0.f;
	bShowing = true;

	// 板の大きさは表示中に変えず、ポップアップの変化はMaterial Parameterだけで行う（毎フレームRender Stateを作り直さない）。
	BoardHalfSize = FBoarDiscoveryIconCurve::GetBoardHalfSize(IconHeight, IconAspectRatio, Timeline);
	FMaterialSpriteElement Element;
	Element.Material = IconMID;
	Element.bSizeIsInScreenSpace = false;
	Element.BaseSizeX = BoardHalfSize;
	Element.BaseSizeY = BoardHalfSize;
	Element.DistanceToSizeCurve = DistanceToSizeCurve;
	SetElements({Element});

	// Boundsは距離による拡大を含まないため、拡大した分が画面端で先に消えないよう最大倍率だけ広げる。
	float MaxDistanceScale = 1.f;
	if (DistanceToSizeCurve)
	{
		float MinValue = 1.f;
		DistanceToSizeCurve->GetValueRange(MinValue, MaxDistanceScale);
	}
	SetBoundsScale(FMath::Max(MaxDistanceScale, 1.f));

	// 板の下端が頭頂＋Offsetに来るよう、板の中心を置く。相対位置は親のScaleを受けるので、World上のcmを親のScaleで割る。
	const float ParentScaleZ = GetAttachParent()
		                           ? FMath::Max(GetAttachParent()->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER)
		                           : 1.f;
	SetRelativeLocation(FVector(0.f, 0.f, ComputeHeadTopHeight() + (HeadTopOffset + BoardHalfSize) / ParentScaleZ));

	ApplyPose(FBoarDiscoveryIconCurve::Evaluate(0.f, Timeline));
	SetVisibility(true);
	SetComponentTickEnabled(true);
	return true;
}

void UBoarDiscoveryIconComponent::HideIcon()
{
	if (!bShowing)
		return;

	bShowing = false;
	Elapsed = 0.f;
	SetVisibility(false);
	SetComponentTickEnabled(false);
}

void UBoarDiscoveryIconComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                               FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bShowing)
	{
		SetComponentTickEnabled(false);
		return;
	}

	Elapsed += DeltaTime;
	const FBoarDiscoveryIconPose Pose = FBoarDiscoveryIconCurve::Evaluate(Elapsed, Timeline);
	if (!Pose.bVisible)
	{
		HideIcon();
		return;
	}

	ApplyPose(Pose);
}

void UBoarDiscoveryIconComponent::HandlePlayerDiscovered(ABoarBase* Boar, APawn* DiscoveredPlayer)
{
	(void)Boar;
	(void)DiscoveredPlayer;
	ShowIcon();
}

void UBoarDiscoveryIconComponent::HandleCaptured(AActor* Capturer)
{
	(void)Capturer;
	HideIcon();
}

void UBoarDiscoveryIconComponent::ApplyPose(const FBoarDiscoveryIconPose& Pose)
{
	if (!IconMID)
		return;

	const FBoarDiscoveryIconRect Rect =
		FBoarDiscoveryIconCurve::GetIconRect(Pose, IconHeight, IconAspectRatio, BoardHalfSize);
	IconMID->SetVectorParameterValue(BoarDiscoveryIcon::IconRectParameter,
	                                 FLinearColor(Rect.U0, Rect.V0, Rect.U1, Rect.V1));
	IconMID->SetScalarParameterValue(BoarDiscoveryIcon::FadeParameter, Pose.Opacity);
}

float UBoarDiscoveryIconComponent::ComputeHeadTopHeight() const
{
	if (HeadTopHeightOverride > 0.f)
		return HeadTopHeightOverride;

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Character == nullptr)
		return 0.f;

	// アニメーションで揺れる実行時のBoundsではなく、取り込み時の大きさを使い、表示ごとに高さがぶれないようにする。
	// Meshとこの板は同じCapsuleに付くので、MeshのRelative Transformで同じ座標系へ写せる。
	const USkeletalMeshComponent* Mesh = Character->GetMesh();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (Asset != nullptr && Mesh->GetAttachParent() == GetAttachParent())
	{
		const FBox Box = Asset->GetImportedBounds().GetBox().TransformBy(Mesh->GetRelativeTransform());
		return static_cast<float>(Box.Max.Z);
	}

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	return Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : 0.f;
}
