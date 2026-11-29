#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "ACFCameraTestShake.generated.h"

/**
 * テスト専用の Camera Shake: カメラのローカルの一定の位置のオフセット（既定は 60 cm 後ろ）で、無限。
 * ActionCameraFramework.Integration.ShakeVersusCollision が、カメラを決定的に壁の中へ押すために使う。UHT はビルドの構成ごとにクラスを
 * 外せないので、この小さなクラスはテストでないビルドにもある。クラスの選択肢には出さない。
 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UACFTestCameraShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

public:
	/** カメラのローカルの位置のオフセット（cm）。 */
	UPROPERTY()
	FVector LocalOffset = FVector(-60.f, 0.f, 0.f);

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override { OutInfo.Duration = FCameraShakeDuration::Infinite(); }
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override { bStopped = false; }
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override { OutResult.Location = LocalOffset; }
	// Blend Out は無い: （すぐではない）停止でもすぐに終わる。
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override { bStopped = true; }
	virtual bool IsFinishedImpl() const override { return bStopped; }

	/** 止められたか。 */
	bool bStopped = false;
};

/** UACFTestCameraShakePattern を再生する、テスト専用の Camera Shake のクラス。 */
UCLASS(NotBlueprintable, HideDropdown)
class UACFTestCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UACFTestCameraShake(const FObjectInitializer& ObjectInitializer)
		: Super(ObjectInitializer)
	{
		SetRootShakePattern(ObjectInitializer.CreateDefaultSubobject<UACFTestCameraShakePattern>(this, TEXT("Pattern")));
	}
};
