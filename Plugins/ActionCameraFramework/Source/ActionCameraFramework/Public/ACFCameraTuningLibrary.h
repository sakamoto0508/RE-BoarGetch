#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ACFCameraTuning.h"
#include "ACFCameraTuningLibrary.generated.h"

class APlayerController;

/**
 * Blueprint からの実行時のカメラの調整（README の調整の章）。Development ビルドのみ（Shipping では NotAvailable）。
 * Request = プレイヤーの生きているカメラの要求。無効なハンドル（既定）はプレイヤーの有効な要求を意味する。
 * ここにはプリセットの Asset に書くものは無い: 要求は Stop まで自分のコピーで動く。
 */
UCLASS()
class ACTIONCAMERAFRAMEWORK_API UACFCameraTuningLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 要求の調整を始める（既にそうなら Ok）。そのカメラは飛んだりリセットされたりせずに動き続ける。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Start ACF Camera Tuning", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult StartCameraTuning(APlayerController* PlayerController, const FACFCameraRequestHandle& Request);

	/** 調整を終える: 要求はプリセットの Asset に戻り（調整した値は捨てる）、カメラの状態は保つ。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Stop ACF Camera Tuning", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult StopCameraTuning(APlayerController* PlayerController, const FACFCameraRequestHandle& Request);

	/** 今の値（Value）と Asset の値（Original Value）。調整していなくても使える（どちらも Asset の値）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Get ACF Camera Tuning Value", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult GetCameraTuningValue(APlayerController* PlayerController, const FACFCameraRequestHandle& Request, EACFCameraTuningParameter Parameter,
		FACFCameraTuningValue& Value, int32 NodeIndex = -1);

	/** 値を設定する（スカラーのパラメータは X を使う）。次のカメラ更新から適用する。Node Index -1 = それを持つ最初のノード。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Set ACF Camera Tuning Value", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult SetCameraTuningValue(APlayerController* PlayerController, const FACFCameraRequestHandle& Request, EACFCameraTuningParameter Parameter,
		FVector Value, int32 NodeIndex = -1);

	/** パラメータ1つ・調整できる全てのパラメータを Asset の値に戻す（調整は続く）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Reset ACF Camera Tuning Value", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult ResetCameraTuningValue(APlayerController* PlayerController, const FACFCameraRequestHandle& Request, EACFCameraTuningParameter Parameter,
		int32 NodeIndex = -1);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Reset All ACF Camera Tuning Values", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult ResetAllCameraTuningValues(APlayerController* PlayerController, const FACFCameraRequestHandle& Request);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Tuning", meta = (DisplayName = "Get ACF Camera Tuning Status", AutoCreateRefTerm = "Request"))
	static FACFCameraTuningStatus GetCameraTuningStatus(APlayerController* PlayerController, const FACFCameraRequestHandle& Request);

	/** プレイヤーの生きているカメラの要求（読み取り専用）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Get ACF Camera Requests"))
	static TArray<FACFCameraRequestInfo> GetCameraRequests(APlayerController* PlayerController);

	/** 要求のプリセットのノードと、その調整できるパラメータ。Node Index は調整の呼び出しが受け取るもの。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Tuning", meta = (DisplayName = "Get ACF Camera Tuning Nodes", AutoCreateRefTerm = "Request"))
	static EACFCameraTuningResult GetCameraTuningNodes(APlayerController* PlayerController, const FACFCameraRequestHandle& Request, TArray<FACFCameraTuningNodeInfo>& Nodes);
};
