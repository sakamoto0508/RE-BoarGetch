#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RetroRenderWorldSubsystem.generated.h"
class ARetroRenderActor;

/** 自前のRetro Render Actorを持たないゲームのWorldに、Project Settings（URetroRenderSettings）の既定プリセットを適用する。 */
UCLASS()
class RETRORENDER_API URetroRenderWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	/** このSubsystemが生成したActor。Levelが自前のActorを持つとき・自動適用がオフのとき・除外Mapではnull。 */
	UFUNCTION(BlueprintPure, Category="Retro") ARetroRenderActor* GetAutoActor() const { return AutoActor; }
protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
private:
	/** 既定プリセットを適用するために生成したActor（Transient。Worldと一緒に破棄される）。 */
	UPROPERTY(Transient) TObjectPtr<ARetroRenderActor> AutoActor;
};
