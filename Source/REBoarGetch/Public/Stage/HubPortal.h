#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/BoarInteractable.h"
#include "Stage/BoarLevelTransitionLibrary.h"
#include "HubPortal.generated.h"
class UBoxComponent;
class UBoarLoopingSoundComponent;
class ASkeletalMeshActor;
class UMaterialInterface;
UENUM(BlueprintType)
enum class EHubPortalAction : uint8 { Travel, Loadout, Archive, GadgetTest };
/** Gadget Labの看板1枚分の設定。表示するGadgetはGadgetIdで解決し、配列の順番やGadgetCatalogの並びに依存しません。 */
USTRUCT()
struct FGadgetCollectionLabel
{
    GENERATED_BODY()

    /** 表示するGadgetのID（UGadgetDataAsset::GadgetId）。 */
    UPROPERTY(EditAnywhere, Category="Portal")
    FName GadgetId;

    /** ポータルの行き先や試用対象を提示するラベル。 */
    UPROPERTY(EditAnywhere, Category="Portal")
    TObjectPtr<class ATextRenderActor> Label;
};
/** ローカルPlayer専用のポータル・端末。ステージ選択は専用の入口クラス（AStageEntrance）を使う。 */
UCLASS()
class REBOARGETCH_API AHubPortal : public AActor, public IBoarInteractable
{
    GENERATED_BODY()

public:
    AHubPortal();

    /** 遷移を開始できるプレイヤーを検出する範囲。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    TObjectPtr<UBoxComponent> Trigger;

    /** Portalの待機ループ音です。既定はProject SettingsのAmbience Portal Idle（Ambience Type=PortalIdle）。範囲外では距離減衰で消えます。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Portal|Audio")
    TObjectPtr<UBoarLoopingSoundComponent> IdleSound;

    /** ポータルの進入操作に使う入力Action。 */
    UPROPERTY(EditAnywhere, Category="Portal")
    EHubPortalAction Action=EHubPortalAction::Travel;

    /** 固定入口ではクラス既定の Destination を使います。旧配置は従来の優先順を維持します。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal")
    bool bUseClassDestination=false;

    /** 旧配置互換。クラス既定の遷移先を使わない場合だけ、Destination より優先します。 */
    UPROPERTY(EditAnywhere, Category="Portal", meta=(EditCondition="!bUseClassDestination"))
    TObjectPtr<class UBoarLevelDestination> DestinationAsset;
    /** 固定入口の遷移先。bUseClassDestination が有効なら Class Defaults の値を使用します。 */
    UPROPERTY(EditAnywhere, Category="Portal")
    TSoftObjectPtr<UWorld> Destination;

    /** 使う演出の種類。Project Settings > Game > Boar Level Transitions の同じ名前の項目の演出になります（ロビーへ戻るポータルは Return To Lobby など）。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Transition")
    EBoarLevelTransitionStyle TransitionStyle=EBoarLevelTransitionStyle::Portal;

    /** オンにすると、このポータルだけ Transition の演出を使います（TransitionStyle より優先）。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Transition", meta=(InlineEditConditionToggle))
    bool bOverrideTransition=false;

    /** このポータルで遷移するときの演出（Effect、または長さ・色まで調整したPreset）。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Transition", meta=(EditCondition="bOverrideTransition"))
    FBoarLevelTransitionEntry Transition;

    /** 固定入口はクラス既定値、旧配置は DataAsset → 直接指定の順に解決します。 */
    TSoftObjectPtr<UWorld> GetTravelDestination() const;

    /** 選択した試用対象に応じて表示を切り替えるActor一覧。 */
    UPROPERTY(EditInstanceOnly, Category="Portal")
    TArray<TObjectPtr<AActor>> TestVisualActors;

    /** 枠は常に表示する。TestVisualActorsには演出用のActorだけを入れる。 */
    UPROPERTY(EditInstanceOnly, Category="Portal")
    TArray<TObjectPtr<AActor>> TestBarrierActors;

    /** 遷移時に施設の試用対象をクリアするか。 */
    UPROPERTY(EditInstanceOnly, Category="Portal")
    bool bClearTestTargetOnTravel=false;

