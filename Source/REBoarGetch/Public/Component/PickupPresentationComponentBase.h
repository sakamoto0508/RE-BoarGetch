#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PickupPresentationComponentBase.generated.h"

/** 取得判定を動かさず、子Meshの基準姿勢と演出の進行を管理します。 */
UCLASS(Abstract)
class REBOARGETCH_API UPickupPresentationComponentBase : public USceneComponent
{
	GENERATED_BODY()

protected:
	UPickupPresentationComponentBase();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 演出の段階。出現演出のないアイテムは待機から始めます。 */
	enum class EPhase : uint8 { Appear, Idle, Collect, Finished };
	/** 取得演出の二重開始と終了後の再生を防ぐ現在の段階。 */
	EPhase Phase = EPhase::Idle;
	/** 演出開始前の相対姿勢。差分の累積による位置ずれを防ぎます。 */
	FTransform BaseRelativeTransform;

	/** Tick可能な場合に限り取得演出に移ります。 */
	bool StartCollectPlayback();
	/** 中断時も含めて以後の更新を停止します。 */
	void StopPlayback();
	/** 初期姿勢に回転（度）、高さ（cm）、倍率を反映します。 */
	void ApplyVisualPose(float SpinDegrees, float Offset, float Scale);
	/** 微小な発光変化による描画更新を避け、更新時だけ前回値を書き換えます。 */
	static bool UpdateGlowValue(float Value, float& AppliedValue);

	/** 縮小時に向きを失わないための倍率の下限。 */
	static constexpr float MinVisibleScale = 0.001f;
};
