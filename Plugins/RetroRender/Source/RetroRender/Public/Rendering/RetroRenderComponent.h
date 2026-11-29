#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rendering/RetroRenderTypes.h"
#include "RetroRenderComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPostProcessComponent;
class USceneComponent;

/**
 * レトロ描画のプリセットを1つ、自分のWorldに適用する。
 *  - 範囲を限らないポストプロセスのBlendable（M_RetroPostのMID）1つで、ピクセル化・色・ディザ・フォグ・CRTを描く。
 *  - 処理を組み込んだ表面Materialが読むMPC_Retroのスカラーで、頂点スナップ・アフィンUV・テクセルスナップを制御する。
 *  - 描画パイプラインの切り替え（AA、Lumen、最近のポストエフェクト、雲、低解像度描画）も任意で行い、OFFにしたとき・登録解除時に元へ戻す。
 * Editorのビューポート（プレビュー）でもPIE・ゲーム中でも働く。Levelの既存のVolume・Camera・Mapは変更しない。
 *
 * 1つのWorldを動かすComponentは1つだけ。最初に登録されたものが担当し、後から登録されたものは担当が登録解除されるまで
 * 何もしない（ログを出す）。CVarはプロセス全体で共有するため、要求を積むスタックを通して設定する。
 * これにより、複数のWorld（EditorとPIEのクライアント）が互いの値を戻してしまうことがない。
 */
