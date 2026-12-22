#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoarGadgetHologramDisplay.generated.h"

class UChildActorComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UBoarGadgetSubsystem;
class AFacilitySign;
struct FStreamableHandle;
struct FBoarGadgetHologramSettings;

/** 展示の段階。 */
UENUM()
enum class EBoarHologramDisplayPhase : uint8
{
	Hidden,     // 展示なし（試用対象が未選択・無効）
	Dissolving, // 前のホログラムを消している
	Loading,    // 新しいモデルの読み込みを待っている（消去を終えても読み込みが終わっていないとき）
	Forming,    // 新しいモデルを下から形成している
	Showing     // 浮遊・回転して展示中
};

/**
 * 研究所の展示台で、現在の試用対象ガジェットを3Dホログラムとして見せる表示専用のActorです。
 * 試用対象の正本は UBoarGadgetSubsystem（SelectTestGadget / GetSelectedTestGadget）で、その変更通知を受けて表示を切り替えます。
 * ガジェットのActorは生成せず、定義（UGadgetDataAsset::HologramDisplay）のモデルだけを当たり判定・影なしで描きます。
 * 試用対象・装備・進行は読むだけで変えません。
 */
UCLASS()
class REBOARGETCH_API ABoarGadgetHologramDisplay : public AActor
{
	GENERATED_BODY()

public:
	ABoarGadgetHologramDisplay();

	virtual void Tick(float DeltaSeconds) override;

	/** 展示中（または切り替え中）のGadgetId。展示なしならNone。 */
	FName GetDisplayedGadgetId() const { return DisplayedId; }
	/** 最後に受け取った試用対象（切り替えの行き先）。 */
	FName GetTargetGadgetId() const { return TargetId; }
	EBoarHologramDisplayPhase GetPhase() const { return Phase; }

	/** 浮遊・回転の中心。ここを展示台の投影の中心に合わせて置きます。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<USceneComponent> DisplayRoot;

	/** 上下に浮遊する部分。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<USceneComponent> FloatRoot;

	/** Yawで回転する部分。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<USceneComponent> SpinRoot;

	/** ガジェットごとの向き・倍率・回転の中心を合わせる部分（定義のHologramDisplayから決まります）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<USceneComponent> ModelRoot;

	/** Static Meshのガジェット用。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<UStaticMeshComponent> StaticModel;

	/** Skeletal Meshのガジェット用（アニメーションはせず基本姿勢で表示）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<USkeletalMeshComponent> SkeletalModel;

	/** 奥の面を隠すための深度だけを書く写し（画面には描かれません）。 */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<UStaticMeshComponent> StaticDepth;

	/** 奥の面を隠すための深度だけを書く写し（画面には描かれません）。 */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<USkeletalMeshComponent> SkeletalDepth;

	/** ガジェット名の名札（AFacilitySign）。回転しない位置に付き、カメラの方へ向きます。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hologram")
	TObjectPtr<UChildActorComponent> NameSign;

	/** ホログラムのMaterial（M_GadgetHologram系）。Dynamic Material Instanceを1つだけ作り、全Material Slotで共有します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Look")
	TObjectPtr<UMaterialInterface> HologramMaterial;

	/** モデル全体を収める展示枠の大きさ（cm、いちばん長い辺）。定義のbFitToBoundsが有効なガジェットに使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Layout", meta = (Units = "cm", ClampMin = "1"))
	float FitSize = 100.f;

	/** 1周にかかる秒数（Yaw回転）。0以下なら回転しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Motion", meta = (Units = "s"))
	float RotationPeriod = 16.f;

	/** 上下の浮遊の振幅（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Motion", meta = (Units = "cm", ClampMin = "0"))
	float BobAmplitude = 7.f;

	/** 上下の浮遊の周期（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Motion", meta = (Units = "s", ClampMin = "0.1"))
	float BobPeriod = 2.6f;

	/** 切り替えで前のホログラムを消す時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Switch", meta = (Units = "s", ClampMin = "0"))
	float DissolveDuration = 0.2f;

	/** 新しいホログラムを下から上へ形成する時間（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Switch", meta = (Units = "s", ClampMin = "0"))
	float FormDuration = 0.4f;

	/** 名札の補助文字（ガジェット名の上の行）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Sign")
	FText SignSubtitle;

	/** 試用対象が未選択（または展示できない）ときの名札の見出し。暗く表示します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Sign")
	FText NoTargetTitle;

	/** 名札をカメラの方へ向けるか（Yawだけ。文字は傾けません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Sign")
	bool bFaceSignToCamera = true;

	/** 名札がカメラの方へ向き直る速さ（大きいほど速く追従）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram|Sign", meta = (ClampMin = "0"))
	float SignTurnSpeed = 6.f;

#if WITH_EDITORONLY_DATA
	/** エディタ上だけの確認用：配置・大きさを合わせるときに表示するガジェット（ゲーム中は試用対象を表示し、この値は使いません）。 */
	UPROPERTY(EditAnywhere, Category = "Hologram|Preview")
	TSubclassOf<class AGadgetBase> PreviewGadget;

	/** エディタ上だけの確認用：形成の進み具合（0〜1、下から上）。 */
	UPROPERTY(EditAnywhere, Category = "Hologram|Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewFormProgress = 1.f;

	/** エディタ上だけの確認用：消去の残り（1で表示、0で消え切る）。 */
	UPROPERTY(EditAnywhere, Category = "Hologram|Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewFade = 1.f;
#endif

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend class FBoarGadgetHologramDisplayTest;

	/** 試用対象の正本を読み直し、変わっていれば切り替えます（同じ対象なら何もしません）。 */
	UFUNCTION()
	void RefreshFromTestTarget();

	/** 指定のGadgetIdへ切り替えます。bInstantなら演出なしで即座に反映します（入場時・初期化時）。 */
	void SwitchTo(FName GadgetId, bool bInstant);
	/** 定義のモデルが読み込み済みなら展示に反映して形成へ進みます。 */
	void TryBeginForm();
	void ApplyModel(const FBoarGadgetHologramSettings& Settings, class UStreamableRenderAsset* Mesh);
	void EnsureMaterial();
	void ApplySignText(const FText& Title, bool bDimmed);
	void ApplySign();
	void ShowNothing();
	void UpdateMotion(float DeltaSeconds);
	void UpdateSignFacing(float DeltaSeconds);
	void SetMaterialProgress(float Form, float Fade);
	void UpdateFormRange();
	void CancelLoad();
	void UpdateTickState();
	const struct FBoarGadgetHologramSettings* FindDisplaySettings(FName GadgetId, FText* OutName = nullptr) const;
	UBoarGadgetSubsystem* GetGadgets() const;
	AFacilitySign* GetSign() const;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HologramMID;

	/** 読み込み中のモデル（完了まで保持）。 */
	TSharedPtr<FStreamableHandle> LoadHandle;

	EBoarHologramDisplayPhase Phase = EBoarHologramDisplayPhase::Hidden;
	FName TargetId;
	FName DisplayedId;
	/** 読み込み要求の通し番号。古い要求の完了通知を見分けます。 */
	uint32 LoadSerial = 0;
	/** 現在の段階に入ってからの秒数。 */
	float PhaseTime = 0.f;
	/** 浮遊・回転に使う経過秒数（フレームレートに依存しない）。 */
	float MotionTime = 0.f;
	/** 切り替えの回数（自動テスト用）。 */
	int32 SwitchCount = 0;
	/** 名前表示へ最後に渡した見出しと減光（自動テスト用）。 */
	FText SignTitle;
	bool bSignDimmed = false;
	bool bSubscribed = false;
};
