#pragma once

#include "CoreMinimal.h"
#include "Core/BoarFacilityGameMode.h"
#include "Capture/BoarCaptureConfirmationOwner.h"
#include "BoarGadgetTrialGameMode.generated.h"

class ABoarBase;
class USoundBase;

/** 試用完了（試験用Cageへの収容確定）の通知。1回の入場につき1度だけ。 */
DECLARE_MULTICAST_DELEGATE(FOnBoarGadgetTrialCompleted);

/**
 * ガジェット専用Test Level（研究実験施設）のGameMode。施設の一時装備（ABoarFacilityGameMode）に、本物のBoarの捕獲確定と
 * 「試験用Cageへの収容で試用完了」だけを加えます。Stage進行（制限時間・Clear・Result・GameOver・捕獲記録・図鑑・コイン）は持たず、
 * 本編の永続進捗へは何も書きません。保存するのは試用完了のTutorialIdだけです。
 * 捕獲の確定順序（演出開始で確定待ち → 演出完了で確定、演出が止まっても期限で確定）は通常Stageと同じで、
 * 檻への収容はBoarCaptureResolutionを再利用します。練習用Dummy（ANetPracticeBoar）は自前で復元するため、ここでは確定しません。
 */
UCLASS()
class REBOARGETCH_API ABoarGadgetTrialGameMode : public ABoarFacilityGameMode, public IBoarCaptureConfirmationOwner
{
	GENERATED_BODY()

public:
	ABoarGadgetTrialGameMode();

	// ---- IBoarCaptureConfirmationOwner ----
	virtual void RegisterPendingCapture(ABoarBase* Boar, bool bStartsNewCaptureUse = true) override;
	virtual TArray<ABoarBase*> CompletePendingCaptures(const TArray<TWeakObjectPtr<ABoarBase>>& Boars) override;
	virtual void DiscardPendingCapture(const TWeakObjectPtr<ABoarBase>& Boar) override;
	virtual void ConfirmCaptureWithoutPresentation(ABoarBase* Boar, bool bStartsNewCaptureUse) override;

	bool IsCapturePending(const ABoarBase* Boar) const;
	/** 今回の入場で試用完了したか。 */
	bool IsTrialCompleted() const { return bTrialCompleted; }
	/** 試用完了の保存がディスクまで届いたか（失敗時は次の保存で再試行され、完了扱い自体は今回の入場で有効）。 */
	bool WasTrialCompletionSaved() const { return bTrialCompletionSaved; }

	/** 試用完了の通知。UI以外の購読者（今後のTutorial接続など）用です。 */
	FOnBoarGadgetTrialCompleted OnTrialCompleted;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 試用完了で保存する完了済みID（Tutorial進捗基盤の完了済みIDの集合へ入ります）。変えると既存セーブの完了記録と結び付かなくなります。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial")
	FName TrialCompletedId = TEXT("Tutorial.Radar.TestCompleted");

	/** 完了通知の見出し（CRT通信の見出しを差し替えます）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial|Notice")
	FText CompletedHeader = NSLOCTEXT("GadgetTrial", "CompletedHeader", "TEST COMPLETE");

	/** 完了通知の本文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial|Notice", meta = (MultiLine = "true"))
	FText CompletedMessage = NSLOCTEXT("GadgetTrial", "CompletedMessage", "ボアレーダーの試用完了！\nポータルからガジェットラボへ戻ろう。");

	/** 完了通知を出している時間（秒、実時間）。ゲームは止めず、表示中も移動できます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial|Notice", meta = (ClampMin = "0.5", Units = "s"))
	float CompletedNoticeSeconds = 5.f;

	/** 完了時の短い成功SE。未設定ならUI共通の決定SEを使います。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial|Notice")
	TObjectPtr<USoundBase> CompletedSound;

	/**
	 * 確定待ちの上限時間（ゲーム時間・秒）。捕獲演出の確定通知（約0.85秒）より十分長くしてください。
	 * 通常Stage（ABoarGameMode）と同じ既定値で、演出が止まっても捕獲を失わないための保険です。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget Trial|Capture", meta = (ClampMin = "0.5", Units = "s"))
	float PendingCaptureTimeoutSeconds = 3.f;

private:
	friend class FBoarGadgetTrialCaptureTest;

	/** 捕獲を確定して試験用Cageへ収容します。今回初めて確定した場合true。 */
	bool ConfirmCapture(ABoarBase* Boar);
	/** 収容が確定したBoarが今も檻に入っていれば試用完了にします（1回だけ）。 */
	void EvaluateTrialCompletion(const ABoarBase* Boar);
	void CompleteTrial();
	void ConfirmExpiredPendingCaptures();
	void SchedulePendingTimeout();

	/** 確定待ちのBoarと確定の期限（ゲーム時間・秒）。 */
	TMap<TWeakObjectPtr<ABoarBase>, double> PendingCapturedBoars;
	/** 確定済みのBoar（同じ個体を二重に収容しない）。 */
	TSet<TWeakObjectPtr<ABoarBase>> HandledCapturedBoars;
	FTimerHandle PendingTimeoutHandle;
	bool bTrialCompleted = false;
	bool bTrialCompletionSaved = false;
};
