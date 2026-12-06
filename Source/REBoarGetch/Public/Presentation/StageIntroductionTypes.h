#pragma once

#include "CoreMinimal.h"
#include "StageIntroductionTypes.generated.h"

class UCurveFloat;

/** ステージ開始演出の再生モード。演出の長さと見せる段階だけを変え、Gameplayの開始条件は変えません。 */
UENUM(BlueprintType)
enum class EStageIntroductionMode : uint8
{
	/** まだクリアしていないStageへの入場。全景・特徴的な場所・転送・TPS復帰をすべて見せます。 */
	FirstVisit,
	/** クリア済みStageへの再入場。全景を短く見せ、転送を中心にします。 */
	Replay,
	/** GameOverからのRetry。全景を省き、転送からTPS復帰までを短く見せます。 */
	Retry
};

/** ステージ開始演出の段階。 */
UENUM(BlueprintType)
enum class EStageIntroductionPhase : uint8
{
	/** Level遷移の画面効果が終わるのを待っています（演出の時間は進めません）。 */
	WaitingTransition,
	/** ステージ全景のカメラです。 */
	Overview,
	/** 特徴的な場所のカットインです。 */
	Landmark,
	/** プレイヤーの転送と実体化です。 */
	Transfer,
	/** 演出カメラから通常TPSカメラへ戻すブレンドです。 */
	CameraReturn,
	/** 完了を通知済みです（タイトルUIの余韻だけが残ります）。 */
	Finished
};

/** モードごとの演出構成。秒は実時間です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FStageIntroductionModeSettings
{
	GENERATED_BODY()

	/** ステージ全景のカットを見せるか。CameraRigが無いStageでは常に省きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction")
	bool bPlayOverview = true;

	/** 全景カットの長さに掛ける倍率（CameraRigのDurationに対する倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0.1", ClampMax = "2"))
	float OverviewTimeScale = 1.f;

	/** 特徴的な場所のカットを最大何カット見せるか（0で省略）。CameraRigに登録された順に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0", ClampMax = "2"))
	int32 MaxLandmarkShots = 2;

	/** 転送（足元のリング → 光柱と粒子 → 下から形成 → 実体化）にかける時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0.2", ClampMax = "3"))
	float TransferDuration = .9f;

	/** 演出カメラから通常TPSカメラへ戻すブレンド時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0.1", ClampMax = "2"))
	float CameraReturnDuration = .7f;
};

// 足元のリング → 光柱と粒子の立ち上がりは転送VFX（Niagara）の中の時間で進み、C++はVFXを転送の開始時に1回だけ出します。
/** 転送の中の区切り。TransferDurationに対する割合（0～1）で持ち、モードの長さが変わっても比率を保ちます。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FStageIntroductionTransferTiming
{
	GENERATED_BODY()

	/** ホログラムの身体が下から形成され始める割合（それまではリングと光柱だけ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0", ClampMax = "1"))
	float FormStart = .389f;

	/** ホログラムから通常の見た目へ実体化し始める割合（形成はここで完了）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage Introduction", meta = (ClampMin = "0", ClampMax = "1"))
	float SolidifyStart = .722f;
};

/** CameraRigの1カット。位置と注視点はCameraRigのローカル座標（cm）です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FStageIntroductionCameraShot
{
	GENERATED_BODY()

	/** カット開始時のカメラ位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (MakeEditWidget))
	FVector StartLocation = FVector(-1500, 0, 1200);

	/** カット終了時のカメラ位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (MakeEditWidget))
	FVector EndLocation = FVector(-1200, 0, 1000);

	/** カット開始時の注視点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (MakeEditWidget))
	FVector StartLookAt = FVector::ZeroVector;

	/** カット終了時の注視点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (MakeEditWidget))
	FVector EndLookAt = FVector::ZeroVector;

	/** カット開始時の水平FOV（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (ClampMin = "20", ClampMax = "120"))
	float StartFOV = 70.f;

	/** カット終了時の水平FOV（度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (ClampMin = "20", ClampMax = "120"))
	float EndFOV = 64.f;

	/** カットの長さ（秒、実時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot", meta = (ClampMin = "0.1", ClampMax = "5"))
	float Duration = .8f;

	/** 開始→終了の進み方（入力・出力とも0～1）。未設定ならEase In/Outです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shot")
	TObjectPtr<UCurveFloat> MotionCurve;
};

/** ステージ開始演出が使う遷移オプション。Retryの判定だけに使い、SaveDataには残しません。 */
namespace BoarStageIntroduction
{
	/** OpenLevelのOptionsに付けるキー（例: "BoarIntro=Retry"）。 */
	inline const TCHAR* const TravelOptionKey = TEXT("BoarIntro");
	/** GameOverからのRetryを表す値。 */
	inline const TCHAR* const RetryOptionValue = TEXT("Retry");
}
