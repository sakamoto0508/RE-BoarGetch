#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoarStagePreviewActor.generated.h"

class UStaticMesh;
class UMaterialInterface;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/** ステージのミニチュアを構成する1部品の描画設定を保持する。 */
USTRUCT(BlueprintType)
struct FBoarPreviewPart
{
	GENERATED_BODY()

	/** このプレビュー部品に表示するメッシュ。 */
	UPROPERTY(EditAnywhere)
	TObjectPtr<UStaticMesh> Mesh;

	/** メッシュ既定の外観を差し替える場合のマテリアル。 */
	UPROPERTY(EditAnywhere)
	TObjectPtr<UMaterialInterface> Material;

	/** プレビューActorを基準とした部品の相対Transform。 */
	UPROPERTY(EditAnywhere)
	FTransform Transform;
};

/**
 * ステージ表示用のミニチュア。Gameplayレベルをロードせず、定義されたMeshだけで構成します。
 * 部品を見た目の中心で鉛直軸まわりに回し、固定した透視カメラで撮影します。生成・破棄はStage選択のViewが行います。
 */
UCLASS(Blueprintable)
class REBOARGETCH_API ABoarStagePreviewActor : public AActor
{
	GENERATED_BODY()

public:
	ABoarStagePreviewActor();

	/** ミニチュアを構成する部品設定の一覧。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview")
	TArray<FBoarPreviewPart> Parts;

	/** シェーダーやテクスチャの準備待ちとして、生成後に撮り直しを続ける最短時間（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview", meta=(ClampMin="0", Units="s"))
	float RecaptureDuration = 1.5f;

	/** 自動回転の速さ（degree/秒、正で上から見て反時計回り）。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Turntable")
	float TurntableSpeed = 10.f;

	/**
	 * 回転中に撮り直す頻度（回/秒）。0なら毎Tick撮影します。
	 * 撮影はジオラマだけを描く追加の描画パスなので、画面の更新より少なくても回転が滑らかに見える範囲で抑えます。
	 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Turntable", meta=(ClampMin="0", Units="Hz"))
	float TurntableCaptureRate = 30.f;

	/** カメラの俯角（degree）。地形の高さ・建物の側面・奥行きが同時に読める角度にします。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Camera", meta=(ClampMin="5", ClampMax="85", Units="deg"))
	float CameraPitch = 30.f;

	/** カメラが向く水平方向（degree、Actorローカル）。回転の基準にする最初の見え方を決めます。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Camera", meta=(Units="deg"))
	float CameraYaw = 45.f;

	/** 水平画角（degree）。広角にすると手前が大きく歪むため、模型らしく見える狭めの値にします。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Camera", meta=(ClampMin="5", ClampMax="90", Units="deg"))
	float CameraFieldOfView = 30.f;

	/** 撮影画面の半幅・半高のうち、回転するジオラマが占めてよい割合（0～1）。残りが余白です。 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Camera", meta=(ClampMin="0.3", ClampMax="1"))
	float FramingFill = .92f;

	/**
	 * ジオラマの上下の中心を置く、撮影画面上の高さ（上端0・下端1）。
	 * Stage選択UIの台座（全ステージ共通のUI画像）にジオラマが載って見えるよう、中央より下に置きます。
	 */
	UPROPERTY(EditDefaultsOnly, Category="Preview|Camera", meta=(ClampMin="0.3", ClampMax="0.7"))
	float FramingCenterHeight = .6f;

	/**
	 * 部品を生成して撮影を始め、以降は同じRenderTargetを返します。部品が1つも無ければnullptrを返します。
	 * カメラの距離はここで一度だけBoundsから決め、回転中に計算し直しません。
	 */
	UTextureRenderTarget2D* CreatePreview();

	/**
	 * 自動回転と回転中の撮り直しを切り替えます。止めても角度は保ち、最後に撮影した画像が残ります。
	 * Tickは回転中と生成直後の撮り直し中だけ動きます。
	 */
	void SetTurntableActive(bool bActive);

	/** 自動回転中か。 */
	bool IsTurntableActive() const { return bTurntableActive; }

	virtual void Tick(float DeltaSeconds) override;

private:
	/** マテリアルが準備されるまでの再撮影に使う残り時間（秒）。 */
	float RecaptureRemaining = 0.f;

	/** 自動回転中か。表示中のステージだけをViewが回します。 */
	bool bTurntableActive = false;

	/** 現在の回転角（degree、0～360）。ゲーム時間で進み、Pause中も進みます。 */
	float TurntableAngle = 0.f;

	/** 前回の回転中の撮影からの経過時間（秒）。撮影頻度の間引きに使います。 */
	float TurntableCaptureElapsed = 0.f;

	/** 部品をまとめて回す回転軸。Boundsの中心に置き、部品は軸からの相対位置で取り付けます。 */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> TurntablePivot;

	/** ミニチュアをカード用画像へ撮影するScene Capture。 */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	/** ミニチュアの撮影結果を書き込むRender Target。このActorが所有し、Actorの破棄とともに解放されます。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Target;

	/** 回転角を回転軸へ反映して撮影します。 */
	void CaptureAtCurrentAngle();

	/** 回転中か撮り直し中のときだけTickを動かします。 */
	void UpdateTickEnabled();
};
