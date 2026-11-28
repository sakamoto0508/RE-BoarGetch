#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionCatalog.h"
#include "ACFTransitionTypes.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ACFTransitionLibrary.generated.h"

class UACFTransitionPreset;
class UACFTransitionSubsystem;

/** 遷移システムの Blueprint 用の関数（README「Blueprint」の章）。 */
UCLASS()
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API UACFTransitionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "ACF|Transition", meta = (WorldContext = "WorldContextObject"))
	static UACFTransitionSubsystem* GetTransitionSubsystem(const UObject* WorldContextObject);

	/** 演出を1つ、既定の見た目で再生する。Duration が 0 未満なら既定の長さのまま。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (WorldContext = "WorldContextObject"))
	static FACFTransitionHandle PlayTransitionEffect(const UObject* WorldContextObject, EACFTransitionEffect Effect, EACFTransitionPhase Phase, float Duration = -1.f, bool bLockInput = false);

	/** 上と同じものを、カタログの固定 ID で指定する。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (WorldContext = "WorldContextObject"))
	static FACFTransitionHandle PlayTransitionById(const UObject* WorldContextObject, int32 EffectId, EACFTransitionPhase Phase, float Duration = -1.f);

	/** プリセットの Close、Hold、Open を今の Viewport で再生する。プリセットか Viewport が無いとき、または既に別の Transition が画面を使っているときは無効なハンドルを返す。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition|Preview", meta = (WorldContext = "WorldContextObject", DisplayName = "Preview Transition Preset", Keywords = "camera screen effect test fade wipe"))
	static FACFTransitionHandle PreviewTransitionPreset(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, float HoldSeconds = 0.4f);

	/** 演出の既定の見た目。変更してサブシステムに渡す。 */
	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	static FACFTransitionSettings MakeDefaultTransitionSettings(EACFTransitionEffect Effect, EACFTransitionPhase Phase = EACFTransitionPhase::Close);

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	static TArray<FACFTransitionEffectInfo> GetAllTransitionEffects();

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	static FACFTransitionEffectInfo GetTransitionEffectInfo(EACFTransitionEffect Effect);

	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	static EACFTransitionEffect TransitionEffectFromId(int32 EffectId);

	/** "41"、"SpiralClose"、"Spiral Close" → 演出（分からなければ None）。 */
	UFUNCTION(BlueprintPure, Category = "ACF|Transition")
	static EACFTransitionEffect ParseTransitionEffect(const FString& Text);

	UFUNCTION(BlueprintPure, Category = "ACF|Transition", meta = (DisplayName = "Is Valid (Transition Handle)"))
	static bool IsValidTransitionHandle(FACFTransitionHandle Handle) { return Handle.IsValid(); }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FACFTransitionActionPin, FACFTransitionHandle, Handle);

/**
 * Transition を再生し、そのイベントで続きに進む Latent の Blueprint ノード。Covered は画面が完全に覆われたとき
 * （そこでロードやカットをする）、Completed は終わったとき、Failed は Failed / Cancelled / Interrupted のときに出る。
 */
UCLASS()
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API UACFPlayTransitionAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/** 設定を指定して Close か Open を再生する。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", AutoCreateRefTerm = "Options", DisplayName = "Play Transition (Async)"))
	static UACFPlayTransitionAction* PlayTransitionAsync(const UObject* WorldContextObject, const FACFTransitionSettings& Settings, EACFTransitionPhase Phase, const FACFTransitionOptions& Options);

	/** プリセットの Close か Open を再生する。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", AutoCreateRefTerm = "Options", DisplayName = "Play Transition Preset (Async)"))
	static UACFPlayTransitionAction* PlayTransitionPresetAsync(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, EACFTransitionPhase Phase, const FACFTransitionOptions& Options);

	/** Close → OpenLevel(LevelName)（LevelName が None なら Covered でゲームがロードする）→ Open。 */
	UFUNCTION(BlueprintCallable, Category = "ACF|Transition", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", AutoCreateRefTerm = "Options", DisplayName = "Play Level Transition (Async)"))
	static UACFPlayTransitionAction* PlayLevelTransitionAsync(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, FName LevelName, const FACFTransitionOptions& Options);

	/** 画面が完全に覆われたときに出る（ここでロードやカットをする）。 */
	UPROPERTY(BlueprintAssignable)
	FACFTransitionActionPin Covered;

	/** レベル遷移で、新しい World の準備ができたときに出る。 */
	UPROPERTY(BlueprintAssignable)
	FACFTransitionActionPin LoadCompleted;

	/** Transition が最後まで終わったときに出る。 */
	UPROPERTY(BlueprintAssignable)
	FACFTransitionActionPin Completed;

	/** Transition が Failed / Cancelled / Interrupted で終わったときに出る。 */
	UPROPERTY(BlueprintAssignable)
	FACFTransitionActionPin Failed;

	virtual void Activate() override;

private:
	void HandleEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event);

	/** 再生を頼んだサブシステム。寿命は延ばさない。 */
	TWeakObjectPtr<UACFTransitionSubsystem> Subsystem;
	/** このアクションが待っているハンドル。Starter が戻るまでは無効。 */
	FACFTransitionHandle MyHandle;
	/** Activate で呼ぶ、Transition を開始する処理。 */
	TFunction<FACFTransitionHandle(UACFTransitionSubsystem&)> Starter;
	/** サブシステムのイベントへの登録。アクションが終わるときに外す。 */
	FDelegateHandle Binding;
};
