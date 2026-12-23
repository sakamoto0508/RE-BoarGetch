#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BoarInputDisplayLibrary.generated.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;

/** 入力Actionに割り当てられた1つのキーの表示内容です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarInputKeyDisplay
{
	GENERATED_BODY()

	/** 割り当てられたキー。 */
	UPROPERTY(BlueprintReadOnly, Category = "Input")
	FKey Key;

	/** 同時に押しておくキー（Chord Triggerの相手のAction）。無ければ無効なキー。 */
	UPROPERTY(BlueprintReadOnly, Category = "Input")
	FKey ChordKey;

	/** 表示する文字（例「L1 + □」「左クリック」）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Input")
	FText Label;
};

/**
 * Enhanced InputのMappingから、操作の表示用の入力表記を求める共通処理です（Tutorialと操作一覧で共有します）。
 * キーの割り当てはMapping Contextを正本とし、画面ごとに別のキー対応表を持ちません。リバインドは扱いません。
 * Pause中など、Gameplay用のContextが一時的に外れていても、Controllerが持つContextの定義から通常の操作を説明できます。
 */
UCLASS()
class REBOARGETCH_API UBoarInputDisplayLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Actionに割り当てられたキーを、渡したContextの順（先が優先）に集めます。bGamepadならゲームパッド、falseならキーボード・マウスのキーだけです。
	 * 同じキーは1回だけ返します。Chord Trigger（同時押し）があれば、相手のActionの最初のキーをChordKeyに入れます。
	 */
	static TArray<FBoarInputKeyDisplay> ResolveActionKeys(const UInputAction* Action, TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad);

	/** ControllerのMapping Context（有効なものを優先、次に優先度順）から、Actionの入力表記を求めます。 */
	static TArray<FBoarInputKeyDisplay> ResolveActionKeysForPlayer(const APlayerController* Player, const UInputAction* Action, bool bGamepad);

	/** キー1つの表示名。ゲームパッドはPlayStation式（○×□△・L1など）、マウスは日本語、キーボードはキー名です。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|Input")
	static FText GetKeyLabel(const FKey& Key);

	/** 複数のキー表記を「 / 」でつなぎます。1つも無ければ「未設定」です。 */
	static FText JoinLabels(const TArray<FBoarInputKeyDisplay>& Keys);

	/** ControllerのMappingから、Actionの入力表記を1つの文字にします。Actionが無ければ空の文字です。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|Input")
	static FText FormatActionLabel(const APlayerController* Player, const UInputAction* Action, bool bGamepad);

	/** 割り当てが無いActionの代わりに出す文字。 */
	static FText GetUnassignedLabel();

	/**
	 * 操作一覧の1項目分の入力表記を、実際のMappingからまとめて作ります。
	 * - 方向をModifier（Swizzle・Negate）で割り当てた複数のキーは1つにまとめる（W・A・S・D →「WASD」、矢印4つ →「矢印キー」、方向キー4つ →「方向キー」）。
	 * - Actionsが複数あれば（装備スロット1〜4など）1つの表記に並べ、HoldActionがあれば「押しながら」の相手を前に付ける（「Ctrl + 1 / 2 / 3 / 4」）。
	 * - 割り当てが1つも無い、またはHoldActionが割り当てられていない機器では「未設定」（架空のキーは出さない）。
	 */
	static FText FormatControlLabel(TConstArrayView<const UInputAction*> Actions, const UInputAction* HoldAction,
		TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad);

	/** 割り当てが1つでもあるか（未設定の表示を区別するため）。 */
	static bool HasControlKeys(TConstArrayView<const UInputAction*> Actions, const UInputAction* HoldAction,
		TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad);
};
