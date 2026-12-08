#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Presentation/StageIntroductionTypes.h"
#include "PlayerTransferProfile.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;

/** NS_PlayerTransfer と M_PlayerTransferForm / M_PlayerTransferScan へ渡すパラメータ名（転送を使う各演出で共通）。 */
namespace BoarPlayerTransferParam
{
	// ---- Niagara（User Parameter） ----
	inline const FName Color(TEXT("User.Color"));
	inline const FName CoreColor(TEXT("User.CoreColor"));
	inline const FName Radius(TEXT("User.Radius"));
	inline const FName Height(TEXT("User.Height"));
	inline const FName FormTime(TEXT("User.FormTime"));
	inline const FName FlashTime(TEXT("User.FlashTime"));
	inline const FName ScanDuration(TEXT("User.ScanDuration"));
	inline const FName TailDuration(TEXT("User.TailDuration"));

	// ---- Material ----
	inline const FName GlowColor(TEXT("GlowColor"));
	inline const FName GridColor(TEXT("GridColor"));
	inline const FName GlowAmount(TEXT("GlowAmount"));
	inline const FName DissolveProgress(TEXT("DissolveProgress"));
	inline const FName ScanProgress(TEXT("ScanProgress"));
	/** 0：スキャン線より下がグリッド（到着の実体化）。1：線より上がグリッド（ステージクリアの転送で消える側）。 */
	inline const FName ScanReverse(TEXT("ScanReverse"));
	inline const FName MinZ(TEXT("CaptureMinZ"));
	inline const FName HeightRange(TEXT("CaptureHeight"));
}

// ロビー到着（タイトル→ロビー、ステージ→ロビー）・ステージ開始演出の転送区間と、ステージクリアの転送（消える側）で、
// 同じ見た目・音を使うための共有設定です。
// 区間の長さ（秒）は使う側の演出が決め、ここでは区間の中の割合・色・アセットだけを持ちます。
// 値の正本はこのDataAsset（DA_PlayerTransfer）で、各演出BPは参照だけを持ちます。
/** プレイヤーの転送・実体化演出（Niagara・Material・SE・区間の中の割合）の共有設定。 */
UCLASS(BlueprintType)
class REBOARGETCH_API UBoarPlayerTransferProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	// ---- Niagara ----
	/** 足元のリング・収束する光・フラッシュ・残留粒子（NS_PlayerTransfer）。未設定ならVFXなしで実体化だけ行います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	TObjectPtr<UNiagaraSystem> TransferVFX;

	/** VFXの半径・高さに掛ける倍率（プレイヤーのCapsuleとMeshの高さが基準）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX", meta = (ClampMin = "0.1"))
	float VFXScale = 1.2f;

	/** VFXの発生位置をプレイヤーの足元からワールドZ方向へ上げる距離（cm）。地面とのZファイティングを避けます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX", meta = (Units = "cm"))
	float VFXLift = 2.f;

	/** 実体化（スキャン）の後、残留粒子と光が消えるまでの時間（秒、実時間）。スキャンの長さと足してNiagaraのUser.TailDurationへ渡します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX", meta = (ClampMin = "0", Units = "s"))
	float VFXTailDuration = .5f;

	/** 外側の光の色（シアン）。VFX・ホログラムの色に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor Color = FLinearColor(.02f, .8f, 1.f);

	/** 中心・フラッシュ・実体化の発光の色（白に近い青白）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor CoreColor = FLinearColor(.75f, 1.f, 1.f);

	// ---- Material ----
	/** グリッド状に現れる発光した輪郭（M_PlayerTransferForm、同じ姿勢の代理Meshへ掛けます）。未設定なら形成を省き、実体化から始めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Material")
	TObjectPtr<UMaterialInterface> HologramMaterial;

	/**
	 * 実体化の間と残留区間に元のMeshへ重ねるOverlay（M_PlayerTransferScan）。頭から足元へ下りるスキャン線より下はグリッドの輪郭、
	 * 通った所は白に近い発光で、残留区間で引いていきます。未設定なら発光なしで通常の見た目に戻します。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Material")
	TObjectPtr<UMaterialInterface> GlowMaterial;

	/** 転送区間の中の区切り（輪郭形成の開始・実体化＝フラッシュとスキャンの開始。区間の長さに対する割合）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Timing")
	FStageIntroductionTransferTiming Timing;

	// ---- Audio ----
	/** 転送の開始（予兆）で鳴らすSE。未設定なら鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Audio")
	TObjectPtr<USoundBase> StartSound;

	/** 実体化（フラッシュ）の瞬間に鳴らすSE。未設定なら鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Audio")
	TObjectPtr<USoundBase> MaterializeSound;
};
