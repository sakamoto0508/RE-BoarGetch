#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Stage/StageRunData.h"
#include "BoarGameInstance.generated.h"

class UBoarSaveGame;
class UStageConfig;
class AGadgetBase;

/** 自動テスト用の専用スロット・一時設定ファイルを設定する準備処理（TutorialTests.cpp）。 */
namespace TutorialTests { struct FTutorialInstance; }
namespace Stage01TutorialTests { struct FStage01Instance; }

/** ガジェット解放や展示設定など、進行データの個別トピックを引数なしで通知する型。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGadgetsUnlocked);

/** 保存に成功した進行データを公開した後、再取得を促すC++通知。 */
DECLARE_MULTICAST_DELEGATE(FOnBoarProgressChanged);

/** Tutorial自動表示のON/OFFが変わったC++通知。引数は変更後の値。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnBoarAutoTutorialChanged, bool);

/** 永続進行の読み書きを集約します。失敗・中断した挑戦から進行を保存しません。 */
UCLASS()
class REBOARGETCH_API UBoarGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	/** 読み取り専用のUIへは、保存に成功した候補を公開した後にだけ通知します。 */
	FOnBoarProgressChanged OnProgressChanged;
	/** ガジェット解放時に装備画面へ更新を通知する。 */
	UPROPERTY(BlueprintAssignable)
	FOnGadgetsUnlocked OnGadgetsUnlocked;
	virtual void Init() override;
	/** 起動時、進行データが無い・読めない場合はSpawn前に拒否できます。 */
	bool IsProgressReady() const { return Progress && !bSaveLoadFailed; }
	/** 起動時に読めないセーブを退避して新規で始めた場合の退避先スロット名。未退避、または新しい進行を保存した後は空。 */
	const FString& GetUnreadableSaveBackupName() const { return UnreadableSaveBackupName; }
	/** 読み取り用の確定済み進行です。 */
	UFUNCTION(BlueprintPure)
	const UBoarSaveGame* GetProgress() const { return Progress; }

	/** NEWを確定してから保存します。失敗時は既存の確定データを維持します。 */
	bool CommitClearedRun(FStageRunData& Run);
	/** 出発時に最後に挑戦したStageだけを即時保存します。 */
	bool SaveLastAttemptedStage(FName StageId);
	/**
	 * 進行（クリア・捕獲履歴・図鑑・展示・特別コイン・ガジェット解放・装備・最後に挑戦したStage・Tutorialの確認済み／完了済み）を
	 * 初回起動時の状態へ戻します。新しい進行の保存に成功したときだけtrueを返し、メモリ上の進行も置き換えて通知します。
	 * 失敗時はディスク・メモリ（未保存のTutorial確認を含む）とも元のままです。
	 * 音量・Tutorial自動表示ON/OFFなどのユーザー設定と、読めないセーブの退避ファイルには触れません。取り消せないため、確認は呼び出し元が済ませてください。
	 */
	bool ResetProgress();

	/**
	 * 説明を正常に閉じた（時間経過型は表示し終えた）ことを記録し、Clearとは独立して即時保存します。
	 * 保存済みならディスクへ書かずにtrue。保存に失敗しても今回のセッションでは確認済みとして扱い（同じ説明を繰り返し出さない）、
	 * 次の保存（別のTutorial確認・Clear・装備などの成功）で一緒に書き込みます。戻り値はディスクへ保存済みかどうかです。
	 */
	bool SaveTutorialAcknowledged(FName TutorialId);
	/** 実際の操作成功・試用完了による実践完了を記録し、即時保存します。保存失敗時の扱いはSaveTutorialAcknowledgedと同じです。 */
	bool SaveTutorialCompleted(FName TutorialId);
	/** 確認済みか（保存済み、または今回のセッションで確認して保存待ち）。 */
	UFUNCTION(BlueprintPure, Category = "Tutorial")
	bool IsTutorialAcknowledged(FName TutorialId) const;
	/** 実践完了済みか（保存済み、または今回のセッションで完了して保存待ち）。 */
	UFUNCTION(BlueprintPure, Category = "Tutorial")
	bool IsTutorialCompleted(FName TutorialId) const;
	/** 保存に失敗して、ディスクへまだ書けていないTutorialの確認・完了があるか。 */
	bool HasUnsavedTutorialProgress() const;
	/**
	 * 保存待ちのTutorialの確認・完了を、最新の保存済み進行へ加えて保存し直します（Lobby到着など安全な時点の再試行用）。
	 * 保存待ちが無ければ書かずにtrue。他の保存済みの変更は最新のProgressを基準にするので上書きしません。
	 */
	bool SaveUnsavedTutorialProgress();
	/** Tutorialの自動表示がONか。初期設定はONで、進行セーブとは別の設定ファイルに保存します。 */
	UFUNCTION(BlueprintPure, Category = "Tutorial")
	bool IsAutoTutorialEnabled() const { return bAutoTutorialEnabled; }
	/**
	 * Tutorialの自動表示を切り替えて設定ファイルへ保存し、変わったときだけ通知します。
	 * OFFにしても確認済み・完了済みは追加しません。通知を受けたTutorialComponentが表示中・表示待ちを解除します。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	void SetAutoTutorialEnabled(bool bEnabled);
	/** Tutorial自動表示のON/OFFが変わったときの通知。 */
	FOnBoarAutoTutorialChanged OnAutoTutorialEnabledChanged;
	/** 構成済み4スロットのIDを即時保存します。空スロットも保存します。 */
	bool SaveGadgetLoadout(const TArray<FName>& Ids);
	/** Archive展示3枠だけを即時保存します。Clear・GameOverとは独立です。 */
	UFUNCTION(BlueprintCallable)
	bool SaveArchiveDisplays(const TArray<FName>& Ids);
	UFUNCTION(BlueprintCallable)
	bool AssignArchiveDisplay(int32 Slot, FName Id);
	UFUNCTION(BlueprintPure)
	TArray<FName> GetArchiveDisplayIds() const;
	/** 展示枠の保存内容が変わったことを通知する。 */
	UPROPERTY(BlueprintAssignable)
	FOnGadgetsUnlocked OnArchiveDisplaysChanged;
	UFUNCTION(BlueprintPure)
	bool IsStageUnlocked(const UStageConfig* Config) const;
	UFUNCTION(BlueprintPure)
	bool IsGadgetUnlocked(FName GadgetId) const;
	/** UEで順番を指定する実装済みガジェット一覧です。IDからClassを解決します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Progress")
	TArray<TSubclassOf<AGadgetBase>> GadgetCatalog;
	TSubclassOf<AGadgetBase> FindGadgetClass(FName Id) const;
	/** 全Stageの表示順一覧です。図鑑・展示・ステージ選択はこの一覧を正本として参照します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Progress")
	TArray<TObjectPtr<UStageConfig>> StageCatalog;
	/** WorldのGameInstanceのStageCatalogを返します。GameInstanceが無ければ空です。 */
	static const TArray<TObjectPtr<UStageConfig>>& GetStageCatalog(const UObject* WorldContext);
	/** 試用対象の変更を施設へ通知する。 */
	UPROPERTY(BlueprintAssignable)
	FOnGadgetsUnlocked OnTestGadgetChanged;
	UFUNCTION(BlueprintPure)
	int32 GetSpecialCoinCount() const;
	UFUNCTION(BlueprintPure)
	bool CanUnlockGadget(FName Id) const;
	UFUNCTION(BlueprintCallable)
	bool UnlockGadgetInLab(FName Id);
	UFUNCTION(BlueprintCallable)
	bool SelectTestGadget(FName Id);
	UFUNCTION(BlueprintPure)
	FName GetSelectedTestGadget() const;
	TSoftObjectPtr<UWorld> GetSelectedTestLevel() const;
	bool IsInGadgetLab() const;
	void ClearTestGadget();

