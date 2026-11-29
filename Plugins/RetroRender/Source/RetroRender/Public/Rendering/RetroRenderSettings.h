#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Rendering/RetroRenderTypes.h"
#include "Materials/MaterialParameterCollection.h"
#include "RetroRenderSettings.generated.h"

/** Project Settings > Plugins > Retro Render の設定。Config/DefaultGame.ini に保存する。 */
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
	UPROPERTY(config, EditAnywhere, Category="Auto Apply") bool bAutoApplyInGame = true;
	/** 自動で置くActorのプリセット。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(EditCondition="bAutoApplyInGame")) ERetroRenderPreset DefaultPreset = ERetroRenderPreset::PS1;
	/** 自動で置くActorに、CRTの表示レイヤーを重ねるか。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(EditCondition="bAutoApplyInGame")) bool bDefaultCRTOverlay = true;
	/** 自動適用しないMap（例：普通のメニューとして描くタイトル画面）。 */
	UPROPERTY(config, EditAnywhere, Category="Auto Apply", meta=(AllowedClasses="/Script/Engine.World")) TArray<FSoftObjectPath> ExcludedMaps;
	/**
	 * MPC_Retro に加えて、ジオメトリ用スカラー（RetroVertexSnap など）を書き込む MPC。
	 * マテリアルが既に UE の上限（2 個）まで MPC を使っていて MPC_Retro を足せない場合に、
	 * そのマテリアルが使っている MPC に同名スカラーを追加して、ここに登録する。MPCに無いスカラーは書き込まない。
	 */
	UPROPERTY(config, EditAnywhere, Category="Parameter Collections") TArray<TSoftObjectPtr<UMaterialParameterCollection>> AdditionalParameterCollections;
	/** Editorでのみ使う。Levelを開いたとき、レトロ用のジオメトリ処理を入れていないプロジェクトのMaterialがあれば通知する。 */
	UPROPERTY(config, EditAnywhere, Category="Editor") bool bNotifyUnpatchedMaterials = true;
};
