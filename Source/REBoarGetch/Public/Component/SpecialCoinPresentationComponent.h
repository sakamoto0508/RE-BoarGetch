#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/TimerHandle.h"
#include "Presentation/SpecialCoinMotion.h"
#include "SpecialCoinPresentationComponent.generated.h"

class ASpecialCoin;
class UNiagaraSystem;
class USoundBase;

/**
 * 特別コインの見た目の回転・浮遊・きらめきと取得演出を担当します（演出のみ）。
 * 見た目のMeshを子にするSceneComponentで、自身の相対Transformだけを動かします。取得判定（ASpecialCoin::CollectTrigger）は動かしません。
 * 取得の成否・重複防止・記録はASpecialCoinが確定し、このComponentはその後の通知を受けて見た目を変え、最後にActorを非表示にします。
 * 表示中だけTickし、Pause中はTick・Timerとも止まります。
 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API USpecialCoinPresentationComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	USpecialCoinPresentationComponent();

	/** 取得演出の途中か。 */
	UFUNCTION(BlueprintPure, Category = "SpecialCoin")
	bool IsPlayingCollect() const { return bPlayingCollect; }

	/** 待機中の回転・浮遊。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle")
	FSpecialCoinIdleMotion IdleMotion;

	/** 待機中に時々出す小さな星（NS_SpecialCoinTwinkle）。未設定ならきらめきだけを省きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle")
	TObjectPtr<UNiagaraSystem> TwinkleEffect;

	/** きらめきの星の色（NiagaraのUser.Colorへ渡す、Linear）。白金色。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle")
	FLinearColor TwinkleColor = FLinearColor(1.f, 0.93f, 0.7f);

	/** きらめきの間隔の最短（秒、ゲーム時間）。毎回この範囲から選び、複数のコインが同時に光らないようにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle", meta = (ClampMin = "0.1", Units = "s"))
	float TwinkleIntervalMin = 2.0f;

	/** きらめきの間隔の最長（秒、ゲーム時間）。最短より短い場合は最短を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle", meta = (ClampMin = "0.1", Units = "s"))
	float TwinkleIntervalMax = 3.0f;

	/** きらめきを出す位置の、コイン中心からの半径（このComponentのローカルYZ平面＝コインの面、cm）。金色の外周に合わせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle", meta = (ClampMin = "0.0", Units = "cm"))
	float TwinkleRadius = 21.0f;

	/** きらめきを面から手前へ浮かせる距離（ローカルX、表裏のどちらかを毎回選ぶ、cm）。Meshに埋もれないようにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Idle", meta = (ClampMin = "0.0", Units = "cm"))
	float TwinkleSurfaceOffset = 7.0f;

	/** 取得演出の時間配分と大きさ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Collect")
	FSpecialCoinCollectTimeline CollectTimeline;

	/** 拡大が最大になる時刻に周囲へ広がる星（NS_SpecialCoinCollect）。未設定なら星だけを省きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Collect")
	TObjectPtr<UNiagaraSystem> CollectEffect;

	/** 取得時の星の色（NiagaraのUser.Colorへ渡す、Linear）。金色〜薄い黄色。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Collect")
	FLinearColor CollectStarColor = FLinearColor(1.f, 0.78f, 0.25f);

	/** 取得成立時に1回だけ鳴らすSE（BoarAudioManagerSubsystem経由）。未設定なら鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Collect")
	TObjectPtr<USoundBase> CollectSound;

	/** 白金色の発光の強さ（0～1）を渡すCustom Primitive Dataの番号。M_SpecialCoin の CollectGlow と一致させます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin|Collect", meta = (ClampMin = "0"))
	int32 GlowPrimitiveDataIndex = 0;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Automation Test（SpecialCoinTests.cpp）がTickを直接進めて取得演出を確かめるためだけに内部を開きます。 */
	friend struct FSpecialCoinPresentationTestAccess;

	/** 取得成立の通知。二重の通知は無視し、SE・星・演出を重ねません。 */
	void HandleCollectRequested();

	/** 位相・取得演出から相対Transformと発光を当てます。基準のTransformに対するOffsetなので位置はずれません。 */
	void ApplyPose(float Rise, float Scale, float Glow);

	/** 子のMeshへ発光の強さを渡します。値が変わったときだけRender Stateを更新します。 */
	void ApplyGlow(float Glow);

	/** 次のきらめきを予約します。取得演出中・非表示中は予約しません。 */
	void ScheduleTwinkle();

	/** きらめきを1回出し、次を予約します。 */
	void SpawnTwinkle();

	/** 取得演出を終え、Actorを非表示にしてTick・Timerを止めます。何度呼んでも安全です。 */
	void FinishCollect();

	/** 購読中の所有コイン。所有Actorより先に消えることはないが、EndPlayの順序に依存しないよう弱参照で持ちます。 */
	TWeakObjectPtr<ASpecialCoin> OwnerCoin;

	/** OnCollectPresentationRequestedの購読Handle。EndPlayで解除します。 */
	FDelegateHandle CollectRequestedHandle;

	/** きらめきの予約。取得・EndPlayで解除します。 */
	FTimerHandle TwinkleTimer;

	/** BeginPlay時の相対Transform（回転・浮遊・取得演出の基準）。 */
	FTransform BaseRelativeTransform;

	/** 待機中の回転・浮遊の位相。取得演出中も回転を続けるため保持します。 */
	FSpecialCoinIdleState IdleState;

	/** 取得演出の開始時点の浮遊Offset（cm）。上昇はここから始め、位置が跳ねないようにします。 */
	float CollectStartBob = 0.f;

	/** 取得成立からの経過時間（秒）。Tickでだけ進むので、Pause中は止まります。 */
	float CollectElapsed = 0.f;

	/** 直近に子のMeshへ渡した発光の強さ。 */
	float AppliedGlow = 0.f;

	/** 取得演出の途中か。 */
	bool bPlayingCollect = false;

	/** 取得演出の星を出したか（1回だけ出すため）。 */
	bool bCollectBurstSpawned = false;

	/** 取得演出を終えたか。終了後の通知・Tickを無視します。 */
	bool bCollectFinished = false;
};
