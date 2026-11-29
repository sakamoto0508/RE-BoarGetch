#pragma once

#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "ACFCameraEffectStack.generated.h"

class UACFCameraEffect;
class UACFCameraEffectPreset;

/** 再生したプリセットの層1つ（UACFCameraEffect 1つ）の実行時の状態。 */
USTRUCT()
struct FACFCameraEffectLayerInstance
{
	GENERATED_BODY()

	/** この層のエフェクト（プリセットのサブオブジェクトで、共有され、変わらない）。 */
	UPROPERTY()
	TObjectPtr<const UACFCameraEffect> Effect = nullptr;

	/** エフェクトの再生ごとの状態（Shake のインスタンス、反動のばらつき、動きの履歴など）。 */
	UPROPERTY()
	FInstancedStruct State;

	/** 層が始まってからの秒数。 */
	float Time = 0.f;
	/** 層が始まったか。 */
	bool bStarted = false;
	/** Release 中か。 */
	bool bReleasing = false;
	/** Release を始めた時刻（層の秒数）。 */
	float ReleaseStart = 0.f;
	/** Release を始めたときの強さ。 */
	float ReleaseFrom = 1.f;
	/** 層が終わったか。 */
	bool bFinished = false;

	/** このフレームの素の出力。 */
	FACFCameraEffectOutput Output;
	/** このフレームの最終の Weight（エンベロープ x Weight x 倍率 x 減衰 x カーブ）。 */
	float FinalWeight = 0.f;
};

/** 再生したエフェクトのプリセット1つ（ハンドル1つ）の実行時の状態。全ての層が終わると外す（状態も解放する）。 */
USTRUCT()
struct FACFCameraEffectInstance
{
	GENERATED_BODY()

	/** このエフェクトのハンドル。 */
	FACFCameraEffectHandle Handle;

	/** 再生したプリセット（共有され、変わらない）。 */
	UPROPERTY()
	TObjectPtr<const UACFCameraEffectPreset> Preset = nullptr;

	/** 再生ごとのパラメータ。 */
	UPROPERTY()
	FACFCameraEffectParams Params;

	/** 層ごとの状態。 */
	UPROPERTY()
	TArray<FACFCameraEffectLayerInstance> Layers;

	/** 最後に分かっている発生源の位置（ワールド座標）。 */
	FVector LastSourceLocation = FVector::ZeroVector;
	/** LastSourceLocation があるか。 */
	bool bHasLastSource = false;
	/** 追加の順番（Override の同点を決める）。 */
	uint64 Sequence = 0;
	/** Instigator が渡されたか（破棄を検出するため）。 */
	bool bTracksInstigator = false;
	/** 止めている途中か。 */
	bool bStopping = false;
};

/**
 * 1人のローカルプレイヤーの、動いているカメラのエフェクト（Director が持つ）。
 *
 * パイプラインでの位置（README の Architecture を参照）:
 *   Rig -> 要求のブレンド -> Evaluate + ApplyPreCollision（位置）-> Collision -> ApplyPostCollision（回転、FOV）
 * Evaluate は1フレームに1回時間を進める（Director のフレームのガードの中で動く）。
 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraEffectStack
{
	GENERATED_BODY()

	/** null・空のプリセットなら無効なハンドル（と警告）。 */
	FACFCameraEffectHandle Play(const UACFCameraEffectPreset* Preset, const FACFCameraEffectParams& Params);

	/** エフェクト1つを解放（またはカット）する。分からない・既に終わったハンドルなら false。 */
	bool Stop(FACFCameraEffectHandle Handle, bool bImmediate);
	void StopAll(bool bImmediate);

	bool IsActive(FACFCameraEffectHandle Handle) const;
	int32 Num() const { return Instances.Num(); }
	void GetInfos(TArray<FACFCameraEffectInfo>& Out) const;

	/** 全ての層を進め、Camera（エフェクトを掛ける姿勢）に対する出力を計算する。 */
	void Evaluate(const FACFCameraEvaluationContext& Context, const FACFCameraPose& Camera);

	/** 位置の成分（Collision の前）。Camera は Evaluate に渡したのと同じ姿勢。 */
	void ApplyPreCollision(FACFCameraPose& InOutPose, const FACFCameraPose& Camera) const;

	/** 回転 + FOV の成分（Collision の後）。FOV の層が動いているとき、FOV は [FovMin, FovMax] に収める。 */
	void ApplyPostCollision(FACFCameraPose& InOutPose, float FovMin, float FovMax) const;

private:
	void EndLayer(FACFCameraEffectLayerInstance& Layer);

	/** 動いているエフェクト。 */
	UPROPERTY()
	TArray<FACFCameraEffectInstance> Instances;

	/** 次に振る追加の順番。 */
	uint64 NextSequence = 0;
};
