#include "Stage/BoarGadgetHologramDisplay.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/CollisionProfile.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "REBoarGetch.h"
#include "Stage/FacilitySign.h"

namespace BoarHologramDisplay
{
	const FName FormProgressParam(TEXT("FormProgress"));
	const FName FadeParam(TEXT("Fade"));
	const FName FormBaseZParam(TEXT("FormBaseZ"));
	const FName FormTopZParam(TEXT("FormTopZ"));

	/** 展示台の渦（同じ半透明）より後に描く。先に描くと、渦の光がモデルに重なって形が読めなくなる。 */
	constexpr int32 ModelSortPriority = 10;

	/** 展示用の部品：当たり判定・影・ナビ・デカールなし。 */
	void MakeDisplayOnly(UPrimitiveComponent* Part)
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetReceivesDecals(false);
		Part->bAffectDistanceFieldLighting = false;
		Part->SetVisibility(false);
	}

	/** 奥の面を隠すための写し：画面と通常の深度には描かず、Custom Depthだけを書く。 */
	void MakeDepthOnly(UPrimitiveComponent* Part)
	{
		MakeDisplayOnly(Part);
		Part->SetRenderInMainPass(false);
		Part->SetRenderInDepthPass(false);
		Part->SetRenderCustomDepth(true);
		Part->SetVisibleInRayTracing(false);
	}
}

ABoarGadgetHologramDisplay::ABoarGadgetHologramDisplay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	DisplayRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DisplayRoot"));
	SetRootComponent(DisplayRoot);
	FloatRoot = CreateDefaultSubobject<USceneComponent>(TEXT("FloatRoot"));
	FloatRoot->SetupAttachment(DisplayRoot);
	SpinRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SpinRoot"));
	SpinRoot->SetupAttachment(FloatRoot);
	ModelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ModelRoot"));
	ModelRoot->SetupAttachment(SpinRoot);

	StaticModel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticModel"));
	StaticDepth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticDepth"));
	SkeletalModel = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkeletalModel"));
	SkeletalDepth = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkeletalDepth"));
	for (UPrimitiveComponent* Part : TArray<UPrimitiveComponent*>{StaticModel, StaticDepth, SkeletalModel, SkeletalDepth})
	{
		Part->SetupAttachment(ModelRoot);
		BoarHologramDisplay::MakeDisplayOnly(Part);
	}
	StaticModel->SetTranslucentSortPriority(BoarHologramDisplay::ModelSortPriority);
	SkeletalModel->SetTranslucentSortPriority(BoarHologramDisplay::ModelSortPriority);
	BoarHologramDisplay::MakeDepthOnly(StaticDepth);
	BoarHologramDisplay::MakeDepthOnly(SkeletalDepth);
	for (USkeletalMeshComponent* Skeletal : {SkeletalModel.Get(), SkeletalDepth.Get()})
	{
		// 展示は基本姿勢のまま。アニメーション・物理・Cloth・揺れものは動かさない。
		Skeletal->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Skeletal->bPauseAnims = true;
		Skeletal->SetSimulatePhysics(false);
		Skeletal->bDisableClothSimulation = true;
		Skeletal->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}

	NameSign = CreateDefaultSubobject<UChildActorComponent>(TEXT("NameSign"));
	NameSign->SetupAttachment(DisplayRoot);
	NameSign->SetChildActorClass(AFacilitySign::StaticClass());
	NameSign->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	// 設備に付く中サイズの名札（WBP_FacilitySignの見た目）。
	if (auto* SignTemplate = Cast<AFacilitySign>(NameSign->GetChildActorTemplate()))
		SignTemplate->Tier = EFacilitySignTier::FacilityLabel;

	SignSubtitle = NSLOCTEXT("GadgetHologram", "Subtitle", "現在の試用対象");
	NoTargetTitle = NSLOCTEXT("GadgetHologram", "NoTarget", "未選択");
}

