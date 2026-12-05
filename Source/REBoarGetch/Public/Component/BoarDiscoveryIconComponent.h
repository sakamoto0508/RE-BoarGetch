#pragma once

#include "CoreMinimal.h"
#include "Components/MaterialBillboardComponent.h"
#include "Presentation/BoarDiscoveryIconCurve.h"
#include "BoarDiscoveryIconComponent.generated.h"

class ABoarBase;
class APawn;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UCurveFloat;

/**
 * Boarがプレイヤーを発見した瞬間に、頭上へ「！」を短時間ポップアップ表示します（演出のみ）。
 * 発見の判定はABoarBase::OnPlayerDiscoveredを購読するだけで、AI・捕獲・SEには関与しません。
 * Billboardなので常にカメラを向き、通常の深度テストで壁の向こうでは隠れます。
 * 大きさ・持ち上がり・透明度はMaterialのIconRect／Fadeで変え、表示中だけTickします。
 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarDiscoveryIconComponent : public UMaterialBillboardComponent
{
	GENERATED_BODY()

public:
	UBoarDiscoveryIconComponent();

	/**
	 * 表示を最初から始めます。表示中に呼んでも最初からやり直します。
	 * 前回の表示開始からMinRetriggerInterval未満、所有Boarが捕獲済み、Materialが未設定のときは何もせずfalseを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "DiscoveryIcon")
	bool ShowIcon();

	/** 表示を即座に消してTickを止めます。表示していなければ何もしません。次回の再表示間隔には影響しません。 */
	UFUNCTION(BlueprintCallable, Category = "DiscoveryIcon")
	void HideIcon();

	/** 表示中（ポップアップの途中）か。 */
	UFUNCTION(BlueprintPure, Category = "DiscoveryIcon")
	bool IsIconShowing() const { return bShowing; }

	/** 表示を始めた回数（テスト・デバッグ用）。 */
	int32 GetShowCount() const { return ShowCount; }

	/**
	 * アイコンを描くMaterial（MI_BoarDiscoveryIcon）。Translucent・Unlitで、IconRect（Vector）・Fade（Scalar）を受け取ります。
	 * BP_NormalBoar／BP_RedBoar／BP_BlueBoarで設定します。未設定なら表示しません（発見・SEは影響を受けません）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon")
	TObjectPtr<UMaterialInterface> IconMaterial;

	/** 等倍時のアイコン画像全体の高さ（cm）。画像の上下に少しだけ透明の余白を含みます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "1.0", Units = "cm"))
	float IconHeight = 40.0f;

	/**
	 * カメラからの距離（cm）→ 大きさの倍率。遠くでも「！」が潰れないよう、離れるほど大きくします。
	 * 未設定なら距離に関わらずIconHeightのままです（BP_NormalBoarでC_BoarDiscoveryIconDistanceScaleを設定）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon")
	TObjectPtr<UCurveFloat> DistanceToSizeCurve;

	/** アイコン画像の幅/高さ（T_BoarDiscoveryIconは256x512なので0.5）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.05"))
	float IconAspectRatio = 0.5f;

	/** 頭頂からアイコン下端までの高さ（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (Units = "cm"))
	float HeadTopOffset = 20.0f;

	/** 頭頂の高さ（Actor原点からの相対Z、cm）を手動で指定します。0以下ならSkeletal Meshの大きさから自動で求めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (Units = "cm"))
	float HeadTopHeightOverride = 0.0f;

	/**
	 * 前回の表示開始から次の表示を受け付けるまでの最短間隔（秒、ゲーム時間）。視野の端で見失い・再発見が続いても連打しません。
	 * 発見SEのAlertCooldownとは独立です。0なら発見のたびに表示します。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0", Units = "s"))
	float MinRetriggerInterval = 1.0f;

	/** ポップアップの時間配分と大きさの変化。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon")
	FBoarDiscoveryIconTimeline Timeline;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** 撮影用のWorld（Tickしない）で指定時刻の見た目を当てる検証関数だけに内部を開きます。 */
	friend class UBoarUIAuthoringLibrary;

	/** 所有Boarの発見通知。表示の間引きはMinRetriggerIntervalで行います。 */
	UFUNCTION()
	void HandlePlayerDiscovered(ABoarBase* Boar, APawn* DiscoveredPlayer);

	/** 捕獲された瞬間に表示を消します（捕獲演出に重ねない）。 */
	UFUNCTION()
	void HandleCaptured(AActor* Capturer);

	/** PoseをMaterial Parameter（IconRect・Fade）へ反映します。板の大きさは変えません。 */
	void ApplyPose(const FBoarDiscoveryIconPose& Pose);

	/** 頭頂の高さ（Actor原点からの相対Z、cm）。Override、Skeletal Meshの取り込み時の大きさ、Capsuleの順に使います。 */
	float ComputeHeadTopHeight() const;

	/** IconMaterialから作ったDynamic Material。最初の表示で作り、このComponentと寿命を共にします。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> IconMID;

	/** 購読中の所有Boar。EndPlayで購読を解除します。 */
	TWeakObjectPtr<ABoarBase> OwnerBoar;

	/** 板（正方形Billboard）の半分の大きさ（cm）。表示開始時に調整値から求めます。 */
	float BoardHalfSize = 0.f;

	/** 表示開始からの経過時間（秒）。Tickでだけ進むので、Pause中は止まります。 */
	float Elapsed = 0.f;

	/** 直近に表示を始めたゲーム時刻（秒）。再表示間隔の判定に使います。 */
	double LastShowTime = -1.0e9;

	/** ポップアップの途中か。 */
	bool bShowing = false;

	/** Material未設定のErrorを1回だけ出したか。 */
	bool bReportedMissingMaterial = false;

	/** 表示を始めた回数（検証用）。 */
	int32 ShowCount = 0;
};
