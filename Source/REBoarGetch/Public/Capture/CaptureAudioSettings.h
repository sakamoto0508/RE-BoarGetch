#pragma once

#include "CoreMinimal.h"
#include "CaptureAudioSettings.generated.h"

/** 捕獲音の演出調整値。CapturePresentationComponentが所有し、Helperには値だけを渡します。 */
USTRUCT()
struct FCaptureAudioSettings
{
	GENERATED_BODY()

	/** 網命中音の演出音量倍率。 */
	UPROPERTY(EditAnywhere, Category="Impact", meta=(ClampMin="0", UIMax="2"))
	float ImpactVolume = 1.f;

	/** 網命中音のランダムピッチ倍率の下端。 */
	UPROPERTY(EditAnywhere, Category="Impact", meta=(ClampMin="0.001", UIMax="2"))
	float ImpactPitchMin = .97f;

	/** 網命中音のランダムピッチ倍率の上端。 */
	UPROPERTY(EditAnywhere, Category="Impact", meta=(ClampMin="0.001", UIMax="2"))
	float ImpactPitchMax = 1.03f;

	/** 単体・複数体の確定音に共通する演出音量倍率。 */
	UPROPERTY(EditAnywhere, Category="Confirm", meta=(ClampMin="0", UIMax="2"))
	float ConfirmVolume = 1.f;

	/** 転送音の開始時の演出音量倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Volume", meta=(ClampMin="0", UIMax="2"))
	float BaseVolume = .12f;

	/** 包み込み区間で加える音量倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Volume", meta=(UIMin="-1", UIMax="1"))
	float VolumeEnvelop = .23f;

	/** 上昇区間で加える音量倍率。収束区間では全体を無音まで下げます。 */
	UPROPERTY(EditAnywhere, Category="Transfer Volume", meta=(UIMin="-1", UIMax="1"))
	float VolumeRise = .47f;

	/** 転送音の開始時のピッチ倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Pitch", meta=(ClampMin="0.001", UIMax="2"))
	float BasePitch = .78f;

	/** 包み込み区間で加えるピッチ倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Pitch", meta=(UIMin="-1", UIMax="1"))
	float PitchEnvelop = .12f;

	/** 上昇区間で加えるピッチ倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Pitch", meta=(UIMin="-1", UIMax="1"))
	float PitchRise = .53f;

	/** 収束区間で加えるピッチ倍率。 */
	UPROPERTY(EditAnywhere, Category="Transfer Pitch", meta=(UIMin="-1", UIMax="1"))
	float PitchCollapse = .13f;

	/** 転送音の開始時のローパスのカットオフ周波数（Hz）。 */
	UPROPERTY(EditAnywhere, Category="Transfer Low Pass", meta=(ClampMin="0", UIMax="20000", Units="Hz"))
	float BaseLowPass = 450.f;

	/** 包み込み区間で加えるカットオフ周波数（Hz）。 */
	UPROPERTY(EditAnywhere, Category="Transfer Low Pass", meta=(UIMin="-20000", UIMax="20000", Units="Hz"))
	float LowPassEnvelop = 350.f;

	/** 上昇区間で加えるカットオフ周波数（Hz）。 */
	UPROPERTY(EditAnywhere, Category="Transfer Low Pass", meta=(UIMin="-20000", UIMax="20000", Units="Hz"))
	float LowPassRise = 2600.f;

	/** 収束区間で差し引くカットオフ周波数（Hz）。 */
	UPROPERTY(EditAnywhere, Category="Transfer Low Pass", meta=(UIMin="-20000", UIMax="20000", Units="Hz"))
	float LowPassCollapse = 650.f;
};
