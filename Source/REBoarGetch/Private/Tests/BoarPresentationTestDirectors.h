#pragma once

#include "CoreMinimal.h"
#include "Presentation/StageFlow/GameOverPresentationDirector.h"
#include "Presentation/StageFlow/LobbyArrivalPresentationDirector.h"
#include "BoarPresentationTestDirectors.generated.h"

/** 実時間や画面効果に依存せず、テストから完了の順序を指定するDirectorです。 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class ABoarEndTestDirector : public AGameOverPresentationDirector
{
	GENERATED_BODY()

public:
	virtual bool IsEditorOnly() const override { return true; }
	virtual TArray<FBoarPresentationStep> MakePresentationSteps() override { return {}; }
};

/** Spawnの途中で既に完了した場合を再現します。 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class ABoarEarlyTestDirector : public ABoarEndTestDirector
{
	GENERATED_BODY()

public:
	virtual void OnConstruction(const FTransform& Transform) override
	{
		Super::OnConstruction(Transform);
		FinishPresentation();
	}
};

/** 到着後の自動完了を保留し、入力ロックとTimerを検証します。 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class ABoarArrivalTestDirector : public ALobbyArrivalPresentationDirector
{
	GENERATED_BODY()

public:
	virtual bool IsEditorOnly() const override { return true; }
	virtual void NativePresentationStarted() override {}
};
