#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Presentation/Transfer/BoarDataSquash.h"
#include "Presentation/Common/BoarEase.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"
#include "PlayerTransferProfile.generated.h"

class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;

/** NS_PlayerTransfer と M_PlayerTransferForm / M_PlayerTransferScan へ渡すパラメータ名（転送を使う各演出で共通）。 */
namespace BoarPlayerTransferParam
{
	// ---- Niagara（User Parameter） ----
	inline const FName Color(TEXT("User.Color"));
	inline const FName CoreColor(TEXT("User.CoreColor"));
	/** 色のメリハリ用の色（Profileの同名の色。転送の各Niagaraへ同じ値を渡す）。 */
	inline const FName DeepColor(TEXT("User.DeepColor"));
	inline const FName SkyColor(TEXT("User.SkyColor"));
	inline const FName GreenColor(TEXT("User.GreenColor"));
	inline const FName LightGreenColor(TEXT("User.LightGreenColor"));
	inline const FName Radius(TEXT("User.Radius"));
	inline const FName Height(TEXT("User.Height"));
	inline const FName FormTime(TEXT("User.FormTime"));
	inline const FName FlashTime(TEXT("User.FlashTime"));
	inline const FName ScanDuration(TEXT("User.ScanDuration"));
	/** スキャンのリングが下り始める時刻（到着ではFlashTimeと同じ。消える側は輪郭のスキャンの開始）。 */
	inline const FName ScanTime(TEXT("User.ScanTime"));
	inline const FName TailDuration(TEXT("User.TailDuration"));
	/** フラッシュと拡がるリングの大きさの倍率（到着は1のまま。消える側は Departure.FlashScale）。 */
	inline const FName FlashScale(TEXT("User.FlashScale"));
	/** フラッシュで飛び散る火花・昇る光の粒の数（int）。消える側は Departure.SparkCount / MoteCount を渡す。 */
	inline const FName SparkCount(TEXT("User.SparkCount"));
	inline const FName MoteCount(TEXT("User.MoteCount"));

	// ---- Niagara（NS_PlayerTransferCompress：消える側の圧縮とデータ転送） ----
	/** 潰れ始めから、データの塊が弾けて上空へ送られるまでの秒数。 */
	inline const FName BurstTime(TEXT("User.BurstTime"));
	/** 潰れ始めから、横にも圧縮され始めるまでの秒数（＝縦に潰れる時間）。 */
	inline const FName SquashDuration(TEXT("User.SquashDuration"));

	// ---- Niagara（NS_PlayerTransferExpand：現れる側のデータ到着と展開） ----
	/** 生成から、データの塊が届いて広がり始めるまでの秒数。 */
	inline const FName ArriveTime(TEXT("User.ArriveTime"));
	/** データの塊が広がって元の大きさに戻るまでの秒数。 */
	inline const FName ExpandDuration(TEXT("User.ExpandDuration"));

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

/**
 * 消える側（ステージクリア・Boarの捕獲）の転送：グリッドの輪郭が頭から足元へのスキャンで形成され、完成した瞬間に一気に潰れて
 * 圧縮され、データの塊になって上空へ送られる。時間とEaseはDOTweenと同じ考え方で調整します。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarPlayerTransferDeparture
{
	GENERATED_BODY()

	/** 頭から足元へのスキャンでグリッドの輪郭が形成される時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ClampMin = "0.01", Units = "s"))
	float ScanDuration = .15f;

	/** 輪郭が完成してから潰れ始めるまでの間（秒）。0で完成と同時に潰れます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ClampMin = "0", Units = "s"))
	float SquashDelay = 0.f;

	/** 縦に潰れる時間とEase（InBack ならいったん少し伸びてから潰れる）。横はこの間に Bulge 倍まで膨らみます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure")
	FBoarTweenSettings Squash = FBoarTweenSettings(.18f, EBoarEase::InBack);

	/** 潰れきった後、横にも縮んでデータの塊になる時間とEase。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure")
	FBoarTweenSettings Compress = FBoarTweenSettings(.1f, EBoarEase::InCubic);

	/** 潰れ・圧縮の大きさと、潰れていく中心の高さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ShowOnlyInnerProperties))
	FBoarDataSquashShape Shape;

	/** データの塊が弾ける瞬間のフラッシュと拡がるリング（NS_PlayerTransfer）の大きさの倍率。勝利カメラは近いので到着より小さくします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ClampMin = "0"))
	float FlashScale = .15f;

	/** 潰れ・圧縮・データの塊・上空へのビームとデータ片（NS_PlayerTransferCompress、潰れる中心に出します）。未設定なら形だけ潰れます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure")
	TObjectPtr<UNiagaraSystem> CompressVFX;

	/** 消える側で共通VFX（NS_PlayerTransfer）が弾けた瞬間に飛ばす火花の数。消えた後の残留はCompress VFXが出すため既定は0。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ClampMin = "0"))
	int32 SparkCount = 0;

	/** 消える側で共通VFX（NS_PlayerTransfer）が弾けた瞬間に出す、昇る光の粒の数。既定は0（残留はCompress VFX）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Departure", meta = (ClampMin = "0"))
	int32 MoteCount = 0;

	/** スキャンの開始から、データの塊が弾けて消えるまでの秒数。 */
	float GetTotalDuration() const { return ScanDuration + SquashDelay + Squash.Duration + Compress.Duration; }
	/** スキャンの開始から、潰れ始めるまでの秒数。 */
	float GetSquashStart() const { return ScanDuration + SquashDelay; }