void ABoarGadgetHologramDisplay::BeginPlay()
{
	Super::BeginPlay();

	// 何を見せるかは部品ごとの表示で決める。端末のChild Actorのひな形に「ゲーム中は非表示」が残っていても、展示は隠さない。
	SetActorHiddenInGame(false);

	EnsureMaterial();
	if (!HologramMaterial)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GadgetHologram] %s: HologramMaterial が未設定です"), *GetActorNameOrLabel());

	if (UBoarGadgetSubsystem* Gadgets = GetGadgets())
	{
		Gadgets->OnTestGadgetChanged.AddUniqueDynamic(this, &ABoarGadgetHologramDisplay::RefreshFromTestTarget);
		bSubscribed = true;
	}

	// 入場・初期化時は現在の試用対象を演出なしで表示する（未選択なら「未選択」の名札だけ）。
	const UBoarGadgetSubsystem* Gadgets = GetGadgets();
	const FName Current = Gadgets ? Gadgets->GetSelectedTestGadget() : NAME_None;
	TargetId = NAME_None;
	SwitchTo(Gadgets && Gadgets->IsGadgetUnlocked(Current) ? Current : NAME_None, true);
}

void ABoarGadgetHologramDisplay::EndPlay(const EEndPlayReason::Type Reason)
{
	// Level遷移・破棄：通知の購読と読み込み要求を残さない（完了しても古い要求として捨てられる）。
	if (bSubscribed)
		if (UBoarGadgetSubsystem* Gadgets = GetGadgets())
			Gadgets->OnTestGadgetChanged.RemoveDynamic(this, &ABoarGadgetHologramDisplay::RefreshFromTestTarget);
	bSubscribed = false;
	CancelLoad();
	++LoadSerial;
	SetActorTickEnabled(false);
	Super::EndPlay(Reason);
}

void ABoarGadgetHologramDisplay::EnsureMaterial()
{
	// Dynamic Material Instanceは1つだけ作り、モデルの切り替えでも作り直さない。
	if (!HologramMID && HologramMaterial)
		HologramMID = UMaterialInstanceDynamic::Create(HologramMaterial, this);
}

void ABoarGadgetHologramDisplay::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITORONLY_DATA
	// エディタ上の確認だけ：PreviewGadgetのモデルを、ゲームと同じ置き方・Materialで表示する（ゲーム中はBeginPlayから試用対象を表示）。
	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld())
		return;
	const UGadgetDataAsset* Def = PreviewGadget ? PreviewGadget.GetDefaultObject()->GetGadgetDefinition() : nullptr;
	UStreamableRenderAsset* Mesh = Def ? Def->HologramDisplay.Mesh.LoadSynchronous() : nullptr;
	if (!Mesh)
	{
		for (UPrimitiveComponent* Part : TArray<UPrimitiveComponent*>{StaticModel, StaticDepth, SkeletalModel, SkeletalDepth})
			Part->SetVisibility(false);
		ApplySignText(NoTargetTitle, true);
		return;
	}
	HologramMID = nullptr;
	EnsureMaterial();
	ApplyModel(Def->HologramDisplay, Mesh);
	ApplySignText(Def->DisplayName, false);
	for (UPrimitiveComponent* Part : {static_cast<UPrimitiveComponent*>(StaticModel), static_cast<UPrimitiveComponent*>(SkeletalModel)})
		if (Part->IsVisible())
			Part->UpdateBounds();
	UpdateFormRange();
	SetMaterialProgress(PreviewFormProgress, PreviewFade);
#endif
}

UBoarGadgetSubsystem* ABoarGadgetHologramDisplay::GetGadgets() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UBoarGadgetSubsystem>() : nullptr;
}

AFacilitySign* ABoarGadgetHologramDisplay::GetSign() const
{
	return NameSign ? Cast<AFacilitySign>(NameSign->GetChildActor()) : nullptr;
}

const FBoarGadgetHologramSettings* ABoarGadgetHologramDisplay::FindDisplaySettings(FName GadgetId, FText* OutName) const
{
	const UBoarGadgetSubsystem* Gadgets = GetGadgets();
	const TSubclassOf<AGadgetBase> Class = Gadgets && !GadgetId.IsNone() ? Gadgets->FindGadgetClass(GadgetId) : nullptr;
	const UGadgetDataAsset* Def = Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
	if (!Def)
		return nullptr;
	if (OutName)
		*OutName = Def->DisplayName;
	return &Def->HologramDisplay;
}

void ABoarGadgetHologramDisplay::RefreshFromTestTarget()
{
	// 確定した試用対象（Subsystemの正本）だけを見る。未解放・未登録は展示しない。
	const UBoarGadgetSubsystem* Gadgets = GetGadgets();
	FName Selected = Gadgets ? Gadgets->GetSelectedTestGadget() : NAME_None;
	if (!Gadgets || !Gadgets->IsGadgetUnlocked(Selected))
		Selected = NAME_None;

	// 同じ対象の再選択では切り替え演出をしない。
	if (Selected == TargetId)
		return;
	SwitchTo(Selected, false);
}

