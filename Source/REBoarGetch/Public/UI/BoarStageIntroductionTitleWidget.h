#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarStageIntroductionTitleWidget.generated.h"

class UTextBlock;

// ステージ開始演出で出す、Stage名と捕獲目標数の表示です。文字の内容はStageConfig（DisplayName / TargetCaptureCount）から受け取り、
// 見た目（CRTの枠・書体・発光・表示時の信号演出）はWBPで作ります。C++はフェードイン・フェードアウトと文字の差し込みだけを担当し、
// 入力は受けません（HitTestInvisible）。時間は実時間（Slateの経過時間）で進むため、Gameplay開始後もそのまま余韻として残せます。
/** ステージ開始演出のStage名・捕獲目標の表示。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarStageIntroductionTitleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Stage名と捕獲目標数を差し込み、FadeInTime秒で表示します。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Introduction Title")
	void ShowTitle(const FText& StageName, int32 TargetCaptureCount);

	/** Duration秒でフェードアウトし、終わったらViewportから外します。0以下ならすぐ外します。2回目以降は無視します。 */
	UFUNCTION(BlueprintCallable, Category = "Stage Introduction Title")
	void HideTitle(float Duration);

	UFUNCTION(BlueprintPure, Category = "Stage Introduction Title")
	bool IsHiding() const { return HideDuration >= 0.f; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Stage名（StageConfigのDisplayName）を出すText。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StageNameText;

	/** 捕獲目標数を出すText。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TargetText;

	/** 捕獲目標の書式。{Count} に目標数が入ります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Introduction Title")
	FText TargetFormat = NSLOCTEXT("StageIntroduction", "TargetFormat", "捕獲目標  {Count} 頭");

	/** 表示開始から不透明になるまでの時間（秒、実時間）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Stage Introduction Title", meta = (ClampMin = "0"))
	float FadeInTime = .2f;

private:
	/** 表示開始からの実時間（秒）。ShowTitle前は負です。 */
	float ShowAge = -1.f;
	/** フェードアウト開始からの実時間（秒）。 */
	float HideAge = 0.f;
	/** フェードアウトにかける実時間（秒）。フェードアウト前は負です。 */
	float HideDuration = -1.f;
};
