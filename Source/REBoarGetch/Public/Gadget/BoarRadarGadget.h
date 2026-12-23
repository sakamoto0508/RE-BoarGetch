#pragma once

#include "CoreMinimal.h"
#include "Gadget/BoarRadarMath.h"
#include "Gadget/GadgetBase.h"
#include "BoarRadarGadget.generated.h"

class ABoarBase;

/** レーダーの使用開始（true）・終了（false）を通知します。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBoarRadarActiveChanged, bool, bActive);
/** 探知の結果（強度と対象の有無）が変わったことを通知します。HUD・端末画面・SEは同じ値を参照します。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBoarRadarSignalChanged, float, SignalStrength, bool, bHasTarget);

/**
 * ボアレーダー（Hold型）。使用ボタンを押している間だけ、檻に収容されていないボアを間欠的に探知し、
 * 最も強く反応する1体の探知強度を保持します。HUD・SE・端末の演出は、ここで算出した1つの強度を参照します。
 */
UCLASS(Blueprintable)
class REBOARGETCH_API ABoarRadarGadget : public AGadgetBase
{
	GENERATED_BODY()

public:
	/** Hold・Cooldownなし・使用中の移動ありを既定にします。 */
	ABoarRadarGadget();

	virtual void BeginUse_Implementation(AActor* TargetActor) override;
	virtual void EndUse_Implementation(AActor* TargetActor) override;
	/** 装備解除・Level遷移・所有者の破棄でも探知を止め、Timerと対象参照を残しません。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** レーダーを使用中（探知中）か。 */
	UFUNCTION(BlueprintPure, Category = "Gadget|Radar")
	bool IsRadarActive() const { return bScanning; }

	/** 現在の探知強度（0〜1）。使用していない・対象がいないときは0です。 */
	UFUNCTION(BlueprintPure, Category = "Gadget|Radar")
	float GetSignalStrength() const { return Selector.GetSignal().Strength; }

	/** 有効な探知対象がいるか。 */
	UFUNCTION(BlueprintPure, Category = "Gadget|Radar")
	bool HasDetectedTarget() const { return Selector.GetTarget() != nullptr; }

	/** 現在の探知対象と、その強度の内訳です（デバッグ・テスト用）。 */
	const AActor* GetDetectedTarget() const { return Selector.GetTarget(); }
	const FBoarRadarSignal& GetSignal() const { return Selector.GetSignal(); }
	const FBoarRadarSignalSettings& GetSignalSettings() const { return SignalSettings; }

	/** 使用開始・終了の通知です。 */
	UPROPERTY(BlueprintAssignable, Category = "Gadget|Radar")
	FOnBoarRadarActiveChanged OnRadarActiveChanged;

	/** 探知強度・対象の有無が変わったときの通知です。 */
	UPROPERTY(BlueprintAssignable, Category = "Gadget|Radar")
	FOnBoarRadarSignalChanged OnRadarSignalChanged;

	/** 指定個体が探知候補になるか（有効・表示中・どの檻にも収容されていない）を返します。 */
	static bool IsDetectableBoar(const ABoarBase* Boar);

protected:
	/** 距離・方向による探知強度の調整値です。最大探知距離の初期値は4000cm（40m）です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Radar")
	FBoarRadarSignalSettings SignalSettings;

	/** 探知対象の切替を安定させる調整値です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Radar")
	FBoarRadarTargetSwitchSettings SwitchSettings;

	/** 使用中の探知更新の間隔（秒）。使用していない間は更新しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Radar", meta = (ClampMin = "0.02", Units = "s"))
	float ScanInterval = 0.1f;

private:
	friend class FBoarRadarGadgetTest;
	friend class FBoarRadarHoldLifecycleTest;

	void StartScanning();
	void StopScanning();
	/** 候補を集めて対象を選び直します。DeltaSecondsは前回の探知からの経過時間です。 */
	void ScanForTargets(float DeltaSeconds);
	/** Timerから呼ぶ定期探知です。 */
	void HandleScanTimer();
	/** 探知の基準（所有者の位置と、所有者自身の正面）です。カメラの向きは使いません。 */
	void GetScanOrigin(FVector& OutLocation, FVector& OutForward) const;
	void BroadcastSignalIfChanged();
	void DrawDebugState(const FVector& Origin, const FVector& Forward) const;

	FBoarRadarTargetSelector Selector;
	FTimerHandle ScanTimerHandle;
	bool bScanning = false;
	/** 最後に通知した値です。同じ値の通知を繰り返しません。 */
	float LastBroadcastStrength = 0.0f;
	bool bLastBroadcastHasTarget = false;
};