    /** Trigger内で共通Interactの入力を必要とするか。 */
    UPROPERTY(EditInstanceOnly, Category="Portal")
    bool bRequiresInteraction=true;

    virtual bool CanInteract(const APlayerController* Controller) const override;

    /**
     * 初見の誘導中だけ点ける目印（BPの PortalGuideHighlight タグの部品。床の誘導ライン等）を表示・非表示にします。
     * 目印の有無と見た目はBPで決め、誘導するかはチュートリアルの接続役が決めます。目印の無いPortalではfalse。
     */
    bool SetGuideHighlighted(bool bHighlighted);

    /**
     * 目的地マーカーが指す位置。BPの PortalGuideMarker タグのSceneComponentを使い、無ければActorの原点です。
     * 位置はEditorで部品を動かして調整します。
     */
    USceneComponent* GetGuideMarkerAnchor() const;

    /** 目的地マーカーに出す施設名。 */
    UPROPERTY(EditAnywhere, Category="Portal|Guide")
    FText GuideMarkerLabel;

    virtual void Interact(APlayerController* Controller) override;

    /** 選択中の試用ガジェット名を表示するラベル。 */
    UPROPERTY(EditInstanceOnly, Category="Portal")
    TObjectPtr<class ATextRenderActor> TestLabel;

    /** GadgetTest用の看板一覧。READY / LOCKEDと表示名を、各要素のGadgetIdから解決して表示します。 */
    UPROPERTY(EditInstanceOnly, Category="Portal", meta=(TitleProperty="GadgetId"))
    TArray<FGadgetCollectionLabel> GadgetLabels;

    /** 試用対象を表示する専用BP。PortalTestPreview タグの Child Actor Component を使用します。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Test Preview")
    TMap<FName, TSubclassOf<ASkeletalMeshActor>> TestPreviewClasses;

    /** 試用ガジェットを表示するプレビュー用マテリアル。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Test Preview")
    TObjectPtr<UMaterialInterface> TestPreviewMaterial;

    /** 看板の文。{0}=解放状態、{1}=ガジェット名。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText GadgetLabelFormat=NSLOCTEXT("HubPortal", "GadgetLabelFormat", "{0}  {1}");

    /** 看板に出す解放状態（解放済み）。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText GadgetReadyText=NSLOCTEXT("HubPortal", "GadgetReady", "READY");

    /** 看板に出す解放状態（未解放）。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText GadgetLockedText=NSLOCTEXT("HubPortal", "GadgetLocked", "LOCKED");

    /** Test対象の案内。{0}=ガジェット名、{1}=Levelが無いときの補足（TestLevelMissingText。Levelがあれば空）。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText TestTargetFormat=NSLOCTEXT("HubPortal", "TestTarget", "TEST : {0}{1}");

    /** Test対象の専用Levelが無いときに、案内の後ろへ付ける補足。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText TestLevelMissingText=NSLOCTEXT("HubPortal", "TestLevelMissing", " - Level未登録");

    /** Test対象を選んでいないときの案内。 */
    UPROPERTY(EditDefaultsOnly, Category="Portal|Text")
    FText SelectTestTargetText=NSLOCTEXT("HubPortal", "SelectTestTarget", "SELECT GADGET TO TEST");

    /** 看板設定の不正（ID未設定・未登録ID・Label未設定・IDやLabelの重複）を列挙します。GIが無い場合は未登録IDを判定しません。 */
    static TArray<FString> FindGadgetLabelProblems(const TArray<FGadgetCollectionLabel>& Labels, const class UBoarGameInstance* GI);
#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
    /** 入力で選択された後、実際にTrigger内にいるローカルプレイヤーだけを返します。 */
    class ABoarPlayerController* GetInteractingPlayer(APlayerController* Controller) const;

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    friend class FBoarHubPortalGadgetLabelTest;

    UFUNCTION()
    void RefreshTestTarget();

    void RefreshTestPreview(FName GadgetId);
    /** このポータルからの遷移を要求済みか。 */
    bool bTravelRequested=false;
    void Activate(class ABoarPlayerController* Controller);

    UFUNCTION()
    void Enter(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,int32 BodyIndex,bool bSweep,const FHitResult& Hit);
};
