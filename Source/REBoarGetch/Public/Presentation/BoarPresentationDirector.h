#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoarPresentationDirector.generated.h"

class ABoarPlayerCharacter;
class ABoarPlayerController;
class USoundBase;

// 開始・タイムアウト・中断とGameModeへの完了通知は所有Componentが管理する。
// 派生C++とBPが実時間で演出を進め、完了時はFinishPresentationを呼ぶ。中断時の復元は派生DirectorのEndPlayで行う。
/** Stage Intro・Clear・Game Overで使う演出Actorの基底。実時間の進行と所有側への完了通知を担当する。 */
UCLASS(Abstract, Blueprintable, NotPlaceable)
class REBOARGETCH_API ABoarPresentationDirector : public AActor
{
	GENERATED_BODY()

public:
	ABoarPresentationDirector();

	/** 生成直後に所有Componentが一度呼びます。完了通知を保持し、実時間計測を開始して、C++・BPの順に開始処理を呼びます。 */
	void BeginPresentation(ABoarPlayerController* InController, FSimpleDelegate InOnFinished);

	/** 演出完了をC++の進行制御へ報告します（2回目以降は無視）。 */
	UFUNCTION(BlueprintCallable, Category = "Presentation")
	void FinishPresentation();

	UFUNCTION(BlueprintPure, Category = "Presentation")
	bool IsPresentationFinished() const { return bFinished; }

	UFUNCTION(BlueprintPure, Category = "Presentation")
	ABoarPlayerController* GetPresentationController() const;

	UFUNCTION(BlueprintPure, Category = "Presentation")
	ABoarPlayerCharacter* GetPresentationPlayer() const;

	/** 演出開始からの実時間（秒）。 */
	UFUNCTION(BlueprintPure, Category = "Presentation")
	float GetPresentationAge() const { return Age; }

	// ---- Audio（BoarAudioManagerSubsystem経由。音量設定は変更しません） ----
	UFUNCTION(BlueprintCallable, Category = "Presentation|Audio", meta = (AdvancedDisplay = "Pitch"))
	void PlayPresentationSound(USoundBase* Sound, float Pitch = 1.f);
	/** ジングル等をBGMチャンネルで1回再生します（次のBGMで置き換わります）。 */
	UFUNCTION(BlueprintCallable, Category = "Presentation|Audio")
	void PlayPresentationBGM(USoundBase* Music, float FadeInTime = 0.f);
	UFUNCTION(BlueprintCallable, Category = "Presentation|Audio")
	void StopStageBGM(float FadeOutTime = .5f);

	/** 通常HUDの表示（演出中だけ隠す・フェードする）。 */
	UFUNCTION(BlueprintCallable, Category = "Presentation|UI")
	void SetPlayerHUDHidden(bool bHideHUD);

protected:
	/** 演出開始。ここで演出の順序とタイミングを組み立て、最後に FinishPresentation を呼びます。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Presentation")
	void OnPresentationStarted();

	/** BeginPresentationの中で、BPのOnPresentationStartedより先に呼ばれます。C++で段階を進める派生クラスが開始処理に使います。 */
	virtual void NativePresentationStarted() {}

	virtual void Tick(float DeltaSeconds) override;
	/** 実時間の経過（秒）。派生クラスの毎フレーム処理に使います。 */
	virtual void TickPresentation(float RealDeltaSeconds) {}

private:
	/** ローカルの演出カメラ・HUD・入力を操作するControllerへの弱参照。レベル遷移での寿命は延ばさない。 */
	TWeakObjectPtr<ABoarPlayerController> Controller;
	/** 演出完了を進行側へ通知するコールバック。 */
	FSimpleDelegate OnFinished;
	/** このDirectorの終了通知を発行済みか。 */
	bool bFinished = false;
	/** Director開始からの実時間（秒）。 */
	float Age = 0.f;
	/** Worldの実時間で前回更新した時刻（秒）。次のTickとの差分に使う。 */
	double LastRealTime = 0.0;
};
