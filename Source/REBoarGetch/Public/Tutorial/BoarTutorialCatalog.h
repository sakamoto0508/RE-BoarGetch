#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "BoarTutorialCatalog.generated.h"

/**
 * チュートリアル定義の一覧です。項目ごとにクラスやDataAssetを作らず、この1つのAssetへ行として追加します。
 * 定義の正しさ（空ID・重複ID・文言・時間）はData Validationと実行時の受付の両方で確認します。
 */
UCLASS(BlueprintType)
class REBOARGETCH_API UBoarTutorialCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** すべてのチュートリアル定義。TutorialIdは重複させません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tutorial", meta = (TitleProperty = "TutorialId"))
	TArray<FBoarTutorialDefinition> Definitions;

	/**
	 * TutorialIdの定義を返します。無い、または重複している（どちらを使うべきか決められない）場合はnullptr。
	 * 重複は設定ミスなので、片方を黙って使わずに要求を拒否します。
	 */
	const FBoarTutorialDefinition* FindDefinition(FName TutorialId) const;

	/**
	 * 施設の左上に出す「今の目的」の文言（段階ごとに1行）。どの段階を示すかは進行から毎回決め（BoarObjectiveGuide::Evaluate）、
	 * ここには文言だけを置きます。行の無い段階は施設の元の表示のままです。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tutorial|Objective", meta = (TitleProperty = "Objective"))
	TArray<FBoarObjectiveGuideText> ObjectiveGuides;

	/** 段階の文言を返します。無い・重複・Titleが空ならnullptr（元の表示のまま）。 */
	const FBoarObjectiveGuideText* FindObjectiveGuide(EBoarObjectiveGuide Objective) const;

	/** 定義一覧の誤りを人が読める文で集めます（空ID・重複ID・文言なし・時間経過型の時間なし）。Editorに依存しないのでテストからも使えます。 */
	static void CollectDefinitionErrors(const TArray<FBoarTutorialDefinition>& InDefinitions, TArray<FText>& OutErrors);
	/** 目的の文言の誤り（None・重複・Title空）を集めます。 */
	static void CollectObjectiveGuideErrors(const TArray<FBoarObjectiveGuideText>& InGuides, TArray<FText>& OutErrors);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
