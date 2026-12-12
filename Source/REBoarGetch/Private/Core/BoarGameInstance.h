#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Stage/StageRunData.h"
#include "BoarGameInstance.generated.h"

class UBoarSaveGame;
class UStageConfig;
class AGadgetBase;

/** ガジェット解放や展示設定など、進行データの個別トピックを引数なしで通知する型。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGadgetsUnlocked);

/** 保存に成功した進行データを公開した後、再取得を促すC++通知。 */
DECLARE_MULTICAST_DELEGATE(FOnBoarProgressChanged);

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
	 * 進行（クリア・捕獲履歴・図鑑・展示・特別コイン・ガジェット解放・装備・最後に挑戦したStage）を初回起動時の状態へ戻します。
	 * 新しい進行の保存に成功したときだけtrueを返し、メモリ上の進行も置き換えて通知します。失敗時はディスク・メモリとも元のままです。
	 * 音量などのユーザー設定と、読めないセーブの退避ファイルには触れません。取り消せないため、確認は呼び出し元が済ませてください。
	 */
	bool ResetProgress();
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
	friend class FBoarHubPortalGadgetLabelTest;
	friend class FBoarProgressResetTest;
	friend class FBoarProgressResetFailureTest;
	friend class UBoarUIAuthoringLibrary;
	bool SaveCandidate(UBoarSaveGame* Candidate);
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
};