void ABoarGadgetHologramDisplay::SwitchTo(FName GadgetId, bool bInstant)
{
	TargetId = GadgetId;
	++SwitchCount;
	CancelLoad();
	const uint32 Serial = ++LoadSerial;

	const FBoarGadgetHologramSettings* Settings = FindDisplaySettings(GadgetId);
	const bool bHasModel = Settings && !Settings->Mesh.IsNull();
	if (!GadgetId.IsNone() && !bHasModel)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[GadgetHologram] %s: '%s' の展示用Meshが未設定のため展示しません"),
			*GetActorNameOrLabel(), *GadgetId.ToString());

	// モデルが未読込なら非同期で読む。完了通知は通し番号が最新のときだけ使い、古い対象へ戻らないようにする。
	if (bHasModel && !Settings->Mesh.Get())
	{
		TWeakObjectPtr<ABoarGadgetHologramDisplay> WeakThis(this);
		LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Settings->Mesh.ToSoftObjectPath(),
			FStreamableDelegate::CreateLambda([WeakThis, Serial]()
			{
				ABoarGadgetHologramDisplay* Self = WeakThis.Get();
				if (!Self || Self->LoadSerial != Serial)
					return;
				Self->LoadHandle.Reset();
				if (Self->Phase == EBoarHologramDisplayPhase::Loading)
					Self->TryBeginForm();
			}));
	}

	const bool bVisible = Phase == EBoarHologramDisplayPhase::Forming || Phase == EBoarHologramDisplayPhase::Showing
		|| Phase == EBoarHologramDisplayPhase::Dissolving;
	if (bInstant || !bVisible)
	{
		// 何も見えていない（または入場時）：消す段階を飛ばす。
		if (!bHasModel)
		{
			ShowNothing();
			return;
		}
		Phase = EBoarHologramDisplayPhase::Loading;
		TryBeginForm();
		if (bInstant && Phase == EBoarHologramDisplayPhase::Forming)
		{
			Phase = EBoarHologramDisplayPhase::Showing;
			SetMaterialProgress(1.f, 1.f);
		}
		UpdateTickState();
		return;
	}

	// 見えているホログラムを消してから切り替える（消している途中の再変更は、そのまま消し終えてから最新の対象へ）。
	if (Phase != EBoarHologramDisplayPhase::Dissolving)
	{
		Phase = EBoarHologramDisplayPhase::Dissolving;
		PhaseTime = 0.f;
	}
	UpdateTickState();
}

void ABoarGadgetHologramDisplay::TryBeginForm()
{
	FText Name;
	const FBoarGadgetHologramSettings* Settings = FindDisplaySettings(TargetId, &Name);
	UStreamableRenderAsset* Mesh = Settings ? Settings->Mesh.Get() : nullptr;
	if (!Mesh)
	{
		if (LoadHandle.IsValid() && LoadHandle->IsLoadingInProgress())
		{
			// 読み込みを待つ間は何も見せない（前の対象を残さない）。名札は先に新しい対象へ。
			Phase = EBoarHologramDisplayPhase::Loading;
			StaticModel->SetVisibility(false);
			SkeletalModel->SetVisibility(false);
			DisplayedId = TargetId;
			ApplySign();
			UpdateTickState();
			return;
		}
		if (Settings && !Settings->Mesh.IsNull())
			UE_LOG(LogREBoarGetch, Warning, TEXT("[GadgetHologram] %s: '%s' を読み込めませんでした"),
				*GetActorNameOrLabel(), *Settings->Mesh.ToString());
		ShowNothing();
		return;
	}

	ApplyModel(*Settings, Mesh);
	DisplayedId = TargetId;
	ApplySign();
	Phase = EBoarHologramDisplayPhase::Forming;
	PhaseTime = 0.f;
	UpdateFormRange();
	SetMaterialProgress(0.f, 1.f);
	UpdateTickState();
	UE_LOG(LogREBoarGetch, Log, TEXT("[GadgetHologram] '%s' を展示します（%s）"), *DisplayedId.ToString(), *Mesh->GetName());
}

