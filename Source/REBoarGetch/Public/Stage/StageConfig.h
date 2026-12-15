#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "StageConfig.generated.h"

class UTexture2D;
class UWorld;
class ABoarBase;
class ABoarStagePreviewActor;
class USoundBase;

/** 永続個体IDと、Level上の固定SpawnPoint IDを結び付ける定義です。 */
USTRUCT(BlueprintType)
struct FBoarSpawnDefinition
{
	GENERATED_BODY()

	/** 捕獲記録・NEW判定に使う固定個体ID。例：Stage01_Boar_001。再挑戦・再起動でも変更せず、他個体と重複させません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName BoarUniqueId;

	/** この個体として生成するABoarBase派生Class。使用するイノシシBPを指定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSubclassOf<ABoarBase> BoarClass;

	/** 配置先LevelのABoarSpawnPointに設定したID。例：Spawn_A。配列順・Actor取得順ではなくIDで位置を対応付けます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName SpawnPointId;

	/** 図鑑表示用の個体名。未登録の文面をUI側で推測しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encyclopedia")
	FText EncyclopediaName;

	/** 図鑑の個体説明。表示する紹介文を設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encyclopedia", meta = (MultiLine = "true"))
	FText EncyclopediaDescription;

	/** 図鑑の特徴説明。個体の性質・行動など、表示する文面を設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encyclopedia", meta = (MultiLine = "true"))
	FText EncyclopediaTraits;

	/** 図鑑で表示する個体写真。未登録の素材をUI側で推測しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encyclopedia")
	TSoftObjectPtr<UTexture2D> EncyclopediaPhoto;

	/** 展示専用のIdleを指定します。歩行・攻撃AnimBPは展示で使用しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encyclopedia")
	TSoftObjectPtr<class UAnimSequence> ArchiveIdleAnimation;
};

/** 特別コインの固定IDと配置地点です。 */
USTRUCT(BlueprintType)
struct FSpecialCoinDefinition
{
	GENERATED_BODY()

	/** 取得記録に使う固定ID。例：Stage01_Coin_001。再挑戦・再起動でも変更せず、保存済みの取得IDは再出現させません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName SpecialCoinId;

	/** 配置先LevelのABoarSpawnPointに設定したID。例：CoinSpawn_A。コインの配置位置を安定したIDで参照します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName SpawnPointId;
};

/** 解放状態は保存せず、クリア済みStage IDから導出します。 */
USTRUCT(BlueprintType)
struct FStageUnlockCondition
{
	GENERATED_BODY()

	/** 解放に必要なクリア済みStageId。Noneなら初期解放。例：Stage02の解放条件にStage01を指定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName RequiredClearedStageId;
};

// ロビー表示、遷移先、出現個体、コイン、クリア目標、解放条件を設定します。挑戦中の状態はStageRunData、永続進行はGameInstance / SaveGameが管理します。
/** Stage固有の静的設定をまとめるDataAssetです。 */
UCLASS(BlueprintType)
class REBOARGETCH_API UStageConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** セーブ・解放判定に使う固定Stage ID。例：Stage01。表示名とは独立し、再挑戦・再起動でも変更しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Identity")
	FName StageId;

	/** Stage選択UIに表示するステージ名。永続IDのStageIdとは別に設定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Display")
	FText DisplayName;

	/** ロビーUIへ表示するステージ説明です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Display", meta = (MultiLine = "true"))
	FText Description;

	/** Stage選択決定時に実際にロードするLevel。対応するステージのMapアセットを指定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Travel")
	TSoftObjectPtr<UWorld> Level;

	/** ロビーUIへ表示する任意のサムネイルです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Display")
	TSoftObjectPtr<UTexture2D> Thumbnail;

	/** Stage選択UIの情報パネル小枠に表示する、ステージ内を撮影した写真です。ジオラマとは別に表示します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Display")
	TSoftObjectPtr<UTexture2D> Photo;

	/** Stage選択UI用の任意の軽量3DミニチュアClass。表示できない場合はThumbnailを代替表示に使用します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Display")
	TSoftClassPtr<ABoarStagePreviewActor> PreviewActorClass;

	/** Clearに必要な現在の檻収容数。累計捕獲回数ではなく、檻破壊による解放で減る現在数を判定します。0以下は判定無効。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Clear", meta = (ClampMin = "0"))
	int32 TargetCaptureCount = 0;

	/** 個体ごとの固定ID・Class・出現地点を設定します。1要素が1体。空なら自動生成しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Spawn", meta = (TitleProperty = "BoarUniqueId"))
	TArray<FBoarSpawnDefinition> BoarSpawnDefinitions;
	/** コインごとの固定ID・配置地点。取得済みIDは再出現させません。生成にはGameModeのSpecialCoinClassも設定します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Spawn", meta = (TitleProperty = "SpecialCoinId"))
	TArray<FSpecialCoinDefinition> SpecialCoinDefinitions;
	/**
	 * 初回Clear報酬の特別コインID（例：Stage01_Coin_FirstClearReward）。このStageをClearしたとき、報酬IDが未取得ならClear結果へ1回だけ含めます。
	 * 通常は初回Clearで付与し、報酬導入前にClear済みのセーブでは次のClearで付与します。
	 * フィールドには生成せず、SpecialCoinDefinitionsのIDとは別の安定IDにします。Noneなら報酬なし（報酬を持たないStageは未設定のまま）。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Clear")
	FName FirstClearRewardSpecialCoinId;
	/** 指定Stageのクリア状態による解放条件。RequiredClearedStageIdがNoneなら初期解放。捕獲数・コイン数は条件に含めません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Unlock")
	FStageUnlockCondition UnlockCondition;

	/** Stage BGM。Playing開始時にフェードインし、Playing中はループします。未設定なら前LevelのBGMを止めて無音にします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Audio")
	TObjectPtr<USoundBase> StageBGM;

	/** Stage BGMのフェードイン時間です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Audio", meta = (ClampMin = "0.0", Units = "s"))
	float StageBGMFadeInSeconds = 1.5f;

	/** Stage読み込み時、前のLevel（Lobby等）から続くBGMを止めるフェードアウト時間です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "REBoarGetch|Stage|Audio", meta = (ClampMin = "0.0", Units = "s"))
	float PreviousBGMFadeOutSeconds = 0.5f;

	/** 個体定義から設定上の出現数を返します。Level上の地点の存在・ID重複は検証しません。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|Stage|Spawn")
	int32 GetTotalBoarSpawnCount() const;

	/**
	 * このStageで取得できる特別コインIDの重複しない一覧です（フィールド配置用→初回Clear報酬の順、Noneは除外）。
	 * Stage選択の総数・取得数はこの一覧とSaveDataを照合します。
	 */
	TArray<FName> GetAllSpecialCoinIds() const;

#if WITH_EDITOR
	/** 初回Clear報酬IDがフィールド配置用のIDと重複していないかを検証します。 */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