UCLASS(ClassGroup=Rendering, meta=(BlueprintSpawnableComponent))
class RETRORENDER_API URetroRenderComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URetroRenderComponent();
	/** 画面全体に掛けるポストプロセスMaterial（MaterialDomainがPost Processのもの）。既定はプラグイン同梱のM_RetroPost。 */
	UPROPERTY(EditAnywhere, Category="Retro") TSoftObjectPtr<UMaterialInterface> Material;
	/** 各プリセットの既定値。読めないとき・要素数が5でないときは、C++の既定値（MakeDefaultRetroPreset）を使う。 */
	UPROPERTY(EditAnywhere, Category="Retro") TSoftObjectPtr<URetroRenderPresetData> PresetData;
	/** ジオメトリ用スカラーを書き込むMPC。既定はプラグイン同梱のMPC_Retro。無いと頂点スナップ・アフィンUV・テクセルスナップは効かない。 */
	UPROPERTY(EditAnywhere, Category="Retro") TSoftObjectPtr<UMaterialParameterCollection> ParameterCollection;
	/**
	 * ジオメトリ用スカラーも書き込む追加のMPC（UEの上限の2つまでMPCを使っているMaterial用）。MPCに無いスカラーは書き込まない。
	 * プロジェクト全体で使う MPC は Project Settings > Retro Render > Additional Parameter Collections に設定する。
	 * ここはこのコンポーネントだけに追加したい場合用（設定側と合わせて使われる）。
	 */
	UPROPERTY(EditAnywhere, Category="Retro") TArray<TSoftObjectPtr<UMaterialParameterCollection>> SharedCollections;
	/** Worldの開始時に使うプリセット（Editorのビューポートでもこれを表示する）。SetPresetで変えるとこの値も変わる。 */
	UPROPERTY(EditAnywhere, Category="Retro") ERetroRenderPreset InitialPreset = ERetroRenderPreset::OFF;
	/** どのプリセットにも、CRTプリセットの表示レイヤー（走査線・マスク・湾曲・にじみ）を重ねるか。 */
	UPROPERTY(EditAnywhere, Category="Retro") bool bCRTOverlay = false;
	/** Editorのビューポートでもプリセットをプレビューするか。PIE・ゲーム中はこの値に関係なく適用する。 */
	UPROPERTY(EditAnywhere, Category="Retro") bool bPreviewInEditor = true;

	UFUNCTION(BlueprintCallable, Category="Retro") void SetPreset(ERetroRenderPreset NewPreset);
	UFUNCTION(BlueprintCallable, Category="Retro") void SetCRTOverlay(bool bEnable);
	/** 今のプリセットの調整値を1つ変える。Nameは記述子の名前。範囲外の値は記述子の範囲に収め、有限でない値は無視する。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void SetParameter(FName Name, float Value);
	/** 今のプリセットの調整値をまとめて置き換える（Editorツール、Customでの調整用）。範囲外は収め、有限でない値は最小値にする。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void SetPresetParameters(const FRetroRenderParameters& Values);
	/** 今のプリセットの調整値を既定値に戻す。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void ResetCurrentPreset();
	UFUNCTION(BlueprintPure, Category="Retro") ERetroRenderPreset GetPreset() const { return CurrentPreset; }
	UFUNCTION(BlueprintPure, Category="Retro") bool IsCRTOverlay() const { return bCRTOverlay; }
	/** 今のプリセットの調整値（CRTの重ね掛けは含まない）。 */
	UFUNCTION(BlueprintPure, Category="Retro") FRetroRenderParameters GetParameters() const;
	/** 実際にGPUへ送る値（CRTの重ね掛けを適用済み。OFFのときは全て0）。 */
	UFUNCTION(BlueprintPure, Category="Retro") FRetroRenderParameters GetEffectiveParameters() const;
	UFUNCTION(BlueprintPure, Category="Retro") UMaterialInstanceDynamic* GetDynamicMaterial() const { return MID; }
	/** ポストプロセスMaterialを読めて、適用できる状態か。 */
	UFUNCTION(BlueprintPure, Category="Retro") bool IsReady() const { return MID != nullptr; }
	/** 今そのWorldを動かしているComponent（登録されたものが無ければnull）。 */
	static URetroRenderComponent* FindWorldOwner(const UWorld* World);
	/** このComponentが自分のWorldを動かしているか（同じWorldにある2つ目以降はfalse）。 */
	UFUNCTION(BlueprintPure, Category="Retro") bool IsWorldOwner() const;
	UFUNCTION(BlueprintPure, Category="Retro") bool IsRetroActive() const { return CurrentPreset != ERetroRenderPreset::OFF || bCRTOverlay; }

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
private:
	void Setup();
	void Teardown();
	void Apply();
	void ApplyPipeline(const FRetroRenderParameters& P, bool bActive);
	void RestorePipeline();
	/** 全てのMPCへジオメトリ用スカラーを書き込む。nullptrなら各MPCの既定値（効果なし）を書き込む。 */
	void WriteCollections(const FRetroRenderParameters* Values);
	bool IsGameWorld() const;
	/** ポストプロセスMaterialのMID。Setupで作り、Teardownで外す。nullの間は何も適用しない。 */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MID;
	/** MIDだけを載せる範囲無制限のポストプロセス。Levelの既存Volumeを変えずに上書きするため、Ownerに一時的に追加する。 */
	UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> PostProcess;
	/** 読み込んだMPC_Retro（ParameterCollection）。 */
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Collection;
	/** 値を書き込むMPC全て（MPC_Retro、Project Settingsの追加MPC、SharedCollectionsの順。重複なし）。 */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialParameterCollection>> Collections;
	/** 各プリセットの既定値（ERetroRenderPresetの順に5つ）。ResetCurrentPresetで戻す先。 */
	UPROPERTY(Transient) TArray<FRetroRenderParameters> Defaults;
	/** 各プリセットの調整中の値（ERetroRenderPresetの順に5つ）。登録をやり直しても保持する。 */
	UPROPERTY(Transient) TArray<FRetroRenderParameters> Working;
	/** 今適用しているプリセット。 */
	UPROPERTY(Transient) ERetroRenderPreset CurrentPreset = ERetroRenderPreset::OFF;
	/** このComponentが非表示にしたVolumetric Cloud。表示を戻すときに使う。寿命は延ばさない。 */
	TArray<TWeakObjectPtr<USceneComponent>> HiddenClouds;
	void SetCVar(const TCHAR* Name, const FString& Value);
	void ReleaseCVar(const TCHAR* Name);
};