	/**
	 * 決まった長さ（Window秒）に収めた設定を返します（Boarの捕獲のように、弾ける時刻がGameplayで決まっている場合）。
	 * 長すぎるときは各区間を同じ割合で縮め、短いときは余りを潰れ始めるまでの間に足します。
	 */
	FBoarPlayerTransferDeparture FitTo(float Window) const;
};

/**
 * 現れる側（ステージ開始・ロビー到着）の転送：消える側の逆。データの塊が届き、横へ広がり、縦に戻ってグリッドの輪郭になり、
 * 頭から足元へのスキャンで実体化する。展開は実体化（フラッシュ）の時刻にちょうど終わるように始まります。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarPlayerTransferArrival
{
	GENERATED_BODY()

	/** データの塊から横へ広がる（縦は潰れた高さまで戻る）時間とEase。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arrival")
	FBoarTweenSettings Decompress = FBoarTweenSettings(.1f, EBoarEase::OutCubic);

	/** 潰れた形から元の大きさへ戻る時間とEase（OutBack なら少し伸びてから戻る）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arrival")
	FBoarTweenSettings Unsquash = FBoarTweenSettings(.15f, EBoarEase::OutBack);

	/** データの塊・潰れた形の大きさと、広がる中心の高さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arrival", meta = (ShowOnlyInnerProperties))
	FBoarDataSquashShape Shape;

	/** 上空からのビーム・落ちてくるデータ片・データの塊・広がる体へ集まるデータ片（NS_PlayerTransferExpand、広がる中心に出します）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arrival")
	TObjectPtr<UNiagaraSystem> ExpandVFX;

	/** 展開（データの塊が届いてから元の大きさに戻るまで）の秒数。 */
	float GetDuration() const { return Decompress.Duration + Unsquash.Duration; }
};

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

	/** 濃い水色。光柱の芯・拡がるリング・光の筋の一部など、色を締める所に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor DeepColor = FLinearColor(0.f, .35f, 1.f);

	/** 水色。光の筋・データ片の一部に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor SkyColor = FLinearColor(.3f, .75f, 1.f);

	/** 緑。光の粒・光の筋の一部に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor GreenColor = FLinearColor(.05f, .8f, .3f);

	/** ライトグリーン。光の玉・光の柱を包む光、スキャンのリングなどに使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|VFX")
	FLinearColor LightGreenColor = FLinearColor(.45f, 1.f, .5f);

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

	/** 消える側（ステージクリア・Boarの捕獲）の、輪郭の形成・潰れ・圧縮・データ転送。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Departure", meta = (ShowOnlyInnerProperties))
	FBoarPlayerTransferDeparture Departure;

	/** 現れる側（ステージ開始・ロビー到着）の、データの到着・展開（消える側の逆）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Transfer|Arrival", meta = (ShowOnlyInnerProperties))
	FBoarPlayerTransferArrival Arrival;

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

	/** このProfileの色（Color・CoreColor・DeepColor・SkyColor・GreenColor・LightGreenColor）を転送のNiagaraのUser Parameterへ渡します。 */
	void ApplyColors(UNiagaraComponent& VFX) const;
};
