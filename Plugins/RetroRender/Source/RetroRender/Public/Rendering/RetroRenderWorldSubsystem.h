#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Rendering/RetroRenderTypes.h"
#include "RetroRenderWorldSubsystem.generated.h"
class ARetroRenderActor;
class URetroRenderComponent;

/**
 * ゲームのWorldのレトロ描画の入口。C++・Blueprintから、Actorを置かずに切り替えられる。
 * Project Settingsで自動適用がオンなら、自前のRetro Render Actorを持たないWorldに既定プリセットを適用する。
 */
UCLASS()
class RETRORENDER_API URetroRenderWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	/** このSubsystemが生成したActor。Levelが自前のActorを持つとき・自動適用がオフのとき・除外Mapではnull。 */
	UFUNCTION(BlueprintPure, Category="Retro") ARetroRenderActor* GetAutoActor() const { return AutoActor; }
	/** このWorldを今動かしている描画Component（無ければnull）。プリセット・パラメータの変更と状態の取得に使う。 */
	UFUNCTION(BlueprintPure, Category="Retro") URetroRenderComponent* GetRenderer() const;
	/** GetRendererと同じ。無ければ、効果の無い状態（OFF）の描画Componentを用意して返す。 */
	UFUNCTION(BlueprintCallable, Category="Retro") URetroRenderComponent* GetOrCreateRenderer();
	/** レトロ描画を有効にして、プリセットとCRTの重ね掛けを設定する。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void EnableRetroRender(ERetroRenderPreset Preset, bool bCRTOverlay = false);
	/** レトロ描画を全て外し、元の描画に戻す（CRTの重ね掛けも消える）。プリセットなどの設定は残る。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void DisableRetroRender();
protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
private:
	ARetroRenderActor* SpawnRenderer(ERetroRenderPreset Preset, bool bCRTOverlay);
	/** このSubsystemが生成したActor（Transient。Worldと一緒に破棄される）。 */
	UPROPERTY(Transient) TObjectPtr<ARetroRenderActor> AutoActor;
};
