#pragma once

#include "CoreMinimal.h"
#include "LobbyArrivalTypes.generated.h"

/** ロビーへ着いた経路。経路ごとに転送演出の長さだけを変えます。 */
UENUM(BlueprintType)
enum class ELobbyArrivalSource : uint8
{
	/** 演出なし（施設ポータルからの帰還、直接のMap起動など）。 */
	None,
	/** タイトル画面から入場した。 */
	Title,
	/** ステージ（Result・GameOver・Pauseの退出）から帰還した。 */
	Stage
};

/** ロビー到着の転送演出の長さ（秒、実時間）。区間の中の割合はUBoarPlayerTransferProfileが持ちます。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FLobbyArrivalTiming
{
	GENERATED_BODY()

	/** 予兆→収束→フラッシュ・実体化までの転送区間の長さ（秒）。発光はこの区間の終わりで通常へ戻ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby Arrival", meta = (ClampMin = "0.1", ClampMax = "3", Units = "s"))
	float TransferDuration = .75f;

	/** 実体化の後、残留粒子と光が消えるまでの余韻（秒）。終わった時点で操作を解放します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby Arrival", meta = (ClampMin = "0", ClampMax = "2", Units = "s"))
	float SettleDuration = .4f;
};

/** ロビー到着演出が使う遷移オプション。経路の判定だけに使い、SaveDataには残しません。 */
namespace BoarLobbyArrival
{
	/** OpenLevelのOptionsに付けるキー（例: "BoarArrival=Title"）。 */
	inline const TCHAR* const TravelOptionKey = TEXT("BoarArrival");
	/** タイトルからの入場を表す値。 */
	inline const TCHAR* const TitleOptionValue = TEXT("Title");
	/** ステージからの帰還を表す値。 */
	inline const TCHAR* const StageOptionValue = TEXT("Stage");

	/** "BoarArrival=Title" 形式のOptions文字列を作ります。 */
	REBOARGETCH_API FString MakeTravelOptions(ELobbyArrivalSource Source);

	/** OpenLevelのOptions文字列から経路を求めます。キーが無い・値が不明ならNoneです。 */
	REBOARGETCH_API ELobbyArrivalSource ParseTravelOptions(const FString& Options);
}
