#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Presentation/Gadget/BoarRadarPresentationMath.h"
#include "BoarRadarPresentationComponent.generated.h"

class ABoarPlayerCharacter;
class ABoarRadarGadget;
class AGadgetBase;
class UAudioComponent;
class UBoarRadarPresentationData;
class UBoarRadarWaveformWidget;
class UGadgetComponent;
class UMaterialInstanceDynamic;

/**
 * ボアレーダーの反応演出（頭上の波形HUD・電子ビープ・端末の発光）を、1つの「表示用の探知強度」で同期させます。
 * 探知の値と使用の開始・終了は装備中のABoarRadarGadgetの通知を購読するだけで、距離・角度・対象の選び方は扱いません。
 * 使用中だけTickし、強度の平滑化・波形の位相・ビープの間隔・発光の減衰を進めます。Pause中はTickしないため演出も止まります。
 * 入力解除・Slot切替・装備解除・Stun・Stage終了などはすべてGadgetの使用終了の通知で届き、HUD・音・発光をその場で止めます。
 * HUDのWidgetは最初の使用で一度だけ作り、以後は表示・非表示を切り替えて再利用します。
 */
UCLASS(ClassGroup = (Presentation))
class REBOARGETCH_API UBoarRadarPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoarRadarPresentationComponent();

	/** 操作中のCharacterの装備の入れ替わりを購読し、ボアレーダーを持っていればその通知へ接続します（nullptrなら購読を外すだけ）。 */
	void BindCharacter(ABoarPlayerCharacter* PlayerCharacter);

	/** 購読・HUD・音・発光をすべて片付けます。持ち主のEndPlayで呼びます。 */
	void Shutdown();

	/** 使用中の演出を再生しているか。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	bool IsPresentationActive() const { return bActive; }

	/** 表示用に平滑化した探知強度（0〜1）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	float GetDisplayStrength() const { return DisplayStrength; }

	/** ビープと同時の発光の残り（1→0）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	float GetFlash() const { return Flash; }

	/** 波形の位相（HUDと端末で共通）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	float GetWavePhase() const { return WavePhase; }

	/** 頭上HUDのWidget（未生成ならnullptr）。 */
	UBoarRadarWaveformWidget* GetWaveformWidget() const { return WaveformWidget; }

	/** 接続中のボアレーダー。 */
	ABoarRadarGadget* GetBoundRadar() const { return BoundRadar.Get(); }

	/** 起動からのビープ回数（確認・テスト用）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	int32 GetBeepCount() const { return BeepCount; }

	/** 頭上HUDを最後の描画で画面内に描いたか（確認用。カメラ背面・画面外・非表示ならfalse）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	bool WasWaveformDrawn() const;

	/** 頭上HUDのパネルの下端の中心（Viewport内のSlate座標、確認用）。 */
	UFUNCTION(BlueprintPure, Category = "Radar")
	FVector2D GetWaveformPanelPosition() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 演出の調整値。未設定ならC++の既定値（ビープは無音）で動きます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar")
	TObjectPtr<UBoarRadarPresentationData> PresentationData;

	/** 頭上HUDのWidget Class。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar")
	TSubclassOf<UBoarRadarWaveformWidget> WaveformWidgetClass;

	/** 頭上HUDのViewport上の重なり順。通常HUD・メニューより下にします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radar")
	int32 WaveformZOrder = -10;

private:
	friend class FBoarRadarPresentationLifecycleTest;

	const UBoarRadarPresentationData& GetData() const;

	/** 手に持つガジェットが入れ替わったとき、ボアレーダーなら接続し直します。 */
	void HandleCurrentGadgetChanged(AGadgetBase* NewGadget);
	/** 指定のボアレーダーへ購読を付け替えます（同じなら何もしません）。 */
	void BindRadar(ABoarRadarGadget* Radar);

	UFUNCTION()
	void HandleRadarActiveChanged(bool bRadarActive);

	UFUNCTION()
	void HandleRadarSignalChanged(float SignalStrength, bool bHasTarget);

	void StartPresentation();
	void StopPresentation();

	/** 頭上HUDを（なければ一度だけ）作ります。ローカルのPlayerControllerが持ち主のときだけ作ります。 */
	UBoarRadarWaveformWidget* EnsureWaveformWidget();
	/** Capsuleを基準にした頭上の基準点です。bSnapなら高さの補間をせずに合わせます。 */
	void UpdateAnchor(float DeltaSeconds, bool bSnap);
	/** HUD・端末へ今の表示状態を反映します。 */
	void ApplyDisplayState();

	void PlayBeep();
	void StopBeep();

	/** 端末のMaterial（モニター・センサー/ライン）をDynamic Material Instanceにします。作成済みなら何もしません。 */
	void EnsureTerminalMaterials();
	/** 使用中の値（色・強度・位相・発光）を端末へ反映します。 */
	void ApplyTerminalActive();
	/** 待機の弱い発光へ戻します。 */
	void ApplyTerminalStandby();

	UPROPERTY(Transient)
	TObjectPtr<UBoarRadarWaveformWidget> WaveformWidget;

	TWeakObjectPtr<UGadgetComponent> ObservedGadgets;
	FDelegateHandle CurrentGadgetChangedHandle;
	TWeakObjectPtr<ABoarRadarGadget> BoundRadar;
	TWeakObjectPtr<ABoarPlayerCharacter> ObservedCharacter;

	/** 端末のMaterial。Gadget Actorと一緒に破棄されるため弱参照で持ちます。 */
	TWeakObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;
	TWeakObjectPtr<UMaterialInstanceDynamic> GlowMaterial;
	/** Materialを作ったGadget。別のGadgetへ付け替えたら作り直します。 */
	TWeakObjectPtr<ABoarRadarGadget> TerminalMaterialOwner;

	/** 直近のビープ。次のビープ・使用終了で止め、同時に重ねて鳴らしません。 */
	TWeakObjectPtr<UAudioComponent> BeepComponent;

	FBoarRadarBeepScheduler BeepScheduler;
	bool bActive = false;
	float TargetStrength = 0.0f;
	bool bHasTarget = false;
	float DisplayStrength = 0.0f;
	float Flash = 0.0f;
	float WavePhase = 0.0f;
	FVector AnchorLocation = FVector::ZeroVector;
	FVector BodyLocation = FVector::ZeroVector;
	int32 BeepCount = 0;
	bool bReportedMissingBeepSound = false;
};
