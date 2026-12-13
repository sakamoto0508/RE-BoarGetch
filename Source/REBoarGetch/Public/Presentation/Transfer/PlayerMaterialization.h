#pragma once

#include "CoreMinimal.h"
#include "Presentation/Transfer/BoarDataSquash.h"
#include "PlayerMaterialization.generated.h"

class ABoarPlayerCharacter;
class UBoarPlayerTransferProfile;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UNiagaraComponent;
class UPrimitiveComponent;

/** 実体化の間だけ見た目を置き換えるプレイヤー（と装備）のMeshの元状態。 */
USTRUCT()
struct FBoarMaterializingMesh
{
	GENERATED_BODY()

	/** 元のMesh（Playerと、Playerへアタッチされた装備Actorのもの）。所有はしない。 */
	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> Source;

	/** 演出前のオーバーレイMaterial（実体化の発光の後に戻す）。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> OriginalOverlay;

	/** ホログラム形成の間だけ表示する同じ姿勢の代理Mesh。Restoreで破棄する。 */
	UPROPERTY()
	TObjectPtr<UMeshComponent> HologramProxy;
};

// プレイヤーの「隠す → データの塊が届き、横へ広がって縦に戻りグリッドの輪郭になる（消える側の潰れ・圧縮の逆）
// → フラッシュとともに頭から足元へスキャンして実体化 → 残留の発光が引いて通常表示」と、
// 転送VFXの寿命を扱います。
// 演出Director（ステージ開始・ロビー到着）が値メンバとして持ち、所有者のUPROPERTYに置くことでMID・代理Mesh・VFXをGCから守ります。
// 区間の時刻・カメラ・入力・SEの再生経路は所有者の担当です。ここはPlayerのMesh表示・Overlayと、生成したComponentだけを変更します。
// 元Mesh・元Materialは書き換えず、表示フラグとOverlayだけを一時的に変えます（Restoreで必ず元に戻す）。
/** プレイヤーの転送・実体化の見た目（Mesh表示・ホログラム・発光・転送VFX）と、その復元を担当する。 */
USTRUCT()
struct REBOARGETCH_API FBoarPlayerMaterialization
{
	GENERATED_BODY()

	/**
	 * Playerと装備のMeshを集めて隠し、形成の範囲（足元～頭）を記録します。前回の状態が残っていれば先に戻します。
	 * Profileは以降のBeginTransfer・Updateで使います。PlayerやProfileがnullでも安全に何もしない状態になります。
	 */
	void HidePlayer(ABoarPlayerCharacter* Player, const UBoarPlayerTransferProfile* InProfile);

	/**
	 * 転送区間の開始。Profileの転送VFXをFoot（ワールド座標、cm）に1回だけ生成します。2回目以降は何もしません。
	 * Durationは転送区間の長さ（秒、実時間）で、フラッシュの時刻をNiagaraへ渡すために使います。
	 * MIDのOuterにOwnerを使います（Ownerより長く生きない）。
	 */
	void BeginTransfer(UObject* Owner, const FVector& Foot, float Duration);

	/**
	 * 転送区間の進み（0～1）に合わせて、データの展開（Profile.Arrival）・実体化のスキャンを進めます。
	 * 展開は実体化（Timing.SolidifyStart）の時刻に終わるように始まり、展開が実体化までの時間より長ければ速めて収めます。
	 * 実体化（元のMeshの表示とフラッシュ）が始まったフレームだけtrueを返します（所有者がSEを鳴らすため）。
	 */
	bool Update(UObject* Owner, float Alpha);

	/**
	 * 転送区間の後（残留区間）の進み（0～1）に合わせて、実体化したMeshに残る発光を引きます。
	 * 1で発光は0になります。Overlayは外さないため、所有者が残留区間の終わりにRestoreVisualsを呼びます。
	 */
	void UpdateAfterglow(float Alpha);

	/** 代理Meshと発光を外し、元の表示・Overlayへ戻します。何度呼んでもよく、VFXには触れません。 */
	void RestoreVisuals();

	/** 転送VFXを止めて破棄します。何度呼んでもよい。 */
	void DestroyVFX();

	/** 転送区間を開始済みか。 */
	bool HasTransferStarted() const { return bTransferStarted; }

private:
	/** 同じ姿勢の代理Meshへ輪郭のMaterialを掛け、データの塊の大きさから広げ始めます。 */
	void BeginForm(UObject* Owner);
	/** 展開のVFX（Profile.Arrival.ExpandVFX）を広がる中心に出します。 */
	void SpawnExpandVFX(UObject* Owner, float Radius, float Height);
	/** 代理Meshを外し、元のMeshを表示して実体化スキャンのOverlayを重ねます。 */
	void BeginSolidify(UObject* Owner);

	/** 見た目・時刻の割合の設定（DataAsset、所有はしない）。 */
	UPROPERTY()
	TObjectPtr<const UBoarPlayerTransferProfile> Profile;

	/** 隠したPlayer。VFXの大きさの基準に使う。寿命は延ばさない。 */
	UPROPERTY()
	TWeakObjectPtr<ABoarPlayerCharacter> Player;

	/** 復元対象の元Meshと表示状態。 */
	UPROPERTY()
	TArray<FBoarMaterializingMesh> Meshes;

	/** 輪郭形成の進みを更新するMaterial。 */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HologramMID;

	/** 実体化スキャンと残留の発光を更新するOverlay Material。 */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	/** 転送VFX。BeginTransferで生成し、DestroyVFXで破棄する（Pool・自動破棄は使わない）。 */
	UPROPERTY()
	TObjectPtr<UNiagaraComponent> VFX;

	/** 展開のVFX（データの到着・展開）。BeginTransferで生成し、DestroyVFXで破棄する。 */
	UPROPERTY()
	TObjectPtr<UNiagaraComponent> ExpandVFX;

	/** 代理Meshをまとめて広げる親（広がる中心に置く）。 */
	UPROPERTY()
	FBoarDataSquashRig ExpandRig;

	/** 転送区間を開始したか。 */
	bool bTransferStarted = false;
	/** ホログラムの形成を始めたか。 */
	bool bFormStarted = false;
	/** 実体化（元のMeshの表示）を始めたか。 */
	bool bSolidifyStarted = false;
	/** スキャンを終えた時点の発光の強さ（実体化まで進まなかった場合は0で、残留の発光を出さない）。 */
	float AfterglowStart = 0.f;

	/** 形成・発光の範囲に使うMeshのワールド座標の下端Z（cm）。 */
	float FormMinZ = 0.f;
	/** 形成・発光の範囲に使うMeshの高さ（cm）。 */
	float FormHeight = 0.f;

	/** 転送区間の長さ（秒）。 */
	float TransferDuration = 0.f;
	/** 展開を始める時刻（転送区間の開始から秒）。 */
	float ExpandStart = 0.f;
	/** 展開の再生速度（展開が実体化までの時間より長いときに1より大きくして収める）。 */
	float ExpandSpeed = 1.f;
	/** 広がる中心（ワールド座標、cm）。 */
	FVector ExpandPivot = FVector::ZeroVector;
};
