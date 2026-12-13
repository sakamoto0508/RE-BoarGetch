#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoarPresentationDirector.generated.h"

class ABoarPlayerCharacter;
class ABoarPlayerController;
class USoundBase;

/** 演出の段階です。演出開始からTime秒になったら、Actionを1回だけ呼びます（時計はABoarPresentationDirectorのAgeと同じ）。 */
struct FBoarPresentationStep
{
	/** ログとテストで段階を見分ける名前。 */
	FName Name;

	/** 演出開始からの時刻（秒、実時間）。Pause中はDirectorのTickが止まるため進まず、解除後も1フレーム最大0.1秒しか進まない。 */
	float Time = 0.f;

	/** この段階で行う処理。所有するDirectorのthisを捕まえてよい（Director自身のStepsだけが保持し、Directorより長く残らない）。 */
	TFunction<void()> Action;
};

// 開始・タイムアウト・中断とGameModeへの完了通知は所有Componentが管理する。
// 派生C++が段階（MakePresentationSteps）と毎フレームの処理で実時間に沿って演出を進め、完了時はFinishPresentationを呼ぶ。
// 中断時の復元は派生DirectorのEndPlayで行う。
/** Stage Intro・Clear・Game Overで使う演出Actorの基底。実時間の進行と所有側への完了通知を担当する。 */
UCLASS(Abstract, Blueprintable, NotPlaceable)
class REBOARGETCH_API ABoarPresentationDirector : public AActor
{
	GENERATED_BODY()

public:
	ABoarPresentationDirector();

	/**
	 * 生成直後に所有Componentが一度呼びます。完了通知を保持して実時間計測を始め、MakePresentationStepsの段階を受け取ってから、
	 * NativePresentationStarted → 0秒の段階 → BPのOnPresentationStarted の順に呼びます（途中で完了・破棄されたら以降は呼びません）。
	 */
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

	/**
	 * この演出の段階を返します（呼ぶだけでは実行しません）。BeginPresentationで一度だけ受け取り、時刻順に実行します。
	 * 同じ時刻の段階は、返した順に実行します。
	 */
	virtual TArray<FBoarPresentationStep> MakePresentationSteps() { return {}; }

	/** 時刻順に並んだStepsのうち、From番目以降でAge秒までに時刻が来た段階の次の添字を返します（Worldを使わない計算部分）。 */
	static int32 FindStepEnd(const TArray<FBoarPresentationStep>& Steps, int32 From, float Age);

	/** 実行済みの段階の数です。 */
	int32 GetExecutedStepCount() const { return NextStep; }

	/** 通常HUDの表示（演出中だけ隠す・フェードする）。 */
	UFUNCTION(BlueprintCallable, Category = "Presentation|UI")
	void SetPlayerHUDHidden(bool bHideHUD);

protected:
	/** 演出開始時にBPで追加の処理をするためのイベント。段取りをC++の段階（MakePresentationSteps）で持たない演出は、ここで組み立てて最後にFinishPresentationを呼びます。 */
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
	friend class UBoarPresentationComponentBase;
	/** このDirectorの終了通知を発行済みか。 */
	bool bFinished = false;
	/** Director開始からの実時間（秒）。 */
	float Age = 0.f;
	/** Worldの実時間で前回更新した時刻（秒）。次のTickとの差分に使う。 */
	double LastRealTime = 0.0;
	/** この演出の段階（時刻順）。BeginPresentationで一度だけ作り、Directorの破棄まで保持する。 */
	TArray<FBoarPresentationStep> Steps;
	/** 次に実行する段階の添字。 */
	int32 NextStep = 0;

	/** Ageまでに時刻が来た段階を順に実行します。段階の中で演出が終了・破棄されたら、残りは実行しません。 */
	void RunDueSteps();
};
