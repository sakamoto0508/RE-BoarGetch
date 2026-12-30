#pragma once
#include "CoreMinimal.h"
#include "Components/RetainerBox.h"
#include "UI/RetroUITypes.h"
#include "RetroUIRetainerBox.generated.h"

/**
 * 中に入れたUIを、レトロなテレビ・端末のように表示するWidget。既存のUIをこの中へ入れて、Presetを選ぶだけで使える。
 *
 *  - 中のWidgetのイベント・入力・バインディング・アニメーションはそのまま働く。クリックやフォーカスの判定位置も変わらない。
 *  - 効果が無いとき（OFF・無効・強さ0）は、オフスクリーン描画をせず、普通のPanelとして中身を直接描く。
 *  - 効果のMaterial（MID）は1つのWidgetにつき1つ。他のRetro UIや3DのRetro Renderとは影響し合わない。
 *  - 効果があるときは、このWidgetの大きさのRender Target（1画素4バイト）を1枚使い、毎フレーム描き直す。
 */
UCLASS(meta=(DisplayName="Retro UI Retainer Box"), HideCategories=("Effect", "Render Rules"))
class RETRORENDER_API URetroUIRetainerBox : public URetainerBox
{
	GENERATED_BODY()
public:
	URetroUIRetainerBox(const FObjectInitializer& ObjectInitializer);

	/** 見た目のプリセット。Customにすると、下のParametersを自由に調整できる（直前に選んでいたプリセットの値から始まる）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Setter=SetPreset, Getter=GetPreset, BlueprintSetter=SetPreset, BlueprintGetter=GetPreset, Category="Retro UI")
	ERetroUIPreset Preset = ERetroUIPreset::Off;
	/** 効果全体の強さ。0は元のUI、1はプリセットのまま。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Setter=SetEffectStrength, Getter=GetEffectStrength, BlueprintSetter=SetEffectStrength, BlueprintGetter=GetEffectStrength, Category="Retro UI", meta=(ClampMin=0, ClampMax=1))
	float EffectStrength = 1.f;
	/** 効果の有効・無効。オフの間は、設定を保ったまま元のUIを描く。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Setter=SetRetroEnabled, Getter=IsRetroEnabled, BlueprintSetter=SetRetroEnabled, BlueprintGetter=IsRetroEnabled, Category="Retro UI")
	bool bRetroEnabled = true;
	/** オンにすると、プリセットの色の代わりにTintを使う。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", meta=(InlineEditConditionToggle)) bool bOverrideTint = false;
	/** プリセットの色を変えるときの色。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", meta=(EditCondition="bOverrideTint", HideAlphaChannel)) FLinearColor Tint = FLinearColor::White;
	/** 保存しておいた自分のプリセット（Data Asset > Retro UI Preset Data）。設定すると、CustomのときにParametersの代わりに使う。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", meta=(EditCondition="Preset==ERetroUIPreset::Custom")) TObjectPtr<URetroUIPresetData> CustomPresetAsset;
	/** Customのときに使う値。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", meta=(EditCondition="Preset==ERetroUIPreset::Custom && CustomPresetAsset==nullptr")) FRetroUIParameters Parameters;
	/**
	 * 湾曲（Curvature）を許可するか。湾曲させると見た目の位置とクリックの位置がずれるため、ボタンなどを操作しないUIでだけオンにする。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", AdvancedDisplay) bool bAllowCurvature = false;
	/**
	 * 何フレームごとに中身を描き直すか。1は毎フレーム。増やすと軽くなるが、ホバーやアニメーションの見た目が遅れる
	 * （入力の判定は遅れない）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retro UI", AdvancedDisplay, meta=(ClampMin=1, ClampMax=8)) int32 UpdateInterval = 1;

	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetPreset(ERetroUIPreset NewPreset);
	UFUNCTION(BlueprintPure, Category="Retro UI") ERetroUIPreset GetPreset() const { return Preset; }
	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetEffectStrength(float NewStrength);
	UFUNCTION(BlueprintPure, Category="Retro UI") float GetEffectStrength() const { return EffectStrength; }
	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetRetroEnabled(bool bEnable);
	UFUNCTION(BlueprintPure, Category="Retro UI") bool IsRetroEnabled() const { return bRetroEnabled; }
	/** 保存したプリセットを使う（PresetはCustomになる）。nullならParametersの値を使う。 */
	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetCustomPresetAsset(URetroUIPresetData* Asset);
	/** 値をまとめて設定する（PresetはCustomになる）。範囲外の値は収める。今の値から変えるときは、GetParametersの戻り値を変えて渡す。 */
	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetParameters(const FRetroUIParameters& NewParameters);
	/** 今のプリセットの値（色の上書きを反映した後のもの）。 */
	UFUNCTION(BlueprintPure, Category="Retro UI") FRetroUIParameters GetParameters() const;
	/** プリセットの色を、この色に変える。 */
	UFUNCTION(BlueprintCallable, Category="Retro UI") void SetTint(FLinearColor NewTint);
	/** プリセットの色へ戻す。 */
	UFUNCTION(BlueprintCallable, Category="Retro UI") void ClearTint();
	/** 実行中に変えた設定を全て捨て、Designerで設定した状態へ戻す（C++で作ったWidgetでは初期状態）。 */
	UFUNCTION(BlueprintCallable, Category="Retro UI") void ResetRetroUI();
	/** 今の設定で、見た目を変える効果があるか。falseの間は、オフスクリーン描画をしない。 */
	UFUNCTION(BlueprintPure, Category="Retro UI") bool IsEffectActive() const;

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
	virtual bool CanEditChange(const FProperty* Property) const override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
	/** 効果のMaterial。プラグイン同梱のもの（クックの対象にも、この経路で加える）。 */
	static FSoftObjectPath GetMaterialPath();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void SynchronizeProperties() override;
private:
	/** 今の設定をMIDとRetainerへ反映する。 */
	void ApplyEffect();
	/** このWidget専用の効果のMaterial。初めて効果が必要になったときに作る。 */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EffectMID;
};
