#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"
#include "StageIntroductionCameraRig.generated.h"

class UBillboardComponent;

/** ワールド座標へ直したカットのカメラ姿勢。 */
struct REBOARGETCH_API FStageIntroductionCameraPose
{
	/** カメラ位置（ワールド、cm）。 */
	FVector Location = FVector::ZeroVector;
	/** カメラの向き（注視点へ向けたもの）。 */
	FRotator Rotation = FRotator::ZeroRotator;
	/** 水平FOV（度）。 */
	float FOV = 70.f;
};

// ステージ開始演出のカメラ配置をStageのMapごとに持つActorです。各カットの位置と注視点はこのActorのローカル座標で、
// Viewportの菱形ウィジェットで動かせます（Actorごと移動すれば全カットが付いてきます）。
// StageConfig（永続DataAsset）にMap上の座標・Actor参照を持たせないため、カメラ配置はMapに置いたこのActorが持ちます。
// 演出側（Director）はWorldから最初の1つを探して読み取るだけで、このActorは実行時に何も更新しません。
// Mapに無い場合、演出は全景・特徴的な場所を省き、転送とTPS復帰だけを再生します。
/** ステージ開始演出の全景・特徴的な場所のカメラ配置。 */
UCLASS(HideCategories = (Rendering, Physics, Collision, Input, HLOD, Cooking, Replication, Networking, LevelInstance, DataLayers, WorldPartition))
class REBOARGETCH_API AStageIntroductionCameraRig : public AActor
{
	GENERATED_BODY()

public:
	AStageIntroductionCameraRig();

	/** ステージ全景のカット（演出の最初の1カット）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage Introduction")
	FStageIntroductionCameraShot OverviewShot;

	/** 特徴的な場所のカットイン（先頭から最大2カット）。実在するランドマークだけを登録してください。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage Introduction")
	TArray<FStageIntroductionCameraShot> LandmarkShots;

	/** 全景カットの長さ（秒）。 */
	float GetOverviewDuration() const { return OverviewShot.Duration; }

	/** 特徴的な場所の各カットの長さ（秒）を登録順に返します。 */
	TArray<float> GetLandmarkDurations() const;

	/**
	 * 全景（ShotIndex無視）または特徴的な場所（LandmarkShots[ShotIndex]）の、進みAlpha（0～1）でのカメラ姿勢を返します。
	 * カットのMotionCurveを適用し、位置・注視点・FOVを同じ進みで補間します。範囲外のShotIndexはfalseです。
	 */
	bool EvaluateShot(EStageIntroductionPhase Phase, int32 ShotIndex, float Alpha, FStageIntroductionCameraPose& OutPose) const;

	/** ローカル座標のカットを、Actorの現在のTransformでワールドの姿勢にします（Automation Testからも使います）。 */
	static FStageIntroductionCameraPose EvaluateShotWorld(const FStageIntroductionCameraShot& Shot, const FTransform& RigTransform, float Alpha);

private:
#if WITH_EDITORONLY_DATA
	/** EditorでRigを選びやすくするアイコン（ゲーム中は表示しません）。 */
	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;
#endif
};
