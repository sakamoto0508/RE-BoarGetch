#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "BoarTutorialComponent.generated.h"

class UBoarTutorialCatalog;
class UBoarGameInstance;

/** 要求したGameplay側が「今も説明する状況か」を答える条件。UObjectへ結び付けた場合、その破棄で条件を失ったとみなします。 */
DECLARE_DELEGATE_RetVal(bool, FBoarTutorialCondition);

/** 表示側への表示要求。表示側は受け取ったHandleで正常終了・中断を返します。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBoarTutorialPresentationRequested, const FBoarTutorialDefinition& /*Definition*/, int32 /*PresentationHandle*/);

/** 表示中の説明が終わった通知（正常終了・中断の両方）。表示側はHandleが一致するWidgetだけを閉じます。 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnBoarTutorialPresentationEnded, FName /*TutorialId*/, int32 /*PresentationHandle*/, EBoarTutorialEndReason /*Reason*/);

/**
 * 表示側が「今この説明を画面に出せるか」を答えます（演出中・Menu中・強調対象が無いなど）。出せない要求は捨てずに表示待ちへ残します。
 * 表示待ちを選ぶ途中で呼ばれるため、答えるだけにして、この中から要求・終了・中断を呼ばないでください。
 */
DECLARE_DELEGATE_RetVal_OneParam(bool, FBoarTutorialPresentableQuery, const FBoarTutorialDefinition& /*Definition*/);

/**
 * ローカルプレイヤーのチュートリアル表示要求を受け付け、優先度順の表示待ちと表示中の1件を管理します。
 * Gameplay側は意味のある出来事（初捕獲・解放確定など）を受けて RequestTutorial を呼び、表示の要否判断はここで行います。
 * 確認済み・完了済みの正本はGameInstance（SaveGame）にあり、ここではキャッシュしません。表示待ち・表示中はRuntime専用でLevelをまたぎません。
 * Widgetの生成・入力・Gameplay停止は持たず、表示側（後続で接続）へ要求と終了を通知するだけです。表示側が無くても何も止めません。
 */