private:
	friend class UBoarGadgetSubsystem;
	friend class FBoarGadgetProgressTest;
	friend class FBoarLoadoutTabsTest;
	friend class FBoarGadgetPortraitPresenterTest;
	friend class FBoarGadgetUnlockRevealTest;
	friend class FBoarGadgetHologramDisplayTest;
	friend class FBoarObjectiveGuideTest;
	friend class FBoarHubPortalGadgetLabelTest;
	friend class FBoarProgressResetTest;
	friend class FBoarProgressResetFailureTest;
	friend class FBoarTutorialSaveTest;
	friend class FBoarTutorialSaveFailureTest;
	friend class FBoarTutorialSettingsTest;
	friend class FBoarTutorialQueueTest;
	friend struct TutorialTests::FTutorialInstance;
	friend struct Stage01TutorialTests::FStage01Instance;
	friend class UBoarUIAuthoringLibrary;
	/**
	 * 候補をディスクへ保存し、成功したときだけ正本として公開します。
	 * bIncludeUnsavedTutorialは、保存待ちのTutorialの確認・完了を候補へ加えるか。進行の初期化だけは古い確認を混ぜないようfalseで呼びます。
	 * どちらでも保存に成功したら、購読者へ通知する前に保存待ちを空にします（加えた分は書けた・初期化では捨てる）。失敗時は残します。
	 */
	bool SaveCandidate(UBoarSaveGame* Candidate, bool bIncludeUnsavedTutorial = true);
	/** SaveTutorialAcknowledged・SaveTutorialCompletedの共通処理。bCompletedで記録先の集合を選びます。 */
	bool SaveTutorialId(FName TutorialId, bool bCompleted);
	void UpdateUnlockedGadgets(UBoarSaveGame* Candidate) const;
	/** 初期解放のガジェットだけを持つ、初回起動時と同じ進行を作ります。保存も公開もしません。 */
	UBoarSaveGame* CreateInitialProgress();
	/**
	 * 読めない既存セーブの生データを別スロットへ複製し、読み戻して一致を確認します。元のスロットは変更しません。
	 * 成功時だけtrueを返し、UnreadableSaveBackupNameを設定します。既存の退避スロットは上書きしません。
	 */
	bool BackupUnreadableSave();
	/** 読み込み済みの永続進行データの正本。保存成功時に差し替える。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarSaveGame> Progress;
	/** 既存セーブを読めず、退避もできなかったときにtrue。元のファイルを守るため全ての保存を禁止する。 */
	bool bSaveLoadFailed = false;
	/** 読めないセーブを退避したスロット名。Lobbyでの案内用で、新しい進行の保存に成功したら空にする。 */
	FString UnreadableSaveBackupName;
	/** 進行データを保存するスロット名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Progress")
	FString SaveSlotName = TEXT("REBoarGetch_Progress");
	/** 進行データを保存するローカルユーザー番号。 */
	UPROPERTY(EditDefaultsOnly, Category = "Progress")
	int32 SaveUserIndex = 0;
	/**
	 * 今回のセッションで確認したが、保存に失敗してディスクへ書けていないTutorialId。保存済みの事実（Progress）と区別して持つ。
	 * 次に成功した保存へ加え、成功したら空にする。Runの未確定情報とは無関係なのでClear失敗でも捨てない。
	 */
	TSet<FName> UnsavedAcknowledgedTutorialIds;
	/** 今回のセッションで実践完了したが、まだディスクへ書けていないTutorialId。 */
	TSet<FName> UnsavedCompletedTutorialIds;
	/** Tutorial自動表示のON/OFF。Init時に設定ファイルから読み、SetAutoTutorialEnabledで更新する。 */
	bool bAutoTutorialEnabled = true;
	/** Tutorial設定の保存先。通常はGameUserSettings.iniで、自動テストだけ一時ファイルへ差し替える。 */
	FString TutorialSettingsConfigFile;
};
