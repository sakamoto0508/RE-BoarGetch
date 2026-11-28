#include "ACFSequencerTestCameraManager.h"
#include "ACFCameraSubsystem.h"

int32 AACFSequencerTestCameraManager::UpdateDepth = 0;

void AACFSequencerTestCameraManager::ApplyCameraModifiers(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (PassFrame != GFrameCounter)
	{
		PassFrame = GFrameCounter;
		PassesThisFrame = 0;
	}
	++PassesThisFrame;

	if (Mode == EACFTestPovMode::Standard)
	{
		Super::ApplyCameraModifiers(DeltaTime, InOutPOV); // 基底クラスと同じく、POV は参照で渡す
		return;
	}

	// Modifier はコピーしか見ない（ACF はアドレスを ViewTarget.POV / PendingViewTarget.POV と照合できない）。
	AActor* PassViewTarget = &InOutPOV == &PendingViewTarget.POV ? PendingViewTarget.Target.Get() : ViewTarget.Target.Get();
	FMinimalViewInfo Copy = InOutPOV;
	if (Mode == EACFTestPovMode::CopyWithExplicitViewTarget)
	{
		FACFScopedOutputViewTarget Scope(this, PassViewTarget); // このような PlayerCameraManager のための連携の API
		Super::ApplyCameraModifiers(DeltaTime, Copy);
	}
	else
	{
		Super::ApplyCameraModifiers(DeltaTime, Copy);
	}
	InOutPOV = Copy;
}

void AACFSequencerTestCameraManager::SetViewTarget(AActor* NewViewTarget, FViewTargetTransitionParams TransitionParams)
{
	if (Mode == EACFTestPovMode::CopySingleView)
	{
		// AGameplayCamerasPlayerCameraManager と同じく、PendingViewTarget は使わない。
		TransitionParams = FViewTargetTransitionParams();
	}
	Super::SetViewTarget(NewViewTarget, TransitionParams);
}

void AACFSequencerTestCameraManager::UpdateCamera(float DeltaTime)
{
	++UpdateDepth;
	if (PreUpdate)
	{
		TFunction<void()> Hook = MoveTemp(PreUpdate); // 1回だけ
		PreUpdate.Reset();
		Hook();
	}
	Super::UpdateCamera(DeltaTime);
	--UpdateDepth;
}
