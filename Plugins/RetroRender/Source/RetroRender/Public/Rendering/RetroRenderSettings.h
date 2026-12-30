#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Rendering/RetroRenderTypes.h"
#include "Materials/MaterialParameterCollection.h"
#include "RetroRenderSettings.generated.h"

/**
 * Project Settings > Plugins > Retro Render の設定。Config/DefaultGame.ini に保存する。
 * 既定値は全て「何もしない」。Pluginを有効にしただけでは、プロジェクトの描画は変わらない。
 */
UCLASS(config=Game, defaultconfig, meta=(DisplayName="Retro Render"))
class RETRORENDER_API URetroRenderSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	URetroRenderSettings();
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/**
	 * ゲームのWorld（PIE・パッケージ版）のBeginPlayで、Retro Render Actorを自動で置くか。
	 * Levelが自前のRetro Render Settings／Compare Actorを持つときはそちらを優先する。下の除外Mapにも置かない。
	 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply") bool bAutoApplyInGame = false;
	/** 自動で置くActorのプリセット。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(EditCondition="bAutoApplyInGame")) ERetroRenderPreset DefaultPreset = ERetroRenderPreset::OFF;
	/** 自動で置くActorに、CRTの表示レイヤーを重ねるか。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(EditCondition="bAutoApplyInGame")) bool bDefaultCRTOverlay = false;
	/**
	 * このプロジェクトのプリセット（例：/Game/RetroRender/DA_MyProjectPresets）。空なら、Plugin標準の DA_RetroPresets を使う。
	 * 標準のAssetはPluginの更新で置き換わるので、調整した値はここに指定した別のAssetへ保存する（Retro RenderパネルのSaveが作る）。
	 * PresetDataを個別に変えているComponentには影響しない。
	 */
	UPROPERTY(config, EditAnywhere, Category="Presets") TSoftObjectPtr<URetroRenderPresetData> ProjectPresets;
	/** 自動適用しないMap（例：普通のメニューとして描くタイトル画面）。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(AllowedClasses="/Script/Engine.World")) TArray<FSoftObjectPath> ExcludedMaps;
	/**
	 * プロセス全体に効くCVar（r.AntiAliasingMethod、r.ScreenPercentage、r.Upscale.Quality）を、プリセットが変えることを許可するか。
	 * オフのときは、Temporal AAの停止と低解像度描画の項目が効かない（TSR／TAAが仮想ピクセルをにじませる）。変えた値は解除時に元へ戻す。
	 */
	UPROPERTY(config, EditAnywhere, Category="Global Rendering") bool bAllowGlobalRenderOverrides = false;
	/**
	 * MPC_Retro に加えて、ジオメトリ用スカラー（RetroVertexSnap など）を書き込む MPC。
	 * マテリアルが既に UE の上限（2 個）まで MPC を使っていて MPC_Retro を足せない場合に、
	 * そのマテリアルが使っている MPC に同名スカラーを追加して、ここに登録する。MPCに無いスカラーは書き込まない。
	 */
	UPROPERTY(config, EditAnywhere, Category="Parameter Collections") TArray<TSoftObjectPtr<UMaterialParameterCollection>> AdditionalParameterCollections;
	/** Editorでのみ使う。Levelを開いたとき、レトロ用のジオメトリ処理を入れていないプロジェクトのMaterialがあれば通知する。 */
	UPROPERTY(config, EditAnywhere, Category="Editor") bool bNotifyUnpatchedMaterials = false;
};
