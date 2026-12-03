#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BoarCRTSettings.generated.h"

class UMaterialInterface;
class UUserWidget;

/** UIへ重ねるCRT表現の強さ。OFFで全UIのCRT表現（常時Overlayと信号演出）を止めます。 */
UENUM(BlueprintType)
enum class EBoarCRTLevel : uint8
{
	Off,
	Weak,
	Medium
};

/** UIの出来事に合わせて短時間だけ再生する信号演出の種類。 */
UENUM(BlueprintType)
enum class EBoarCRTSignal : uint8
{
	/** 選択・成功。発光と軽い信号変化だけで、色収差は使いません。 */
	Focus,
	/** 表示開始・画面切替。短いGlitchと軽い色収差から信号が安定します。 */
	Transition,
	/** 被弾などの警告。警告部分だけを短く乱します。 */
	Warning
};

/** 1種類の信号演出の強さと長さ。値はMediumでの最大値で、WeakはSignalScaleで弱めます。 */
USTRUCT(BlueprintType)
struct FBoarCRTSignalPreset
{
	GENERATED_BODY()

	/** 演出の長さ（秒、実時間）。Pause中も進みます。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float Duration = 0.3f;

	/** Retainer Boxで描画結果を加工するか。falseならOverlayの信号強調と発光だけを使い、Render Targetを確保しません。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT")
	bool bUseRetainer = true;

	/** RGBチャンネルを左右へずらす最大量（1080p基準のpx）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "12.0"))
	float RGBSplitIntensity = 0.f;

	/** 乱れた行を水平にずらす最大量（1080p基準のpx）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float GlitchIntensity = 0.f;

	/** 乱れる行の割合（0～1）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GlitchAmount = 0.f;

	/** Overlayのノイズ・走査線へ一時的に足す強さ（0～1）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoiseBoost = 0.f;

	/** 信号が安定するまでの明るさの揺らぎ（0～1）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlickerIntensity = 0.f;

	/** 発光Image（UBoarCRTImageの発光用途）へ送る強さ（0～2）。 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float GlowIntensity = 0.f;
};

/** 新旧UI比較で、新しい画面Classの代わりに使う旧Class。 */
USTRUCT(BlueprintType)
struct FBoarLegacyScreenClass
{
	GENERATED_BODY()

	/** 現在使われている（新しい）画面のWidget Class。 */
	UPROPERTY(Config, EditAnywhere, Category = "Comparison")
	TSoftClassPtr<UUserWidget> CurrentClass;

	/** 比較用に残した旧画面のWidget Class。 */
	UPROPERTY(Config, EditAnywhere, Category = "Comparison")
	TSoftClassPtr<UUserWidget> LegacyClass;
};

/**
 * UIのCRT表現の共通設定（Project Settings > Game > Boar CRT UI。DefaultGame.iniに保存）。
 * 常時表示の質感はMaterial Instance、出来事ごとの信号演出はここのPresetで調整します。
 * 実行中はコンソール変数 Boar.UI.CRT（-1=設定値, 0=OFF, 1=Weak, 2=Medium）で上書きできます。
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Boar CRT UI"))
class REBOARGETCH_API UBoarCRTSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBoarCRTSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** コンソール変数の上書きを含めた、現在のCRTの強さを返します。 */
	static EBoarCRTLevel GetEffectiveLevel();

	/** 現在の強さで使う常時Overlay Material。OFFや未設定ならnullptr。 */
	static UMaterialInterface* LoadOverlayMaterial(EBoarCRTLevel Level);

	/** Retainer Boxで使う信号演出Material。未設定ならnullptr。 */
	static UMaterialInterface* LoadSignalEffectMaterial();

	/** 強さに応じた信号演出の倍率（OFFは0）。 */
	float GetSignalScale(EBoarCRTLevel Level) const;

	/** 種類ごとの信号演出Presetを返します。 */
	const FBoarCRTSignalPreset& GetSignalPreset(EBoarCRTSignal Signal) const;

	/** 強さの切り替え（コンソール変数・設定変更）を、表示中のCRT部品へ知らせます。 */
	static FSimpleMulticastDelegate& OnLevelChanged();

	/**
	 * 画面を開くときに使うClassを返します。コンソール変数 Boar.UI.LegacyScreens が1で、LegacyScreenClassesに対応があれば旧Classを返します。
	 * 対応が無い・読み込めない・型が合わない場合は渡したClassをそのまま返します。
	 */
	template <typename TWidget>
	static TSubclassOf<TWidget> ResolveScreenClass(TSubclassOf<TWidget> CurrentClass)
	{
		UClass* Resolved = ResolveScreenClassInternal(CurrentClass);
		return Resolved && Resolved->IsChildOf(TWidget::StaticClass()) ? TSubclassOf<TWidget>(Resolved) : CurrentClass;
	}

	/** コンソール変数で上書きしていないときのCRTの強さ。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level")
	EBoarCRTLevel DefaultLevel = EBoarCRTLevel::Weak;

	/** Weakで使う常時Overlay（走査線・微細ノイズ）のMaterial Instance。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TSoftObjectPtr<UMaterialInterface> WeakOverlayMaterial;

	/** Mediumで使う常時Overlay（走査線・微細ノイズ）のMaterial Instance。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TSoftObjectPtr<UMaterialInterface> MediumOverlayMaterial;

	/** Weakでの信号演出の倍率（Presetの値に掛けます）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WeakSignalScale = 0.55f;

	/** Mediumでの信号演出の倍率（Presetの値に掛けます）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Level", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float MediumSignalScale = 1.f;

	/** Retainer Boxの描画結果へ色収差・Glitchを掛けるMaterial。Texture Parameter名は "Texture"。 */
	UPROPERTY(Config, EditAnywhere, Category = "Signal", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TSoftObjectPtr<UMaterialInterface> SignalEffectMaterial;

	/** 同じ部品で次の信号演出を受け付けるまでの最短間隔（秒）。連続操作で演出が重ならないようにします。 */
	UPROPERTY(Config, EditAnywhere, Category = "Signal", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinSignalInterval = 0.12f;

	/** 新旧UIの比較用：新しい画面Classと旧Classの対応（Boar.UI.LegacyScreens 1 のときに旧Classで開きます）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Comparison")
	TArray<FBoarLegacyScreenClass> LegacyScreenClasses;

	/** 選択・成功のPreset。 */
	UPROPERTY(Config, EditAnywhere, Category = "Signal")
	FBoarCRTSignalPreset Focus;

	/** 表示開始・画面切替のPreset。 */
	UPROPERTY(Config, EditAnywhere, Category = "Signal")
	FBoarCRTSignalPreset Transition;

	/** 警告のPreset。 */
	UPROPERTY(Config, EditAnywhere, Category = "Signal")
	FBoarCRTSignalPreset Warning;

private:
	/** ResolveScreenClassの本体（型を問わない部分）。 */
	static UClass* ResolveScreenClassInternal(UClass* CurrentClass);

public:
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
