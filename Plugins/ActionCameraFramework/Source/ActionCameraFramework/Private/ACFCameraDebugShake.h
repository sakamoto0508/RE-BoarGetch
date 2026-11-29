#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "ACFCameraDebugShake.generated.h"

/**
 * 「ACF.Sample.Shake」が使うデバッグ・サンプル用の Camera Shake: 目に見える位置 + Roll の振動（2秒でフェードアウト）で、UE の
 * Camera Shake が ACF の Collision と出力のガードとどう関わるかを確かめる。ゲームプレイ用ではなく、クラスの選択肢には出さない。
 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UACFDebugCameraShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

public:
	/** カメラのローカルの振幅（cm）。X = 前後、Y = 横、Z = 上下。 */
	UPROPERTY()
	FVector LocationAmplitude = FVector(50.f, 30.f, 20.f);

	/** Roll の振幅（degree）。 */
	UPROPERTY()
	float RollAmplitude = 4.f;

	/** 1秒あたりの振動の回数。 */
	UPROPERTY()
	float Frequency = 5.f;

	/** 揺れの長さ（秒）。 */
	UPROPERTY()
	float Duration = 2.f;

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override { OutInfo.Duration = FCameraShakeDuration(Duration); }
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override { Elapsed = 0.f; }
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override
	{
		Elapsed += Params.DeltaTime;
		const float Fade = FMath::Clamp(1.f - Elapsed / FMath::Max(Duration, 0.01f), 0.f, 1.f);
		const float Phase = 2.f * UE_PI * Frequency * Elapsed;
		OutResult.Location = FVector(FMath::Sin(Phase) * LocationAmplitude.X, FMath::Sin(Phase * 1.3f) * LocationAmplitude.Y, FMath::Sin(Phase * 0.7f) * LocationAmplitude.Z) * Fade;
		OutResult.Rotation = FRotator(0.f, 0.f, FMath::Sin(Phase) * RollAmplitude * Fade);
	}
	// 「Stop ACF Camera Effect」（すぐではない）で、このサンプルの Shake はすぐに終わる（Blend Out が無いため）。
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override { Elapsed = Duration; }
	virtual bool IsFinishedImpl() const override { return Elapsed >= Duration; }

	/** 揺れ始めてからの秒数。 */
	float Elapsed = 0.f;
};

/** UACFDebugCameraShakePattern を再生する、デバッグ用の Camera Shake のクラス。 */
UCLASS(NotBlueprintable, HideDropdown)
class UACFDebugCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UACFDebugCameraShake(const FObjectInitializer& ObjectInitializer)
		: Super(ObjectInitializer)
	{
		SetRootShakePattern(ObjectInitializer.CreateDefaultSubobject<UACFDebugCameraShakePattern>(this, TEXT("Pattern")));
	}
};
