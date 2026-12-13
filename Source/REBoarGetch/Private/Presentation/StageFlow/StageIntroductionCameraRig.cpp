#include "Presentation/StageFlow/StageIntroductionCameraRig.h"

#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Presentation/StageFlow/StageIntroductionTimeline.h"

AStageIntroductionCameraRig::AStageIntroductionCameraRig()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	GetRootComponent()->SetMobility(EComponentMobility::Static);

#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(GetRootComponent());
		Sprite->bIsScreenSizeScaled = true;
	}
#endif
}

TArray<float> AStageIntroductionCameraRig::GetLandmarkDurations() const
{
	TArray<float> Durations;
	Durations.Reserve(LandmarkShots.Num());

	for (const FStageIntroductionCameraShot& Shot : LandmarkShots)
		Durations.Add(Shot.Duration);

	return Durations;
}

bool AStageIntroductionCameraRig::EvaluateShot(EStageIntroductionPhase Phase, int32 ShotIndex, float Alpha,
	FStageIntroductionCameraPose& OutPose) const
{
	const FStageIntroductionCameraShot* Shot = nullptr;

	if (Phase == EStageIntroductionPhase::Overview)
		Shot = &OverviewShot;
	else if (Phase == EStageIntroductionPhase::Landmark && LandmarkShots.IsValidIndex(ShotIndex))
		Shot = &LandmarkShots[ShotIndex];

	if (!Shot)
		return false;

	OutPose = EvaluateShotWorld(*Shot, GetActorTransform(), Alpha);
	return true;
}

FStageIntroductionCameraPose AStageIntroductionCameraRig::EvaluateShotWorld(const FStageIntroductionCameraShot& Shot,
	const FTransform& RigTransform, float Alpha)
{
	const float A = FStageIntroductionTimeline::EaseShotAlpha(Alpha, Shot.MotionCurve);
	const FVector Location = RigTransform.TransformPosition(FMath::Lerp(Shot.StartLocation, Shot.EndLocation, A));
	const FVector LookAt = RigTransform.TransformPosition(FMath::Lerp(Shot.StartLookAt, Shot.EndLookAt, A));

	FStageIntroductionCameraPose Pose;
	Pose.Location = Location;
	// 注視点と位置が重なった設定でも向きが不定にならないよう、その場合はRigの前方を向く。
	const FVector Direction = LookAt - Location;
	Pose.Rotation = Direction.IsNearlyZero() ? RigTransform.Rotator() : Direction.Rotation();
	Pose.FOV = FMath::Lerp(Shot.StartFOV, Shot.EndFOV, A);
	return Pose;
}