void ABoarGadgetHologramDisplay::ApplyModel(const FBoarGadgetHologramSettings& InSettings, UStreamableRenderAsset* Mesh)
{
	const FBoarGadgetHologramSettings* Settings = &InSettings;
	UStaticMesh* Static = Cast<UStaticMesh>(Mesh);
	USkeletalMesh* Skeletal = Cast<USkeletalMesh>(Mesh);
	StaticModel->SetStaticMesh(Static);
	StaticDepth->SetStaticMesh(Static);
	SkeletalModel->SetSkeletalMeshAsset(Skeletal);
	SkeletalDepth->SetSkeletalMeshAsset(Skeletal);

	UMeshComponent* Shown = Static ? static_cast<UMeshComponent*>(StaticModel) : static_cast<UMeshComponent*>(SkeletalModel);
	UMeshComponent* Depth = Static ? static_cast<UMeshComponent*>(StaticDepth) : static_cast<UMeshComponent*>(SkeletalDepth);
	StaticModel->SetVisibility(Static != nullptr);
	StaticDepth->SetVisibility(Static != nullptr);
	SkeletalModel->SetVisibility(Skeletal != nullptr);
	SkeletalDepth->SetVisibility(Skeletal != nullptr);
	if (!Static && !Skeletal)
		return;

	// 表示は共有のホログラムMaterial、深度の写しは元のMaterial（Maskedの網目なども形どおりに隠す）。
	Shown->EmptyOverrideMaterials();
	Depth->EmptyOverrideMaterials();
	if (HologramMID)
		for (int32 Slot = 0; Slot < Shown->GetNumMaterials(); ++Slot)
			Shown->SetMaterial(Slot, HologramMID);

	Shown->SetRelativeTransform(Settings->MeshTransform);
	Depth->SetRelativeTransform(Settings->MeshTransform);

	// 展示の向きでのBoundsから、展示枠に収まる倍率と回転の中心（Boundsの中心）を求める。
	const FBoxSphereBounds MeshBounds = Static ? Static->GetBounds() : Skeletal->GetBounds();
	const FBox MeshBox = MeshBounds.GetBox().TransformBy(Settings->MeshTransform);
	const FTransform Orient(Settings->InitialRotation);
	const FBox Oriented = MeshBox.TransformBy(Orient);
	const float Longest = Oriented.GetSize().GetMax();
	const float Fit = Settings->bFitToBounds && Longest > KINDA_SMALL_NUMBER ? FitSize / Longest : 1.f;
	const float Scale = Fit * Settings->Scale;
	const FVector Center = Settings->bFitToBounds ? Oriented.GetCenter() * Scale : FVector::ZeroVector;
	ModelRoot->SetRelativeRotation(Settings->InitialRotation);
	ModelRoot->SetRelativeScale3D(FVector(Scale));
	ModelRoot->SetRelativeLocation(Settings->PivotOffset - Center);
	FloatRoot->SetRelativeLocation(Settings->Offset);
}

void ABoarGadgetHologramDisplay::ApplySign()
{
	FText Name;
	const bool bHasTarget = FindDisplaySettings(DisplayedId, &Name) != nullptr && !Name.IsEmpty();
	ApplySignText(bHasTarget ? Name : NoTargetTitle, !bHasTarget);
}

void ABoarGadgetHologramDisplay::ApplySignText(const FText& Title, bool bDimmed)
{
	SignTitle = Title;
	bSignDimmed = bDimmed;
	AFacilitySign* Sign = GetSign();
	if (!Sign)
		return;
	Sign->Subtitle = SignSubtitle;
	Sign->SetDisplayText(Title, bDimmed);
}

void ABoarGadgetHologramDisplay::ShowNothing()
{
	StaticModel->SetVisibility(false);
	StaticDepth->SetVisibility(false);
	SkeletalModel->SetVisibility(false);
	SkeletalDepth->SetVisibility(false);
	Phase = EBoarHologramDisplayPhase::Hidden;
	DisplayedId = NAME_None;
	ApplySign();
	UpdateTickState();
}

void ABoarGadgetHologramDisplay::CancelLoad()
{
	if (LoadHandle.IsValid())
	{
		LoadHandle->CancelHandle();
		LoadHandle.Reset();
	}
}

void ABoarGadgetHologramDisplay::UpdateTickState()
{
	// 展示中・切り替え中、または名札をカメラへ向けるときだけTickする（試用対象の確認には使わない）。
	SetActorTickEnabled(Phase != EBoarHologramDisplayPhase::Hidden || (bFaceSignToCamera && GetSign() != nullptr));
}

