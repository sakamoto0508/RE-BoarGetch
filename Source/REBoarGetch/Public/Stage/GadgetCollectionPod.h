#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GadgetCollectionPod.generated.h"

class ASkeletalMeshActor;
class UChildActorComponent;
class UMaterialInterface;
class URotatingMovementComponent;
class UStaticMeshComponent;

/** 展示専用。固定IDを持つだけで、装備・解放・入力・ガジェットの動作は行わない。 */
UCLASS()
class REBOARGETCH_API AGadgetCollectionPod : public AActor
{
    GENERATED_BODY()

public:
    AGadgetCollectionPod();
    virtual void OnConstruction(const FTransform& Transform) override;

    /** 収集ポッド本体を表示するメッシュ。 */
    UPROPERTY(VisibleAnywhere, Category="Collection")
    TObjectPtr<UStaticMeshComponent> PodMesh;

    /** ポッドに展示するガジェットのメッシュ。 */
    UPROPERTY(VisibleAnywhere, Category="Collection")
    TObjectPtr<UChildActorComponent> Display;

    /** 表示BPを使用しない場合は、このコンポーネントに展示メッシュを設定します。 */
    UPROPERTY(VisibleAnywhere, Category="Collection")
    TObjectPtr<UStaticMeshComponent> DisplayMesh;

    /**
     * 展示物（Display 以下）をワールド鉛直軸まわりに回す。回転速度（degree/秒、Game Time）は RotationRate で調整する。
     * Auto Activate を外すと回転しない。解放済みの間だけ有効化し、未解放で非表示の間は Tick を止める。
     */
    UPROPERTY(VisibleAnywhere, Category="Collection")
    TObjectPtr<URotatingMovementComponent> DisplaySpin;

    /** ガジェット名・状態を表示するネームプレート。 */
    UPROPERTY(VisibleAnywhere, Category="Collection")
    TObjectPtr<UChildActorComponent> Nameplate;

    /** 解放状態を照会するガジェットID。 */
    UPROPERTY(EditAnywhere, Category="Collection")
    FName GadgetId;

    /** 展示専用の Skeletal Mesh Actor BP。位置と拡大率は Display コンポーネントで調整します。 */
    UPROPERTY(EditAnywhere, Category="Collection")
    TSubclassOf<ASkeletalMeshActor> DisplayActorClass;

    /** ポッドの透明部に適用するマテリアル。 */
    UPROPERTY(EditAnywhere, Category="Collection|Glass")
    TObjectPtr<UMaterialInterface> GlassMaterial;

    /** ガラス用マテリアルを差し替えるメッシュスロット番号。 */
    UPROPERTY(EditDefaultsOnly, Category="Collection|Glass")
    TArray<int32> GlassMaterialSlots;

    /** ポッドのガラスの不透明度。 */
    UPROPERTY(EditAnywhere, Category="Collection|Glass", meta=(ClampMin="0.0", ClampMax="1.0"))
    float GlassOpacity = 0.8f;
    /** ポッドのガラスに掛ける色。 */
    UPROPERTY(EditAnywhere, Category="Collection|Glass")
    FLinearColor GlassTint = FLinearColor(0.021665f, 0.067100f, 0.072917f, 1.f);

    /** 既存マップとの互換用。新しいポッドは Display と Nameplate を使います。 */
    UPROPERTY(EditInstanceOnly, Category="Collection")
    TArray<TObjectPtr<AActor>> DisplayActors;

    /** 解放状況を表示するラベル。 */
    UPROPERTY(EditInstanceOnly, Category="Collection")
    TObjectPtr<class ATextRenderActor> StatusLabel;

    /** 解放状況の文。{0}=ガジェット名、{1}=解放状態。 */
    UPROPERTY(EditDefaultsOnly, Category="Collection|Text")
    FText StatusFormat = NSLOCTEXT("GadgetCollectionPod", "Status", "{0} / {1}");

    /** 解放状態（解放済み）。 */
    UPROPERTY(EditDefaultsOnly, Category="Collection|Text")
    FText UnlockedText = NSLOCTEXT("GadgetCollectionPod", "Unlocked", "UNLOCKED");

    /** 解放状態（未解放）。 */
    UPROPERTY(EditDefaultsOnly, Category="Collection|Text")
    FText LockedText = NSLOCTEXT("GadgetCollectionPod", "Locked", "LOCKED");

    /** GadgetIdに対応するガジェットが無いときの文。 */
    UPROPERTY(EditDefaultsOnly, Category="Collection|Text")
    FText UnregisteredText = NSLOCTEXT("GadgetCollectionPod", "Unregistered", "UNREGISTERED");

    /**
     * 展示物を「その場で」回すための回転中心を、回転するコンポーネントの回転フレームで返す（cm、Scale非適用）。
     * メッシュの原点が見た目の中心からずれていても、水平方向の中心を軸にするため鉛直成分は0にする。
     * @param SpinFrame 回転するコンポーネントのワールドTransform。
     * @param DisplayCenter 展示物のバウンズ中心（ワールド座標）。
     */
    static FVector CalculateSpinPivot(const FTransform& SpinFrame, const FVector& DisplayCenter);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void ApplyGlassMaterial();

    /** 現在の展示物のバウンズから DisplaySpin の回転中心を設定する。展示物が無い場合は Display の原点で回す。 */
    void UpdateSpinPivot();

    UFUNCTION()
    void RefreshDisplay();
};
