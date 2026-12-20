#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BoarFacilityGameMode.generated.h"

/** ステージ以外の施設用GameMode。既存のPlayer・ガジェット・セーブデータを使い、ステージ進行は行わない。 */
UCLASS()
class REBOARGETCH_API ABoarFacilityGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    /** 図鑑施設として展示枠の変更を許可するか。 */
    UPROPERTY(EditDefaultsOnly, Category="Facility")
    bool bArchive=false;

    /** 施設でガジェット試用を有効にするか。 */
    UPROPERTY(EditDefaultsOnly, Category="Facility")
    bool bGadgetTest=false;

    /** 施設で初期装備する試用ガジェットのクラス（Slot 1だけの一時装備）。TestGadgetSlotsが設定されていればそちらを使います。 */
    UPROPERTY(EditDefaultsOnly, Category="Facility")
    TSubclassOf<class AGadgetBase> TestGadgetClass;

    /**
     * 施設で一時装備するSlotごとのガジェット（要素0がSlot 1）。複数のガジェットを切り替えて試す施設用です。
     * 空ならTestGadgetClassをSlot 1だけに装備します。Slot数を超える要素は使いません。通常の保存済みLoadoutは変更しません。
     */
    UPROPERTY(EditDefaultsOnly, Category="Facility", meta=(EditCondition="bGadgetTest"))
    TArray<TSubclassOf<class AGadgetBase>> TestGadgetSlots;

    /** 試用施設として一時装備にするガジェットが1つ以上設定されているか。 */
    bool HasTestLoadout() const;

protected:
	virtual void StartPlay() override;
};
