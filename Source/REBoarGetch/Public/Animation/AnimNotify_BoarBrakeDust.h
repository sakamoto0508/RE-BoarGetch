#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_BoarBrakeDust.generated.h"

class UNiagaraSystem;

// 切り返しの判断（Gameplay）とは結合せず、アニメーションの接地タイミングだけで発生します。見た目の差し替えはNiagaraとこのNotifyの設定で行います。足のBoneの真下を調べ、地面が近くに無い（空中）・捕獲済み・ステージ進行中でない場合は出しません。
// 土煙は「減速直前の移動方向」を中心に扇状へ広げます。方向はNotify発火時のOwnerの水平速度から取り、遅すぎるときだけActorの正面を使います（ResolveBrakeDirection）。
/** 蹄が地面を踏み込むフレームに置き、足元の地面から減速直前の進行方向へ扇状に土煙を出すAnimNotifyです。 */
UCLASS(meta = (DisplayName = "Boar Brake Dust"))
class REBOARGETCH_API UAnimNotify_BoarBrakeDust : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_BoarBrakeDust();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	/**
	 * 土煙を広げる中心方向（World Space、地面の接平面上の単位ベクトル）を返します。
	 * 水平速度がMinSpeed（cm/s）以上なら速度の向き、未満ならFallbackForwardを使い、どちらも地面へ投影してから正規化します。
	 * GroundNormalがゼロに近い場合は真上とみなします。どの候補も地面と平行な成分を持たない場合は、地面の接平面上の任意の単位ベクトルを返します（ゼロベクトルは返しません）。
	 */
	static FVector ResolveBrakeDirection(const FVector& Velocity, const FVector& FallbackForward, const FVector& GroundNormal,
		float MinSpeed);

protected:
	/** 発生させる土煙です。粒子数・大きさ・寿命・色・扇の角度・初速の既定値はNiagara側のUser Parameterで調整します。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust")
	TObjectPtr<UNiagaraSystem> DustSystem;

	/** 接地位置を取る足のBoneです（蹄の先端に近いBone）。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust")
	FName FootBone = TEXT("frontleg2");

	/** 足の真下に地面を探す距離（cm）です。これより地面が遠ければ空中とみなして出しません。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust", meta = (ClampMin = "1.0", Units = "Centimeters"))
	float MaxGroundDistance = 25.0f;

	/** 発生位置のずれ（cm）です。X=土煙を広げる方向・Z=地面の法線・Y=その右の座標系で足します。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust")
	FVector LocationOffset = FVector::ZeroVector;

	/** 土煙全体の強さ（粒の大きさと広がる距離）の倍率です。NiagaraのUser.Strengthへ渡します。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust", meta = (ClampMin = "0.0"))
	float Scale = 1.0f;

	/** 速度の向きを土煙の方向に使う最低の水平速度（cm/s）です。これ未満はほぼ止まっているとみなし、Actorの正面を使います。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust", meta = (ClampMin = "0.0", Units = "CentimetersPerSecond"))
	float MinDirectionSpeed = 50.0f;

	/** 粒子数・大きさ・寿命・色をこのNotifyで上書きするかです。無効ならNiagaraのUser Parameterの既定値を使います。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust|Override")
	bool bOverrideParameters = false;

	/** 接地1回で生成する土煙の数です（左右の前脚それぞれで1回ずつ発生します）。初期値はNiagaraの既定値と同じです。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust|Override", meta = (EditCondition = "bOverrideParameters", ClampMin = "0"))
	int32 SpawnCount = 11;

	/** 土煙の最大サイズの倍率（1でSM_BoarDustPuffの半径約10cm）です。初期値はNiagaraの既定値と同じです。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust|Override", meta = (EditCondition = "bOverrideParameters", ClampMin = "0.0"))
	float SizeScale = 1.3f;

	/** 土煙の最長の表示時間（秒）です。最短はこの80%です。初期値はNiagaraの既定値と同じです。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust|Override", meta = (EditCondition = "bOverrideParameters", ClampMin = "0.05", Units = "Seconds"))
	float Lifetime = 0.65f;

	/** 土煙の色（不透明Materialのためalphaは使いません）。初期値はNiagaraの既定値と同じ薄いクリーム色です。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust|Override", meta = (EditCondition = "bOverrideParameters"))
	FLinearColor DustColor = FLinearColor(0.96f, 0.93f, 0.84f, 1.0f);

	/** 同じMeshの同じ足（FootBone）から連続して出す最短間隔（秒）です。Montageの再開などで同じ接地が重なっても無制限に生成しません。 */
	UPROPERTY(EditAnywhere, Category = "BrakeDust", meta = (ClampMin = "0.0", Units = "Seconds"))
	float MinInterval = 0.02f;
};
