#include "Stage/GadgetCollectionPod.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Engine/TextRenderActor.h"
#include "Animation/SkeletalMeshActor.h"
#include "Core/BoarGameInstance.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Stage/FacilitySign.h"

AGadgetCollectionPod::AGadgetCollectionPod()
{
    PrimaryActorTick.bCanEverTick = false;
    PodMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PodMesh"));
    SetRootComponent(PodMesh);
    PodMesh->SetCollisionProfileName(TEXT("NoCollision"));
    PodMesh->SetGenerateOverlapEvents(false);
    PodMesh->SetCanEverAffectNavigation(false);
    Display = CreateDefaultSubobject<UChildActorComponent>(TEXT("Display"));
    Display->SetupAttachment(PodMesh);
    DisplayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DisplayMesh"));
    DisplayMesh->SetupAttachment(Display);
    DisplayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DisplayMesh->SetCanEverAffectNavigation(false);
    DisplaySpin = CreateDefaultSubobject<URotatingMovementComponent>(TEXT("DisplaySpin"));
    // 既定のルート（ポッド本体）ではなく展示物だけを回す。DisplayMesh も Display の子なので一緒に回る。
    DisplaySpin->SetUpdatedComponent(Display);
    // Display に傾きを付けても展示物が首を振らないよう、ワールド鉛直軸で回す。
    DisplaySpin->bRotationInLocalSpace = false;
    DisplaySpin->RotationRate = FRotator(0.f, 60.f, 0.f);
    Nameplate = CreateDefaultSubobject<UChildActorComponent>(TEXT("Nameplate"));
    Nameplate->SetupAttachment(PodMesh);
}

void AGadgetCollectionPod::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Display->SetChildActorClass(DisplayActorClass.Get());
    DisplayMesh->SetHiddenInGame(DisplayActorClass != nullptr);
    ApplyGlassMaterial();
}

void AGadgetCollectionPod::ApplyGlassMaterial()
{
    if (!GlassMaterial || GlassMaterialSlots.IsEmpty())
        return;
    UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(GlassMaterial, this);
    Material->SetScalarParameterValue(TEXT("Opacity"), GlassOpacity);
    Material->SetVectorParameterValue(TEXT("GlassColor"), GlassTint);
    for (const int32 Slot : GlassMaterialSlots)
        if (Slot >= 0 && Slot < PodMesh->GetNumMaterials())
            PodMesh->SetMaterial(Slot, Material);
}

FVector AGadgetCollectionPod::CalculateSpinPivot(const FTransform& SpinFrame, const FVector& DisplayCenter)
{
    FVector Offset = DisplayCenter - SpinFrame.GetLocation();
    // 鉛直軸まわりの回転なので高さ方向のずれは軌道に影響しない。水平の中心だけを軸に合わせる。
    Offset.Z = 0.f;
    // RotatingMovementComponent はコンポーネントの回転だけを掛けて中心を戻すため、Scale を外した回転フレームで渡す。
    return SpinFrame.GetRotation().UnrotateVector(Offset);
}

void AGadgetCollectionPod::UpdateSpinPivot()
{
    FBox DisplayBounds(ForceInit);
    if (const AActor* OwnedDisplay = Display->GetChildActor())
        DisplayBounds = OwnedDisplay->GetComponentsBoundingBox(true);
    else if (DisplayMesh->GetStaticMesh())
        DisplayBounds = DisplayMesh->Bounds.GetBox();
    // 展示物のメッシュ原点は持ち手の端など見た目の中心から外れていることがあり、原点で回すと円を描いてしまう。
    DisplaySpin->PivotTranslation = DisplayBounds.IsValid
        ? CalculateSpinPivot(Display->GetComponentTransform(), DisplayBounds.GetCenter())
        : FVector::ZeroVector;
}

void AGadgetCollectionPod::BeginPlay()
{
    Super::BeginPlay();
    Display->SetChildActorClass(DisplayActorClass.Get());
    // 子Actorの生成直後に、実際に表示されるメッシュの形から回転中心を決める。
    UpdateSpinPivot();
    ApplyGlassMaterial();
    if(auto* GI=GetGameInstance<UBoarGameInstance>())
        GI->OnGadgetsUnlocked.AddUniqueDynamic(this,&AGadgetCollectionPod::RefreshDisplay);
    RefreshDisplay();
}
void AGadgetCollectionPod::EndPlay(const EEndPlayReason::Type Reason)
{
    if(auto* GI=GetGameInstance<UBoarGameInstance>())
        GI->OnGadgetsUnlocked.RemoveDynamic(this,&AGadgetCollectionPod::RefreshDisplay);
    Super::EndPlay(Reason);
}
void AGadgetCollectionPod::RefreshDisplay()
{
    const auto* GI=GetGameInstance<UBoarGameInstance>();
    const auto Class=GI ? GI->FindGadgetClass(GadgetId) : nullptr;
    const auto* Def=Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
    const bool bUnlocked=Def && GI->IsGadgetUnlocked(GadgetId);
    DisplayMesh->SetHiddenInGame(!bUnlocked || DisplayActorClass != nullptr);
    // 未解放の間は展示物が非表示なので回転の Tick を止める。bAutoActivate を外したポッドは回転させない設定として尊重する。
    DisplaySpin->SetActive(bUnlocked && DisplaySpin->bAutoActivate);
    if (AActor* OwnedDisplay = Display->GetChildActor())
    {
        OwnedDisplay->SetActorHiddenInGame(!bUnlocked);
        OwnedDisplay->SetActorEnableCollision(false);
    }
    for (AActor* Actor : DisplayActors)
        if (Actor)
        {
            Actor->SetActorHiddenInGame(!bUnlocked);
            Actor->SetActorEnableCollision(false);
        }
    const FText Status = Def
        ? FText::Format(NSLOCTEXT("GadgetCollectionPod", "Status", "{0} / {1}"), Def->DisplayName,
                        bUnlocked ? NSLOCTEXT("GadgetCollectionPod", "Unlocked", "UNLOCKED")
                                  : NSLOCTEXT("GadgetCollectionPod", "Locked", "LOCKED"))
        : NSLOCTEXT("GadgetCollectionPod", "Unregistered", "UNREGISTERED");
    if (auto* Sign = Cast<AFacilitySign>(Nameplate->GetChildActor()))
        Sign->SetDisplayText(Status, !bUnlocked);
    if (StatusLabel)
        StatusLabel->GetTextRender()->SetText(Status);
}
