#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarEncyclopediaWidget.generated.h"

class UStageConfig;
class UBoarLoadoutEntry;
class UScrollBox;
class UTextBlock;
class UImage;
class UButton;
/** 図鑑の終了を通知し、呼び出し元に画面復帰を委ねる。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBoarEncyclopediaClosed);

/** 永続個体定義と確定済みSaveDataを読み取る図鑑です。保存処理は行いません。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarEncyclopediaWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 図鑑を閉じたことを親画面へ通知する。 */
	UPROPERTY(BlueprintAssignable)
	FOnBoarEncyclopediaClosed OnClosed;

	void FocusInitialChoice();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	/** 図鑑の個体一覧に使う項目Widgetクラス。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia")
	TSubclassOf<UBoarLoadoutEntry> EntryClass;

	/** 一覧の行。{0}=ステージ名、{1}=個体の名前。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text")
	FText RowFormat = NSLOCTEXT("BoarEncyclopedia", "Row", "{0}  /  {1}");

	/** 図鑑データが1件も無いときの文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text")
	FText EmptyListText = NSLOCTEXT("BoarEncyclopedia", "Empty", "図鑑データはまだ登録されていません");

	/** 全体の捕獲進捗。{0}=捕獲済みの数、{1}=総数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text")
	FText ProgressFormat = NSLOCTEXT("BoarEncyclopedia", "Progress", "捕獲済み {0} / {1}");

	/** 未捕獲の個体の詳細。{0}=出現ステージ名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text", meta = (MultiLine = "true"))
	FText HiddenDetailFormat = NSLOCTEXT("BoarEncyclopedia", "Hidden", "出現Stage：{0}\n\n名前：???\n種類：???\n\n説明：???\n特徴：???");

	/** 捕獲済みの個体の詳細。{0}=名前、{1}=種類、{2}=初捕獲ステージ名、{3}=説明、{4}=特徴。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text", meta = (MultiLine = "true"))
	FText DetailFormat = NSLOCTEXT("BoarEncyclopedia", "Details", "{0}\n種類：{1} / 捕獲済み\n初捕獲Stage：{2}\n\n{3}\n\n特徴：{4}");

	/** 未捕獲の個体で、名前と写真の代わりに出す文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text")
	FText HiddenNameText = NSLOCTEXT("BoarEncyclopedia", "HiddenName", "???");

	/** 種類ごとの捕獲進捗の1行。{0}=種類の名前、{1}=捕獲済みの数、{2}=総数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Encyclopedia|Text")
	FText TypeProgressFormat = NSLOCTEXT("BoarEncyclopedia", "TypeProgress", "{0}  {1} / {2}");

	/** WBPで個体一覧を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName ListWidgetName;

	/** WBPで総登録進捗欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName ProgressWidgetName;

	/** WBPで種別の登録進捗欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName TypeProgressWidgetName;

	/** WBPで個体詳細欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName DetailWidgetName;

	/** WBPで個体写真を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PhotoWidgetName;

	/** WBPで写真の表示状態欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName PhotoStatusWidgetName;

	/** WBPで戻るボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Bindings")
	FName BackButtonName;

private:
	void BuildEntries();

	UFUNCTION()
	void SelectEntry(int32 Index);

	UFUNCTION()
	void Close();

	UFUNCTION()
	void FocusBack();

	/** 登録・未登録個体の項目を並べるコンテナ。 */
	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> List;

	/** 図鑑全体の登録進捗を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ProgressText;

	/** 種別ごとの登録進捗を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TypeProgressText;

	/** 選択した個体の説明を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailText;

	/** 選択した個体の写真を表示する画像。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> Photo;

	/** 写真を表示できない理由を示すテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PhotoStatus;

	/** 図鑑を閉じるボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> BackButton;

	/** 選択状態を反映する一覧項目の参照。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoarLoadoutEntry>> Entries;

	/** 表示行と元の個体定義の対応。XはStageCatalog内、Yはステージ内の添字。 */
	TArray<FIntPoint> Definitions;
	/** 一覧項目に表示するラベルの配列。 */
	TArray<FText> Labels;
	/** 図鑑を開いた後に初期フォーカスを設定する必要があるか。 */
	bool bInitialFocusPending = true;
};
