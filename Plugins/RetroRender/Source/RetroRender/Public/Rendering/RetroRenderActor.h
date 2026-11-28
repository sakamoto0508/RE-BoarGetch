#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RetroRenderActor.generated.h"
class URetroRenderComponent;

/** Levelに置くと、そのLevelにレトロ描画のプリセットを適用するActor（Editorのビューポートでのプレビューと、PIE・ゲーム中）。デバッグUIは持たない。 */
UCLASS(meta=(DisplayName="Retro Render Settings"))
class RETRORENDER_API ARetroRenderActor : public AActor
{
	GENERATED_BODY()
public:
	ARetroRenderActor();
	/** このActorのWorldにプリセットを適用する描画Component。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Retro") TObjectPtr<URetroRenderComponent> Renderer;
};
