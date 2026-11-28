#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.h"
#include "GameFramework/Actor.h"
#include "ACFTransitionSampleDirector.generated.h"

class UTextRenderComponent;

/**
 * サンプル（README「サンプル」の章）。/ActionCameraFramework/Transitions/Samples/L_ACFTransitionA と _B に置いてある。
 * ゲームがレベル遷移をどう動かすかの例で、パッケージ版（コンソールコマンドが無い Development と Shipping）で
 * Level A → B → A を自動で確かめるためにも使う:
 *
 *   <Game>.exe /ActionCameraFramework/Transitions/Samples/L_ACFTransitionA -ACFTransitionDemo=Travel:4 [-ACFTransitionClose=41 -ACFTransitionOpen=42] [-ACFTransitionDemoExit]
 *   <Game>.exe /ActionCameraFramework/Transitions/Samples/L_ACFTransitionA -ACFTransitionDemo=All     （全ての演出の Close と Open）
 *
 * Shipping はコマンドラインのマップを無視する。その場合ゲームは既定のマップで始まり、プラグインがその直後に
 * L_ACFTransitionA を開く（RegisterCommandLineBootstrap）。
 * 各手順は <Saved>/ACFTransitionDemo.log に書く（Shipping でも）。書くのは、イベント、マップのロードの開始時と後に画面が完全に
 * 覆われてオーバーレイがあったか、最後にオーバーレイが消えていたか。
 * コマンドラインのオプションが無ければ、この Actor は何もしない（マップはただのテスト用マップ）。
 */
UCLASS(Blueprintable)
class ACTIONCAMERAFRAMEWORKTRANSITIONS_API AACFTransitionSampleDirector : public AActor
{
	GENERATED_BODY()

public:
	AACFTransitionSampleDirector();

	/** 遷移のデモで向かうマップ（もう一方のサンプルのマップ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sample")
	FName NextLevel;

	/** 遷移の Close で使う演出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sample")
	EACFTransitionEffect CloseEffect = EACFTransitionEffect::SpiralClose;

	/** 遷移の Open で使う演出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sample")
	EACFTransitionEffect OpenEffect = EACFTransitionEffect::SpiralOpen;

	/** 次の遷移までにマップに留まる秒数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sample")
	float StayTime = 1.5f;

	/** 今すぐ NextLevel へのレベル遷移を始める（Level Blueprint や UI からも呼べる）。 */
	UFUNCTION(BlueprintCallable, Category = "Sample")
	void TravelToNextLevel();

	/** <Saved>/ACFTransitionDemo.log（とログ）に1行追加する。 */
	static void WriteDemoLog(const FString& Line);

	/** モジュールの開始時に呼ぶ。-ACFTransitionDemo があり、ゲームが別のマップで始まった場合（Shipping はコマンドラインの
	 *  マップを無視する）、最初のマップの後で L_ACFTransitionA を開く。 */
	static void RegisterCommandLineBootstrap();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void HandleEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event);
	void PlayNextEffect();
	void FinishDemo();

	/** 次の遷移・次の演出を始めるまでの Timer。 */
	FTimerHandle Timer;
	/** サブシステムのイベントへの登録。EndPlay で外す。 */
	FDelegateHandle EventBinding;
	/** 全演出のデモで、次に再生する演出の位置。 */
	int32 EffectCursor = 0;
	/** 全演出のデモで、次に Open を再生するか（false なら Close）。 */
	bool bEffectOpenNext = false;
};
