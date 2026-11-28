#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "ACFCameraNode.h"
#include "ACFCameraTypes.h"
#include "Effects/ACFCameraEffectTypes.h"

class UCanvas;
class UWorld;

/**
 * ACF のデバッグの表示（Shipping からは外す。ACF.Debug.Draw > 0 でない限り負荷は無い）。
 *   ACF.Debug.Draw 1 : ワールド（対象、予測、ピボット、Collision の Sweep・当たり、カメラ）
 *   ACF.Debug.Draw 2 : ワールド + 画面（Dead / Soft Zone、画面上の対象、軌道・状態の文字）
 */
namespace ACFCameraDebug
{
	bool IsWorldDrawEnabled();
	bool IsScreenDrawEnabled();
	void DrawWorld(UWorld* World, const FACFCameraRigDebug& Debug, const FACFCameraEvaluationResult& Result, const FACFCameraSolverReport& Solver);
	void DrawCanvas(UCanvas* Canvas, const FACFCameraRigDebug& Debug, const FACFCameraEvaluationResult& Result, const FACFCameraSolverReport& Solver, const TArray<FACFCameraEffectInfo>& Effects, const TArray<FString>& ExtraLines);
}

#endif
