#include "ACFCameraOutputModifier.h"
#include "ACFCameraSubsystem.h"
#include "ACFCameraHealth.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"

UACFCameraOutputModifier::UACFCameraOutputModifier()
{
	// UCameraModifier_CameraShake（既定 127）より前。UE の Shake が ACF の上に重なるように。
	Priority = 64;
}

void UACFCameraModifierBase::SetSubsystem(UACFCameraSubsystem* InSubsystem)
{
	Subsystem = InSubsystem;
}

UACFCameraSubsystem* UACFCameraModifierBase::GetSubsystem() const
{
	return Subsystem.Get();
}

AActor* UACFCameraModifierBase::GetViewTargetBeingUpdated(const FMinimalViewInfo& POV) const
{
	if (CameraOwner)
	{
		if (&POV == &CameraOwner->PendingViewTarget.POV)
		{
			return CameraOwner->PendingViewTarget.Target;
		}
		if (&POV == &CameraOwner->ViewTarget.POV)
		{
			return CameraOwner->ViewTarget.Target;
		}
	}
	return nullptr;
}

bool UACFCameraOutputModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	// あえて Super を呼ばない: 基底クラスは呼ばれるたびに自分の Alpha を DeltaTime だけ進め、PCM は ViewTarget のブレンド中は
	// 1フレームに2回 Modifier を呼ぶ。ACF の Weight は、1フレームに1回評価する Director から来る。
	UACFCameraSubsystem* OwnerSubsystem = Subsystem.Get();
	if (!OwnerSubsystem)
	{
		return false;
	}

	// 外部 ViewTarget（Sequencer のカメラなど）には何も書かない。評価もしない:
	// 同じフレームにゲームプレイ側の ViewTarget が更新されればそこで、されなければカメラ更新後の裏評価で 1 回だけ進む。
	// POV がコピーの PCM でも、PCM の状態から ViewTarget を判定する（判定できない場合は外部カメラを守る）。
	if (!OwnerSubsystem->BeginOutputForModifierPass(CameraOwner, InOutPOV, DeltaTime))
	{
		return false;
	}

	// 7段目: 出力。
	const FACFCameraEvaluationResult& Result = OwnerSubsystem->EvaluateForOutput(DeltaTime, InOutPOV);
	// Director は影響がある間は必ず有効な姿勢を保証する。ACF が UE に書く場所で、もう一度確かめる。
	if (!Result.HasInfluence() || !ACFCameraValidation::IsValidPose(Result.Pose))
	{
		return false;
	}

	OwnerSubsystem->NoteOutputWritten();
	const FACFCameraPose& Pose = Result.Pose;
	const bool bUpstreamValid = ACFCameraValidation::IsFinite(InOutPOV.Location) && ACFCameraValidation::IsFinite(InOutPOV.Rotation)
		&& ACFCameraValidation::IsValidFov(InOutPOV.FOV);
	if (!bUpstreamValid && Result.Weight < 1.f)
	{
		// この（外部ではない）ViewTarget のために UE が ACF に渡した姿勢が無効: 途中のブレンドがそれを画面に運んでしまう。
		OwnerSubsystem->NoteInvalidOutputUpstream();
	}
	if (Result.Weight >= 1.f || !bUpstreamValid)
	{
		InOutPOV.Location = Pose.Location;
		InOutPOV.Rotation = Pose.Rotation;
		InOutPOV.FOV = Pose.FieldOfView;
	}
	else
	{
		const float W = Result.Weight;
		InOutPOV.Location = FMath::Lerp(InOutPOV.Location, Pose.Location, W);
		InOutPOV.Rotation = FQuat::Slerp(InOutPOV.Rotation.Quaternion(), Pose.Rotation.Quaternion(), W).Rotator();
		InOutPOV.FOV = FMath::Lerp(InOutPOV.FOV, Pose.FieldOfView, W);
	}

	// 優先度の低い Modifier（Camera Shake など）を後で動かす。
	return false;
}

void UACFCameraOutputModifier::DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos)
{
	// 「showdebug camera」で表示される（APlayerCameraManager::DisplayDebug が Modifier を並べる）。
	const UACFCameraSubsystem* OwnerSubsystem = Subsystem.Get();
	if (!Canvas || !OwnerSubsystem)
	{
		return;
	}
	const FACFCameraEvaluationResult Result = OwnerSubsystem->GetLastEvaluationResult();
	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetDrawColor(FColor::Cyan);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   ACF active=%s requests=%d weight=%.3f (request %.3f, suppressed=%d, bypassed=%d) blending=%d alpha=%.3f"),
		*Result.ActiveRequest.ToString(), Result.NumRequests, Result.Weight, Result.RequestWeight, Result.bOutputSuppressed ? 1 : 0, Result.bOutputBypassed ? 1 : 0, Result.bIsBlending ? 1 : 0, Result.BlendAlpha));
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   ACF pose loc=%s rot=%s fov=%.2f"),
		*Result.Pose.Location.ToCompactString(), *Result.Pose.Rotation.ToCompactString(), Result.Pose.FieldOfView));
	const FACFCameraOutputDiagnostics Diagnostics = OwnerSubsystem->GetOutputDiagnostics();
	DisplayDebugManager.SetDrawColor(Diagnostics.UnresolvedPasses > 0 ? FColor::Orange : FColor::Cyan);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   ACF output: view target by %s, passes %d, writes %d, POV copied %d, unresolved passes %d"),
		*StaticEnum<EACFViewTargetResolution>()->GetNameStringByValue(static_cast<int64>(Diagnostics.LastResolution)), Diagnostics.Passes, Diagnostics.Writes,
		Diagnostics.bPOVCopied ? 1 : 0, Diagnostics.UnresolvedPasses));
	const FACFCameraHealthDiagnostics Health = OwnerSubsystem->GetHealthDiagnostics();
	if (Health.TotalIssues > 0)
	{
		DisplayDebugManager.SetDrawColor(FColor::Orange);
		DisplayDebugManager.DrawString(FString::Printf(TEXT("   ACF health: %d issues (targets %d, delta %d, upstream %d, inputs %d, nodes %d, effects %d, final %d). Last: %s"),
			Health.TotalIssues, Health.InvalidTargets, Health.InvalidDeltaTimes, Health.InvalidUpstreamPoses, Health.RejectedInputs, Health.InvalidNodeOutputs,
			Health.InvalidEffectOutputs, Health.InvalidFinalPoses, *Health.LastIssue));
	}
}

// -------------------------------------------------------------------------------------------------

UACFCameraCollisionGuardModifier::UACFCameraCollisionGuardModifier()
{
	// 標準の Modifier の最後（UCameraModifier_CameraShake は 127）。後で同じ優先度で追加された Modifier は、これより前に入る
	// （APlayerCameraManager::AddCameraModifierToList）。
	Priority = 255;
}

bool UACFCameraCollisionGuardModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	UACFCameraSubsystem* OwnerSubsystem = Subsystem.Get();
	if (OwnerSubsystem && OwnerSubsystem->ShouldGuardModifierPass(CameraOwner, InOutPOV))
	{
		OwnerSubsystem->ApplyOutputCollisionGuard(InOutPOV.Location);
	}
	return false;
}
