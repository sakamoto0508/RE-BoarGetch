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
class FViewport;

/**
 * レトロ描画のプリセットを1つ、自分のWorldに適用する。
 *  - 範囲を限らないポストプロセスのBlendable（M_RetroPostのMID）1つで、ピクセル化・色・ディザ・フォグ・CRTを描く。
 *  - 処理を組み込んだ表面Materialが読むMPC_Retroのスカラーで、頂点スナップ・アフィンUV・テクセルスナップを制御する。
 *  - 描画パイプラインの切り替え（AA、Lumen、最近のポストエフェクト、雲、低解像度描画）も任意で行い、OFFにしたとき・登録解除時に元へ戻す。
 * Editorのビューポート（プレビュー）でもPIE・ゲーム中でも働く。Levelの既存のVolume・Camera・Mapは変更しない。
 *
 * 1つのWorldを動かすComponentは1つだけ。最初に登録されたものが担当し、後から登録されたものは待機する（ログを出す）。
 * 担当が登録解除されると、次のTickで待機中のComponentの1つが引き継ぐ。
 *
 * 変えるものと、元に戻すとき:
 *  - ポストプロセス … 自前のPostProcessComponentだけ。登録解除で破棄する。
 *  - MPCのスカラー … 担当になった時点の値を覚え、効果が無いとき（OFF・無効）と登録解除時に戻す。途中で他から書き換えられた値は残す。
 *  - Volumetric Cloudの表示 … 自分が隠したものだけを戻す。
 *  - CVar … ゲームのWorldで、Project SettingsのAllow Global Render Overridesがオンのときだけ変える（RetroGlobalCVars.h）。
 */
UCLASS(ClassGroup=Rendering, meta=(BlueprintSpawnableComponent))
class RETRORENDER_API URetroRenderComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URetroRenderComponent();
	/** 画面全体に掛けるポストプロセスMaterial（MaterialDomainがPost Processのもの）。既定はプラグイン同梱のM_RetroPost。 */
	UPROPERTY(EditAnywhere, Category="Retro") TSoftObjectPtr<UMaterialInterface> Material;
	/** 各プリセットの既定値。Plugin標準のAssetのままなら、Project SettingsのProject Presetsが優先される。読めないとき・要素数が5でないときは、C++の既定値（MakeDefaultRetroPreset）を使う。 */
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
	/**
	 * レトロ描画全体の有効・無効。オフにすると、プリセットとCRTの重ね掛けの設定を保ったまま、全ての効果を外して元の描画に戻す。
	 * プリセットのOFFとの違い：OFFは「3Dの加工なし」で、CRTの重ね掛けがオンならCRTの表示だけは残る。
	 */
	UPROPERTY(EditAnywhere, Category="Retro") bool bRetroEnabled = true;

	/** レトロ描画全体を有効・無効にする。プリセットなどの設定は変えない。 */
	UFUNCTION(BlueprintCallable, Category="Retro") void SetRetroEnabled(bool bEnable);
	UFUNCTION(BlueprintPure, Category="Retro") bool IsRetroEnabled() const { return bRetroEnabled; }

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
	/** プリセットにCRTの重ね掛けを適用した値。効果があるとき（IsRetroActive）に、この値を適用する。 */
	UFUNCTION(BlueprintPure, Category="Retro") FRetroRenderParameters GetEffectiveParameters() const;
	UFUNCTION(BlueprintPure, Category="Retro") UMaterialInstanceDynamic* GetDynamicMaterial() const { return MID; }
	/** ポストプロセスMaterialを読めて、適用できる状態か。 */
	UFUNCTION(BlueprintPure, Category="Retro") bool IsReady() const { return MID != nullptr; }
	/** 今そのWorldを動かしているComponent（登録されたものが無ければnull）。 */
	static URetroRenderComponent* FindWorldOwner(const UWorld* World);
	/** このComponentが自分のWorldを動かしているか（同じWorldにある2つ目以降はfalse）。 */
	UFUNCTION(BlueprintPure, Category="Retro") bool IsWorldOwner() const;
	/** 今の設定で、見た目を変える効果があるか（有効で、プリセットがOFF以外かCRTの重ね掛けがオン）。 */
	UFUNCTION(BlueprintPure, Category="Retro") bool IsRetroActive() const { return bRetroEnabled && (CurrentPreset != ERetroRenderPreset::OFF || bCRTOverlay); }

	/** プリセットの既定値を読むAsset（Project Presetsの優先を反映した後のもの）。 */
	TSoftObjectPtr<URetroRenderPresetData> ResolvePresetData() const;

#if WITH_EDITOR
	/** プリセットのAssetを書き換えた後に、ResetCurrentPresetで戻す先を読み直す。調整中の値は変えない。 */
	void ReloadPresetData();
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
private:
	void Setup();
	void LoadDefaults();
	void Teardown();
	void Apply();
	void ApplyPipeline(const FRetroRenderParameters& P, bool bActive);
	/** 担当になった時点の、全MPCのジオメトリ用スカラーの値を覚える。 */
	void RememberCollections();
	/** 全てのMPCへジオメトリ用スカラーを書き込む。 */
	void WriteCollections(const FRetroRenderParameters& Values);
	/** 自分が書いた値のままのスカラーを、覚えておいた値へ戻す。他から書き換えられたものは残す。 */
	void RestoreCollections();
	/** このComponentが、自分のWorldの種類で働けるか（Editorのプレビューの設定も見る）。 */
	bool CanRunInWorld() const;
	/** 次のTickで、担当のいないWorldを待機中のComponentに引き継がせる。すぐに登録し直されたときは、元の担当が優先される。 */
	static void ScheduleHandover(UWorld* World);
	/** 低解像度描画の割合はViewportの大きさで決まるため、変わったら計算し直す。 */
	void OnViewportResized(FViewport* Viewport, uint32 Unused);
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
	/** MPCのスカラー1つ分の、書き込む前の値と、最後に書き込んだ値。 */
	struct FCollectionScalar
	{
		TWeakObjectPtr<UMaterialParameterCollection> Collection;
		FName Name;
		float FRetroRenderParameters::* Member = nullptr;
		float Previous = 0.f;
		TOptional<float> Written;
	};
	/** 値を書き込むMPCのスカラー全て（MPCに無いものは含まない）。 */
	TArray<FCollectionScalar> CollectionScalars;
	/** Viewportの大きさが変わった通知への登録。担当の間だけ持つ。 */
	FDelegateHandle ViewportResizedHandle;
};
