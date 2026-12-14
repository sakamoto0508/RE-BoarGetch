#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarStageClearBannerWidget.generated.h"

// Stage Clear勝利演出の「STAGE CLEAR!」バナーです（下部の情報UIは持たず、詳細はResultに任せます）。
// 見た目はWBPの画像（帯・レール・タイトル・グリッチ片・装飾・走査線）で作り、C++は登場・グリッチ・退場の動きだけを付けます。
// 各部品は名前で探し、無いものは動かしません。時間は実時間（Slateの経過時間）で進みます。
/** ステージクリアバナーの出現・グリッチ・退場を制御する。 */
UCLASS(Blueprintable)
class REBOARGETCH_API UBoarStageClearBannerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 全体をDuration秒でフェードアウトし、終わったらViewportから外します。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Clear Banner")
	void HideBanner(float Duration = .4f);

	UFUNCTION(BlueprintPure, Category = "Stage Clear Banner")
	bool IsHiding() const { return HideDuration >= 0.f; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** WBPでバナーの発光部を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName GlowWidgetName = TEXT("Glow");

	/** WBPでバナーの帯を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName BandWidgetName = TEXT("Band");

	/** WBPで上側のレールを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName RailTopWidgetName = TEXT("RailTop");

	/** WBPで下側のレールを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName RailBottomWidgetName = TEXT("RailBottom");

	/** WBPでバナーのタイトルを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName TitleWidgetName = TEXT("Title");

	/** WBPでバナーの装飾を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName DecoWidgetName = TEXT("Deco");

	/** WBPで走査線を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	FName SweepWidgetName = TEXT("Sweep");

	/** 横にずれるグリッチ片（タイトルの一部を切り出した画像）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Parts")
	TArray<FName> GlitchWidgetNames = { TEXT("GlitchA"), TEXT("GlitchB") };

	/** 帯とレールが開く時間、タイトルが出始める時刻・縮む時間・開始倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.05"))
	float BandOpenTime = .28f;

	/** タイトルが現れるまでの待機時間（実時間の秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float TitleDelay = .12f;

	/** タイトルの拡大率が安定するまでの実時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.05"))
	float TitleSettleTime = .25f;

	/** 出現開始時のタイトルの拡大率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "1"))
	float TitleStartScale = 1.18f;

	/** 登場直後にグリッチ片が揺れる時間と最大ずれ（px）。以後はGlitchInterval秒ごとにGlitchBurstTime秒だけ小さく揺れます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0"))
	float IntroGlitchTime = .5f;

	/** グリッチ表示で部品をずらす量（画面座標）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0"))
	float GlitchOffset = 18.f;

	/** グリッチの状態を更新する間隔（実時間の秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0.2"))
	float GlitchInterval = 2.2f;

	/** 出現時にグリッチを出す実時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0"))
	float GlitchBurstTime = .12f;

	/** 走査線がタイトルを上→下へ通過する時間と移動幅（px）。通過後は中央で止まります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.05"))
	float SweepTime = .45f;

	/** 走査線がバナーを横切るときの移動量（画面座標）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal")
	float SweepTravel = 70.f;

	/** 帯が開き始めるときの縦倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0", ClampMax = "1"))
	float BandStartHeightScale = .15f;

	/** 帯が開いた後にレールが伸び切るまでの秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float RailExtraOpenTime = .1f;

	/** 背景の光が出始める時刻（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float GlowDelay = .05f;

	/** 背景の光が出切るまでの秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.001"))
	float GlowFadeInTime = .5f;

	/** タイトル登場から点滅開始までの秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float TitleFlickerStart = .14f;

	/** タイトル登場から点滅終了までの秒数。開始以下で点滅なし。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float TitleFlickerEnd = .18f;

	/** 点滅中の不透明度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0", ClampMax = "1"))
	float TitleFlickerOpacity = .35f;

	/** タイトルが定位置に収まる時間に対するフェード速度の倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.001"))
	float TitleFadeInRate = 2.5f;

	/** タイトル登場から装飾が出始めるまでの秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float DecoDelay = .15f;

	/** 装飾が出切るまでの秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0.001"))
	float DecoFadeInTime = .25f;

	/** 装飾が出始めるときの倍率。 */
	UPROPERTY(EditDefaultsOnly, Category = "Reveal", meta = (ClampMin = "0"))
	float DecoStartScale = 1.06f;

	/** 登場直後のグリッチが終わりまでに弱まる割合。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0", ClampMax = "1"))
	float IntroGlitchFalloff = .5f;

	/** 待機中に時々出すグリッチの強さ。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0", ClampMax = "1"))
	float IdleGlitchStrength = .45f;

	/** グリッチのずれを更新する間隔（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Glitch", meta = (ClampMin = "0.001"))
	float GlitchStepInterval = .05f;

private:
	UWidget* Part(FName Name) const;
	void ApplyGlitch(float Strength);
	/** バナーの表示開始からの実時間（秒）。 */
	float Age = 0.f;
	/** バナーの退場開始からの実時間（秒）。 */
	float HideAge = 0.f;
	/** バナーの退場にかける実時間（秒）。 */
	float HideDuration = -1.f;
	/** 次回グリッチを更新する演出時刻（秒）。 */
	float NextGlitchStep = 0.f;
	/** グリッチによる揺れの生成に使う乱数列。 */
	FRandomStream Random;
};
