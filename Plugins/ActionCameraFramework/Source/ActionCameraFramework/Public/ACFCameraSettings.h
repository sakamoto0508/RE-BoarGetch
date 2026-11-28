#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ACFCameraSettings.generated.h"

class UACFCameraOutputModifier;

/** Project Settings > Plugins > Action Camera Framework. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Action Camera Framework"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UACFCameraSettings();

	/**
	 * 各ローカルプレイヤーの PlayerCameraManager に追加する Modifier のクラス。他のカメラの Modifier に対する Priority を変えるには
	 * UACFCameraOutputModifier の派生クラスを作る。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Output")
	TSoftClassPtr<UACFCameraOutputModifier> OutputModifierClass;

	/**
	 * UE のカメラとの Weight のブレンドの後、Camera Shake・他の Modifier の後で、画面を握っているカメラの Collision の制約を最終の
	 * カメラの位置に適用し直す（Priority 255 の Modifier を足す）。補間と Shake のオフセットがカメラを壁へ押し込まないようにする。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Output")
	bool bEnableOutputCollisionGuard = true;

	/** カメラのエフェクトが FOV を押し出せない範囲の下限（既に範囲の外にある元の FOV はそのまま）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Effects", meta = (ClampMin = "1.0", ClampMax = "170.0", Units = deg))
	float EffectFovMin = 20.f;

	/** カメラのエフェクトが FOV を押し出せない範囲の上限。 */
	UPROPERTY(Config, EditAnywhere, Category = "Effects", meta = (ClampMin = "1.0", ClampMax = "170.0", Units = deg))
	float EffectFovMax = 130.f;

	/** プリセットを渡さないときに Play ACF Camera Impulse が使うプリセット（空なら組み込みの既定）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Effects")
	TSoftObjectPtr<class UACFCameraEffectPreset> DefaultImpulsePreset;

	/** プリセットを渡さないときに Play ACF Camera Recoil が使うプリセット（空なら組み込みの既定）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Effects")
	TSoftObjectPtr<class UACFCameraEffectPreset> DefaultRecoilPreset;

	/** 要求の追加・解放・トランジションをログに出す（LogActionCamera。それ以外は Verbose）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Debug")
	bool bLogRequests = false;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	TSubclassOf<UACFCameraOutputModifier> ResolveOutputModifierClass() const;
};
