#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Stage/StageRunData.h"
#include "BoarSaveGame.generated.h"

/** 確定済み進行と即時保存する装備を保持します。挑戦中のHPや収容数は保存しません。 */
UCLASS()
class REBOARGETCH_API UBoarSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** 保存前のスナップショットとの差分を確定します。ディスクへの書き込みは行いません。 */
	void FreezeRunResult(FStageRunData& Run) const;
	/** 確定済みClear結果だけを候補データへ併合します。 */
	bool MergeClearedRun(const FStageRunData& Run);
	/**
	 * この進行（Clear直前の保存済みデータ）で、初回Clear報酬RewardCoinIdを付与できるかを返します。
	 * RewardCoinIdが有効で、保存済みSpecialCoinIdsに無いときだけtrue。
	 * StageのClear済み状態は見ないため、報酬導入前にClear済みの旧セーブでも、報酬ID未取得なら次のClearで付与します。
	 */
	bool CanGrantFirstClearReward(FName RewardCoinId) const;
	/** Archiveの展示枠数です。展示枠を扱う処理はすべてこの値を使います。 */
	static constexpr int32 ArchiveDisplaySlotCount = 3;
	/** 捕獲済みIDまたは空欄の展示枠を検証し、展示選択だけを変更します。 */
	bool SetArchiveDisplays(const TArray<FName>& Ids);
	/** 別枠展示中の個体はSwap。空欄も明示選択として保存します。 */
	bool AssignArchiveDisplay(int32 Slot, FName Id);
	/** 明示選択を優先し、未選択なら最近捕獲順の先頭から展示枠数分を返します。 */
	TArray<FName> ResolveArchiveDisplays() const;
	/** 登録済み個体を最近捕獲順（新しい順）に返します。CapturedBoarHistoryにない旧セーブの個体は古い履歴としてID昇順で末尾に並べます。 */
	TArray<FName> GetRecentCapturedBoarIds() const;
	/** 最近捕獲順。末尾が直近で、位置がそのまま単調増加の順序です（Clear時に収容中だった個体だけ末尾へ移動）。同時捕獲はID降順で並べ、新しい順に読むとID昇順になります。古いセーブのSetから順序を推測しません。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TArray<FName> CapturedBoarHistory;

	/** 展示枠ごとに保存した個体IDの配列。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TArray<FName> ArchiveDisplayBoarIds;

	/** 保存済みの展示枠があるかを旧セーブと区別するフラグ。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	bool bHasSavedArchiveDisplays = false;

	/** 図鑑に登録済みの捕獲個体IDの集合。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> CapturedBoarUniqueIds;

	/** 取得済みの特別コインIDの集合。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> SpecialCoinIds;

	/** クリア済みステージIDの集合。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> ClearedStageIds;

	/** 解放済みガジェットIDの集合。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> UnlockedGadgetIds;

	/** 装備枠ごとに保存したガジェットIDの配列。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TArray<FName> GadgetLoadout;

	/** 直近に挑戦したステージのID。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	FName LastAttemptedStageId;

	/** 保存済みの装備構成があるかを旧セーブと区別するフラグ。 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	bool bHasSavedLoadout = false;

	/**
	 * 説明を確認入力で閉じた、または時間経過型を最後まで表示し終えたTutorialIdの集合。
	 * 表示しただけ・中断・自動表示OFFでは追加しません。この項目の無い旧セーブは空として読み込みます。
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> AcknowledgedTutorialIds;

	/**
	 * 実際の操作成功・試用完了の通知で実践を完了したTutorialIdの集合。確認済みとは別の事実として扱います。
	 * Clear・コイン・ガジェット解放・装備はそれぞれの既存項目が正本なので、ここへ重ねて記録しません。
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly)
	TSet<FName> CompletedTutorialIds;
};
