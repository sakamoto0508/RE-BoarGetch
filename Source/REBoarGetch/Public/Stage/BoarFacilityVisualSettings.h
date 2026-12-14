#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BoarFacilityVisualSettings.generated.h"

class UFacilitySignWidget;
class UMaterialInterface;
class UStaticMesh;

/** 施設Actorの生成時に使う既定アセット。変更は次回のエディタ起動時に反映する。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Boar Facility Visuals"))
class REBOARGETCH_API UBoarFacilityVisualSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** 施設サインと練習用モデルの既定メッシュ。 */
	UPROPERTY(Config, EditAnywhere, Category = "Shared")
	TSoftObjectPtr<UStaticMesh> DefaultShape;

	/** 施設サインの文字面を描画するWidget。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftClassPtr<UFacilitySignWidget> SignWidget;

	/** 施設サインの文字面。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftObjectPtr<UMaterialInterface> SignWidgetMaterial;

	/** 施設サインの背景。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftObjectPtr<UMaterialInterface> SignPanelMaterial;

	/** 施設サインの枠。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftObjectPtr<UMaterialInterface> SignFrameMaterial;

	/** 設備の待機中のライン。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftObjectPtr<UMaterialInterface> SignLineIdleMaterial;

	/** 設備の選択中のライン。 */
	UPROPERTY(Config, EditAnywhere, Category = "Sign")
	TSoftObjectPtr<UMaterialInterface> SignLineActiveMaterial;

	/** 試験場の的の通常色。 */
	UPROPERTY(Config, EditAnywhere, Category = "Practice")
	TSoftObjectPtr<UMaterialInterface> TargetIdle;

	/** 試験場の的の命中色。 */
	UPROPERTY(Config, EditAnywhere, Category = "Practice")
	TSoftObjectPtr<UMaterialInterface> TargetHit;

	/** 捕獲練習用の個体の表面。 */
	UPROPERTY(Config, EditAnywhere, Category = "Practice")
	TSoftObjectPtr<UMaterialInterface> PracticeBoar;
};
