#pragma once

#include "CoreMinimal.h"
#include "Boar/BoarDataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "BoarUITextSettings.generated.h"

/**
 * 複数の画面で同じ文を使うUI文言の共通設定（Project Settings > Game > Boar UI Text。DefaultGame.iniに保存）。
 * 1つの画面だけで使う文は、その画面のWBP・BPのClass Defaultsが持ちます。
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Boar UI Text"))
class REBOARGETCH_API UBoarUITextSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBoarUITextSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** ボアの種類の表示名。設定に無い種類は、空欄にせずenumの表示名を返します。 */
	static FText GetBoarTypeName(EBoarArchetype Type);

	/** 図鑑・展示で、データが登録されていない項目に出す文。 */
	UPROPERTY(Config, EditAnywhere, Category = "Encyclopedia")
	FText Unregistered = NSLOCTEXT("BoarUIText", "Unregistered", "未登録");

	/** 図鑑・展示で、写真が登録されていないときに出す文。 */
	UPROPERTY(Config, EditAnywhere, Category = "Encyclopedia")
	FText PhotoUnregistered = NSLOCTEXT("BoarUIText", "PhotoUnregistered", "写真未登録");

	/** 図鑑・展示に出すボアの種類の表示名。 */
	UPROPERTY(Config, EditAnywhere, Category = "Encyclopedia")
	TMap<EBoarArchetype, FText> BoarTypeNames;

	/** キー・ボタンの表記。ここに無いキーはエンジンの表示名を使います。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TMap<FKey, FText> KeyLabels;

	/** 上下左右がそろった矢印キーを、まとめて呼ぶ表記。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText ArrowKeysLabel = NSLOCTEXT("BoarInputDisplay", "ArrowKeys", "矢印キー");

	/** 上下左右がそろったゲームパッドの方向キーを、まとめて呼ぶ表記。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText DPadLabel = NSLOCTEXT("BoarInputDisplay", "DPad", "方向キー");

	/** 同時押しの表記。{0}=押しておくキー、{1}=続けて押すキー。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText ChordFormat = NSLOCTEXT("BoarInputDisplay", "Chord", "{0} + {1}");

	/** 複数のキーを並べるときの区切り。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText KeySeparator = NSLOCTEXT("BoarInputDisplay", "Separator", " / ");

	/** 割り当てが無い操作の表記。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText UnassignedKeyLabel = NSLOCTEXT("BoarInputDisplay", "Unassigned", "未設定");

	/** 無効なキーの表記。 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	FText InvalidKeyLabel = NSLOCTEXT("BoarInputDisplay", "InvalidKey", "?");
};