UCLASS(ClassGroup = (REBoarGetch), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarTutorialComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoarTutorialComponent();

	/** 表示側への表示要求。購読者がいない間は表示を始めず、要求は表示待ちに残します。 */
	FOnBoarTutorialPresentationRequested OnPresentationRequested;
	/** 表示中の説明が終わった通知。 */
	FOnBoarTutorialPresentationEnded OnPresentationEnded;
	/** 表示側が今出せるかの問い合わせ。未Bindなら常に出せるとみなします。 */
	FBoarTutorialPresentableQuery CanPresent;
	/**
	 * 表示待ちへ要求が入った通知（新しい受付・中断からの戻し）。すぐ表示できなかった要求の表示を、表示側が見張り始めるためのものです。
	 * 表示側より後に作られたComponentの要求や、演出中に受け付けた要求を、Menuの開閉まで放置しないようにします。
	 */
	FSimpleMulticastDelegate OnRequestQueued;

	/**
	 * 説明の表示を要求します。受け付けた（表示を始めた、または表示待ちに入れた）ときtrue。
	 * 自動表示OFF・定義なし・確認済み／完了済み・場所や条件が合わない・同じIDが表示中か表示待ちのときは受け付けません。
	 * Conditionは表示の直前にも確認し、満たさなくなった要求は表示せずに破棄します。
	 */
	bool RequestTutorial(FName TutorialId, FBoarTutorialCondition Condition = FBoarTutorialCondition());
	/** 表示待ちから取り除き、表示中なら中断します。確認済みにはしません。 */
	bool CancelTutorial(FName TutorialId);
	/**
	 * 表示側からの正常終了（確認入力で閉じた・時間経過型を表示し終えた）。Handleが表示中と一致するときだけ受け付けます。
	 * Confirm・Timedは確認済みとして保存します。Practiceは閉じただけなので完了にしません。同じHandleの2回目以降はfalse。
	 */
	bool NotifyPresentationFinished(int32 PresentationHandle);
	/**
	 * 表示側からの中断（割込み等）。確認済みにしません。bRequeueなら元の受付順のまま表示待ちへ戻し、条件を満たせば後で再表示します。
	 */
	bool NotifyPresentationInterrupted(int32 PresentationHandle, bool bRequeue);
	/**
	 * 実践項目の成功（実際の操作成功・試用完了）を記録して保存します。自動表示OFFでも記録します。
	 * 該当の説明が表示中なら正常終了とし、表示待ちなら取り除きます。戻り値はディスクへ保存済みかどうかです。
	 */
	bool ReportPracticeCompleted(FName TutorialId);
	/** 表示待ちをすべて破棄し、表示中なら中断します（Clear・GameOver・Level遷移・OFF）。確認済みにはしません。 */
	void CancelAll(EBoarTutorialEndReason Reason);
	/** 状況が変わったとき（Possessの変更など）に、表示待ち・表示中の条件を確かめ直し、満たさないものを取り除きます。 */
	void RevalidateRequests();
	/** 表示側が購読を始めた・表示できる状態に戻ったときに、表示待ちの先頭を表示します。 */
	void PresentNext();

	/** 表示中のTutorialId。表示中でなければNone。 */
	FName GetActiveTutorialId() const { return ActiveTutorialId; }
	/** 表示中の説明のHandle。表示中でなければ0。 */
	int32 GetActivePresentationHandle() const { return ActivePresentationHandle; }
	/** 表示待ちのTutorialIdを、表示する順に返します。 */
	TArray<FName> GetQueuedTutorialIds() const;
	/** 表示待ちがあるか。表示側は、あるときだけ表示できる状態への復帰を見張ります。 */
	bool HasQueuedRequests() const { return !Queue.IsEmpty(); }
	/** Catalogの定義。表示待ち・表示中の項目の扱い（Pause入力での実践完了など）を表示側が判断するために使います。 */
	const FBoarTutorialDefinition* FindTutorialDefinition(FName TutorialId) const { return FindDefinition(TutorialId); }
	/** 全チュートリアルの定義（未設定ならnullptr）。左上の目的の文言を引くためにも使います。 */
	const UBoarTutorialCatalog* GetCatalog() const { return Catalog; }

	/** WorldのPackage名（PIEでは UEDPIE_0_ などの接頭辞が付く）が、指定のLevelを指すか。Levelの判定は必ずこれを通す。 */
	static bool IsLevelPackage(const FString& WorldPackageName, const TSoftObjectPtr<UWorld>& Level);

#if !UE_BUILD_SHIPPING
	/**
	 * 開発時の表示確認用。Catalogを通さず定義を直接表示待ちへ入れます。確認済み・完了済みの判定と保存を一切行わないため、
	 * 何度でも表示でき、通常プレイの進捗に混ざりません。自動表示OFF・場所・優先度・表示側の可否は通常どおり適用します。
	 */
	bool RequestPreview(const FBoarTutorialDefinition& Definition);
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FBoarTutorialQueueTest;
	friend class FBoarTutorialPresenterTest;
	friend class FBoarStage01TutorialTest;
	friend class FBoarStage01TutorialScopeTest;
	friend class FBoarObjectiveGuideTest;

	/** 表示待ちの1件。表示の直前に条件を確かめ直すため、要求時の条件も持ちます。 */
	struct FQueuedRequest
	{
		FName TutorialId;
		int32 Priority = 0;
		/** 受付順。同じ優先度では小さいほど先に表示します。中断して戻した要求も元の順を保ちます。 */
		uint64 Sequence = 0;
		FBoarTutorialCondition Condition;
		/** 条件付きで要求されたか。結び付けたUObjectが破棄されると条件は未Bindになり、そのときは条件を失ったとみなします。 */
		bool bHasCondition = false;
		/** 開発時の表示確認の定義。設定されていればCatalogを引かず、確認済みの判定・保存もしません。 */
		TSharedPtr<const FBoarTutorialDefinition> PreviewDefinition;
	};

	/** 全チュートリアルの定義。PlayerControllerのBlueprintで設定します。未設定なら要求を受け付けません。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	TObjectPtr<UBoarTutorialCatalog> Catalog;

	TArray<FQueuedRequest> Queue;
	/** 表示中の要求。表示を始めた時点で表示待ちから移します。 */
	TOptional<FQueuedRequest> Active;
	FName ActiveTutorialId;
	int32 ActivePresentationHandle = 0;
	/** 表示ごとに増やすHandle。古いWidgetからの遅れた通知・重複通知を見分けます。 */
	int32 LastPresentationHandle = 0;
	uint64 NextSequence = 0;
	/** PresentNextの処理中。表示側が同期的に終了を返したときの再入を、外側のループに任せます。 */
	bool bPresenting = false;
	/** PresentNextの処理中に、表示要求の通知の中から表示待ちへ戻された。同じ処理の中で出し直し続けないよう、ループを抜けます。 */
	bool bStopPresenting = false;
	/** 定義未設定の報告済み。要求のたびにログを出さないようにします。 */
	mutable bool bMissingCatalogReported = false;
	FDelegateHandle AutoTutorialChangedHandle;

	UBoarGameInstance* GetBoarGameInstance() const;
	const FBoarTutorialDefinition* FindDefinition(FName TutorialId) const;
	/** 要求の定義（開発時の表示確認ならその定義、通常はCatalogの定義）。 */
	const FBoarTutorialDefinition* ResolveDefinition(const FQueuedRequest& Request) const;
	/** 表示待ちから、条件を満たさなくなった要求を取り除きます。条件の中から再入して表示待ちが変わっても壊れないよう、1件ずつ確かめます。 */
	void RemoveInvalidRequests();
	bool IsQueued(FName TutorialId) const;
	/** 自動表示ON・定義あり・未確認／未完了・場所・条件のすべてを満たすか。 */
	bool IsRequestValid(const FQueuedRequest& Request) const;
	/** 定義の場所区分（Stage・Facility）とScopeIdが現在のWorldに合うか。 */
	bool IsScopeValid(const FBoarTutorialDefinition& Definition) const;
	/** 表示中の説明を終え、表示側へ通知します。表示中でなければ何もしません。 */
	void EndActive(EBoarTutorialEndReason Reason);
	/** 表示待ちが残っていれば OnRequestQueued を通知します。 */
	void NotifyRequestQueued();
	void HandleAutoTutorialChanged(bool bEnabled);
};
