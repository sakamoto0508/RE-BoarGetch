#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Presentation/HealPickupMotion.h"
#include "HealPickupPresentationComponent.generated.h"

class UMaterialInstanceDynamic;
class UNiagaraSystem;
class USoundBase;

/**
 * 回復アイテムの見た目の出現（ポンと飛び出す）・待機（浮遊・回転・発光の脈動）・取得（吸い込み）と、
 * 取得したプレイヤーの足元の回復VFXを担当します（演出のみ）。
 * 見た目のMeshを子にするSceneComponentで、自身のTransformだけを動かします。取得判定（AHealPickup::PickupCollision）は動かしません。
 * 回復の成否・二重取得の防止はAHealPickupが確定し、回復が成立した時だけBeginCollectで呼ばれます。
 * 吸い込みを終えたら所有ActorをDestroyします。表示中だけTickし、Pause中はTickも止まります。
 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UHealPickupPresentationComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UHealPickupPresentationComponent();

	/**
	 * 回復が成立した直後にAHealPickupから呼ばれ、CollectTargetへ吸い込まれる演出を始めます。
	 * 演出を進められる（Tickが動く）時はtrueを返し、終了時に所有ActorをDestroyします。
	 * falseの時は演出を出さず、所有Actorの破棄は呼び出し側に任せます（回復VFXだけはその場で出します）。
	 */
	bool BeginCollect(AActor* CollectTarget);

	/** 吸い込みを終えて所有ActorをDestroyするまでの時間（秒、ゲーム時間）。呼び出し側の安全策（寿命）に使います。 */
	float GetCollectDuration() const { return CollectMotion.Duration; }

	/** 吸い込みの途中か。 */
	UFUNCTION(BlueprintPure, Category = "HealPickup")
	bool IsPlayingCollect() const { return bPlayingCollect; }

	/** 出現時のポンと飛び出す動き。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Appear")
	FHealPickupAppearMotion AppearMotion;

	/** 出現時に1回だけ鳴らす小さな電子音（BoarAudioManagerSubsystem経由）。未設定なら鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Appear")
	TObjectPtr<USoundBase> AppearSound;

	/** 待機中の回転・浮遊・発光の脈動。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Idle")
	FHealPickupIdleMotion IdleMotion;

	/** 発光させる子Meshのマテリアルスロット名。このスロットだけを動的マテリアルにして発光を脈打たせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Idle")
	FName GlowSlotName = TEXT("Glow");

	/** 発光の強さのマテリアルパラメータ名（M_RecoveryBatteryCell の EmissiveStrength）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Idle")
	FName GlowParameterName = TEXT("EmissiveStrength");

	/** 基準の発光に掛ける倍率。MI側の値（MI_RecoveryBatteryCell_Glow）を変えずに全体の明るさを調整します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Idle", meta = (ClampMin = "0.0"))
	float GlowIntensityScale = 1.0f;

	/** 取得時の吸い込み。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Collect")
	FHealPickupCollectMotion CollectMotion;

	/** 吸い込み先の、取得したActorの原点（Capsuleの中心）からの高さ（cm）。胸元に合わせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Collect", meta = (Units = "cm"))
	float CollectTargetHeight = 15.0f;

	/** 吸い込み終わりに取得したActorの足元へ出す回復VFX（NS_HealPickupRestore）。未設定ならVFXだけを省きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore")
	TObjectPtr<UNiagaraSystem> RestoreEffect;

	/** 回復VFXのリングと粒子の寿命（秒）。1回復なので短く控えめにします。NiagaraのUser.Durationへ渡します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore", meta = (ClampMin = "0.05", Units = "s"))
	float RestoreDuration = 0.35f;

	/** 回復VFXの広がりの基準半径（cm）。リングと粒子の出る範囲です。NiagaraのUser.FrameHalfExtentへ渡します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore", meta = (ClampMin = "1.0", Units = "cm"))
	float RestoreRadius = 34.0f;

	/** 足元から立ち上る小さな光の粒の数。NiagaraのUser.SparkleCountへ渡します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore", meta = (ClampMin = "0"))
	int32 RestoreSparkleCount = 10;

	/** 回復VFXのリングの色（Linear）。シアン寄りのグリーン。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore")
	FLinearColor RestoreRingColor = FLinearColor(0.25f, 1.0f, 0.6f);

	/** 回復VFXの光の粒の色（Linear）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HealPickup|Restore")
	FLinearColor RestoreSparkleColor = FLinearColor(0.45f, 1.0f, 0.7f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Automation Test（HealPickupTests.cpp）がTickを直接進めて演出を確かめるためだけに内部を開きます。 */
	friend struct FHealPickupPresentationTestAccess;

	/** 演出の段階。 */
	enum class EPhase : uint8 { Appear, Idle, Collect, Finished };

	/** 相対Transformと発光を当てます。BeginPlay時の相対Transformに対するOffsetなので位置はずれません。 */
	void ApplyRelativePose(float Offset, float Scale, float GlowScale);

	/** 子Meshの発光スロットへ発光の強さを渡します。値が変わった時だけ更新します。 */
	void ApplyGlow(float GlowScale);

	/** 吸い込み先（World、cm）。対象が消えていれば最後に分かった位置を使います。 */
	FVector GetCollectTargetLocation();

	/** 取得した対象の足元へ回復VFXを1回だけ出します。 */
	void SpawnRestoreEffect();

	/** 吸い込みを終え、回復VFXを出して所有ActorをDestroyします。何度呼んでも安全です。 */
	void FinishCollect();

	/** 現在の段階。 */
	EPhase Phase = EPhase::Appear;

	/** BeginPlay時の相対Transform（出現・浮遊・回転の基準）。 */
	FTransform BaseRelativeTransform;

	/** 待機中の位相。出現中も回転だけは進めます。 */
	FHealPickupIdleState IdleState;

	/** 出現または取得成立からの経過時間（秒）。Tickでだけ進むので、Pause中は止まります。 */
	float PhaseElapsed = 0.f;

	/** 吸い込みの始点（World、cm）。 */
	FVector CollectStartLocation = FVector::ZeroVector;

	/** 吸い込みの始点での大きさ（出現の途中で取られた時に跳ねないようにするため）。 */
	float CollectStartScale = 1.f;

	/** 吸い込み先の対象。寿命は延ばさず、消えていたら最後の位置へ吸い込みます。 */
	TWeakObjectPtr<AActor> CollectTarget;

	/** 対象が最後に有効だった時の吸い込み先（World、cm）。 */
	FVector LastCollectTargetLocation = FVector::ZeroVector;

	/** 対象が最後に有効だった時の足元（World、cm）。回復VFXの位置です。 */
	FVector LastRestoreLocation = FVector::ZeroVector;

	/** 回復VFXを出したか（1回だけ出すため）。 */
	bool bRestoreSpawned = false;

	/** 吸い込みの途中か。 */
	bool bPlayingCollect = false;

	/** 子Meshの発光スロットの動的マテリアル。子Meshが持つので、ここでは寿命を延ばしません。 */
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> GlowMaterials;

	/** 発光スロットの基準の強さ（MIの値×GlowIntensityScale）。GlowMaterialsと同じ順。 */
	TArray<float> BaseGlowValues;

	/** 直近に渡した発光の倍率。 */
	float AppliedGlowScale = -1.f;
};
