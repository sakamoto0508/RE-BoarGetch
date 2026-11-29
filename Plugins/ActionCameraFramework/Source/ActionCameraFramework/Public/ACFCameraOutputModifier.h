#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "ACFCameraOutputModifier.generated.h"

class UACFCameraSubsystem;

/** ACF が PlayerCameraManager に足すカメラの Modifier の共通の配管。 */
UCLASS(Abstract, Transient)
class ACTIONCAMERAFRAMEWORK_API UACFCameraModifierBase : public UCameraModifier
{
	GENERATED_BODY()

public:
	void SetSubsystem(UACFCameraSubsystem* InSubsystem);
	UACFCameraSubsystem* GetSubsystem() const;
	APlayerCameraManager* GetOwningCameraManager() const { return CameraOwner; }

protected:
	/**
	 * いま PCM が更新している ViewTarget。APlayerCameraManager::UpdateViewTarget は ViewTarget の POV を参照のまま
	 * Modifier へ渡すので、アドレスの一致で正確に分かる（ViewTarget Blend 中は切替元と行き先で 1 回ずつ呼ばれる）。
	 * 分からない場合（PCM の派生クラスが別の POV を渡したなど）は null。
	 * ACF 自身の Modifier は UACFCameraSubsystem::BeginOutputForModifierPass（PCM の状態や
	 * FACFScopedOutputViewTarget からも判定する）を使う。これは派生クラス向けに残している。
	 */
	AActor* GetViewTargetBeingUpdated(const FMinimalViewInfo& POV) const;

protected:
	/** この Modifier が属するローカルプレイヤーのサブシステム。寿命は延ばさない。 */
	TWeakObjectPtr<UACFCameraSubsystem> Subsystem;
};

/**
 * 出力の処理: ACF が Unreal のカメラのパイプラインに自分のカメラを書く唯一の場所。
 *
 * ローカルプレイヤーの既存の APlayerCameraManager に追加する（PCM の派生クラスは要らない）。APlayerCameraManager::UpdateViewTarget は
 * ViewTarget の CalcCamera の後で ApplyCameraModifiers を呼ぶので、この Modifier は UE が使うはずだった姿勢を受け取り、サブシステムに
 * （1フレーム1回の）ACF の結果を求め、結果の Weight でその間をブレンドする。
 *
 * 既定の Priority は 64 なので、ACF は UCameraModifier_CameraShake（127）より前に動く: UE の Camera Shake は ACF のカメラの上でも
 * 働き続ける。64 より低い優先度の Modifier は ACF より前に動き、ACF の Weight が 1 の間は上書きされる。優先度を変えるには
 * Blueprint・C++ の派生クラスを作り、Project Settings > Plugins > Action Camera Framework で選ぶ。
 *
 * ModifyCamera は常に false を返すので、優先度の低い Modifier も動き続ける。
 */
UCLASS(Blueprintable, Transient)
class ACTIONCAMERAFRAMEWORK_API UACFCameraOutputModifier : public UACFCameraModifierBase
{
	GENERATED_BODY()

public:
	UACFCameraOutputModifier();

	//~ UCameraModifier
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;
};

/**
 * 最終の位置のガード（Priority 255。つまり Camera Shake を含む全ての標準の Modifier の後）。
 *
 * ACF の Collision ノードは ACF のカメラを制約するが、その後の2つの手順がまだ最終のカメラをジオメトリへ動かしうる: UE のカメラと
 * ACF のカメラの Weight のブレンド（2つの有効な位置の間の直線の補間は柱を横切ることがある）と、ACF の後で Camera Shake・他の
 * Modifier が足す位置のオフセット。ACF に影響があり、画面を握っているカメラに Collision ノードがある間、この Modifier はそのカメラの
 * ピボットから最終の位置まで同じ確認で Sweep し直し、そこまでに収める。状態を持たず（Damping なし）、位置だけ。Project Settings で
 * 無効にできる。
 */
UCLASS(Transient)
class ACTIONCAMERAFRAMEWORK_API UACFCameraCollisionGuardModifier : public UACFCameraModifierBase
{
	GENERATED_BODY()

public:
	UACFCameraCollisionGuardModifier();

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
};
