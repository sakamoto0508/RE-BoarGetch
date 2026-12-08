#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoarArchiveDisplay.generated.h"

/** 確定済みの展示枠から外観を更新した後、連動するサインなどに通知する。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnArchiveDisplayRefreshed);

/** 展示Visualのみ。AI・移動・HP・捕獲・Save更新は持ちません。 */
UCLASS(Blueprintable)
class REBOARGETCH_API ABoarArchiveDisplay : public AActor
{
	GENERATED_BODY()

public:
	ABoarArchiveDisplay();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	/** 展示部品の取り付け基準となるルート。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<USceneComponent> SceneRoot;
	/** 保存済みの個体に合わせて外観を切り替えるメッシュ。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<class USkeletalMeshComponent> BoarVisual;
	/** Saveの展示枠。左から0始まりで、UBoarSaveGame::ArchiveDisplaySlotCount未満です（ClampMaxはmeta指定のため直書き）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Archive", meta=(ClampMin="0", ClampMax="2"))
	int32 SlotIndex = 0;
	/** BoarVisualだけのYaw回転速度。12度/秒なら30秒で一周します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Archive", meta=(Units="deg/s"))
	float RotationSpeed = 12.f;
	/** 旧設定です。GameInstanceのStageCatalogが未設定の間だけ使います。設定後は空にしてください。 */
	UPROPERTY(EditAnywhere, Category="Archive")
	TArray<TObjectPtr<class UStageConfig>> StageCatalog;
	/** 本編Visualを取得できない場合のEditor表示用Mesh。Runtimeの未捕獲枠は埋めません。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual")
	TObjectPtr<class USkeletalMesh> PreviewMesh;
	/** Editorプレビュー用のMaterial。Runtimeでは本編Boar Class側のMaterialを優先し、未設定スロットの補完だけに使います。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual")
	TArray<TObjectPtr<class UMaterialInterface>> VisualMaterials;
	/** Idleだけをループ再生します。未設定なら静止Pose。歩行・攻撃AnimBPは使いません。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual")
	TObjectPtr<class UAnimSequence> IdleAnimation;
	/** 展示する個体メッシュの拡大率。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual", meta=(ClampMin="0.01"))
	float DisplayScale = .82f;
	/** 展示メッシュの相対オフセット。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual")
	FVector VisualOffset = FVector::ZeroVector;
	/** 配置確認用のBoar表示。Editor専用で、Play開始後はSaveから展示対象を決めます。 */
	UPROPERTY(EditAnywhere, Category="Archive|Visual")
	bool bPreviewInEditor = true;
	/** 展示内容を更新した直後に通知します。名札などの表示側が購読します。 */
	UPROPERTY(BlueprintAssignable, Category="Archive")
	FOnArchiveDisplayRefreshed OnDisplayRefreshed;
	/** 展示中個体の図鑑名。空き枠や図鑑名が未登録の場合は空です。 */
	UFUNCTION(BlueprintPure, Category="Archive")
	FText GetDisplayedBoarName() const { return DisplayedBoarName; }

	UFUNCTION(BlueprintPure, Category="Archive")
	bool HasSpecimen() const { return bHasSpecimen; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void RefreshDisplay();
	void ConfigureVisual(USkeletalMesh* Mesh, const TArray<UMaterialInterface*>& Materials, UAnimSequence* Idle);
	/** 現在展示している個体の表示名。 */
	FText DisplayedBoarName;
	/** この枠に表示可能な個体が入っているか。 */
	bool bHasSpecimen = false;
};
