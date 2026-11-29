#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ACFCameraZone.generated.h"

class UBoxComponent;
class UACFCameraZoneComponent;

/**
 * レベルに置く箱型のカメラゾーン（README のカメラゾーンの章）。Box はゾーンの形を表すだけ（Collision なし、ゲーム中は非表示）。
 * 処理は UACFCameraZoneComponent が持ち、これは Box か Sphere の Component を持つ他の Actor にも追加できる。
 */
UCLASS(meta = (DisplayName = "ACF Camera Zone"))
class ACTIONCAMERAFRAMEWORKLEVEL_API AACFCameraZone : public AActor
{
	GENERATED_BODY()

public:
	AACFCameraZone();

	UBoxComponent* GetBox() const { return Box; }
	UACFCameraZoneComponent* GetZone() const { return Zone; }

private:
	/** ゾーンの形を表す箱（Collision なし、ゲーム中は非表示）。 */
	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UBoxComponent> Box;

	/** ゾーンの処理を持つ Component。 */
	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UACFCameraZoneComponent> Zone;
};