void ABoarGadgetHologramDisplay::SetMaterialProgress(float Form, float Fade)
{
	if (!HologramMID)
		return;
	HologramMID->SetScalarParameterValue(BoarHologramDisplay::FormProgressParam, Form);
	HologramMID->SetScalarParameterValue(BoarHologramDisplay::FadeParam, Fade);
}

void ABoarGadgetHologramDisplay::UpdateFormRange()
{
	// 形成の走査は、表示中モデルの今の高さ（ワールドのZ範囲）の下から上へ進める。
	const UPrimitiveComponent* Shown = StaticModel->IsVisible() ? static_cast<UPrimitiveComponent*>(StaticModel)
		: static_cast<UPrimitiveComponent*>(SkeletalModel);
	if (!HologramMID || !Shown->IsVisible())
		return;
	const FBoxSphereBounds& B = Shown->Bounds;
	HologramMID->SetScalarParameterValue(BoarHologramDisplay::FormBaseZParam, B.Origin.Z - B.BoxExtent.Z);
	HologramMID->SetScalarParameterValue(BoarHologramDisplay::FormTopZParam, B.Origin.Z + B.BoxExtent.Z);
}

void ABoarGadgetHologramDisplay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PhaseTime += DeltaSeconds;

	switch (Phase)
	{
	case EBoarHologramDisplayPhase::Dissolving:
		{
			const float T = DissolveDuration > 0.f ? FMath::Clamp(PhaseTime / DissolveDuration, 0.f, 1.f) : 1.f;
			SetMaterialProgress(1.f, 1.f - T);
			if (T >= 1.f)
			{
				// 消し終えた時点の最新の対象へ進む（途中で何度変わっても最後の対象だけ）。
				StaticModel->SetVisibility(false);
				SkeletalModel->SetVisibility(false);
				StaticDepth->SetVisibility(false);
				SkeletalDepth->SetVisibility(false);
				const FBoarGadgetHologramSettings* Settings = FindDisplaySettings(TargetId);
				if (Settings && !Settings->Mesh.IsNull())
					TryBeginForm();
				else
					ShowNothing();
			}
			break;
		}
	case EBoarHologramDisplayPhase::Forming:
		{
			UpdateFormRange();
			const float T = FormDuration > 0.f ? FMath::Clamp(PhaseTime / FormDuration, 0.f, 1.f) : 1.f;
			SetMaterialProgress(T, 1.f);
			if (T >= 1.f)
				Phase = EBoarHologramDisplayPhase::Showing;
			break;
		}
	default:
		break;
	}

	if (Phase != EBoarHologramDisplayPhase::Hidden && Phase != EBoarHologramDisplayPhase::Loading)
		UpdateMotion(DeltaSeconds);
	UpdateSignFacing(DeltaSeconds);
	if (Phase == EBoarHologramDisplayPhase::Hidden || Phase == EBoarHologramDisplayPhase::Loading)
		UpdateTickState();
}

void ABoarGadgetHologramDisplay::UpdateMotion(float DeltaSeconds)
{
	// 経過秒数から位置と角度を決める（フレームレートで速さが変わらない）。
	MotionTime += DeltaSeconds;
	const FBoarGadgetHologramSettings* Settings = FindDisplaySettings(DisplayedId);
	const FVector Base = Settings ? Settings->Offset : FVector::ZeroVector;
	const float Bob = BobPeriod > 0.f ? BobAmplitude * FMath::Sin(UE_TWO_PI * MotionTime / BobPeriod) : 0.f;
	FloatRoot->SetRelativeLocation(Base + FVector(0.f, 0.f, Bob));
	if (RotationPeriod > 0.f)
		SpinRoot->SetRelativeRotation(FRotator(0.f, FMath::Fmod(360.f * MotionTime / RotationPeriod, 360.f), 0.f));
}

void ABoarGadgetHologramDisplay::UpdateSignFacing(float DeltaSeconds)
{
	if (!bFaceSignToCamera || !NameSign)
		return;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera)
		return;
	// 文字面は+X向き。Yawだけをカメラへ向け、傾けない。
	FVector ToCamera = Camera->GetCameraLocation() - NameSign->GetComponentLocation();
	ToCamera.Z = 0.f;
	if (ToCamera.IsNearlyZero())
		return;
	const FRotator Want(0.f, ToCamera.Rotation().Yaw, 0.f);
	const FRotator Now = NameSign->GetComponentRotation();
	NameSign->SetWorldRotation(SignTurnSpeed > 0.f ? FMath::RInterpTo(Now, Want, DeltaSeconds, SignTurnSpeed) : Want);
}
