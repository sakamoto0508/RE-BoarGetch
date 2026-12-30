#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "RetroRenderEditorTypes.h"

class IDetailsView;
class SWidgetSwitcher;
class URetroLookEditorState;
class URetroTextureOptions;
class URetroDecimateOptions;
class URetroRenderComponent;

/** Editorの「Retro Render」タブ。Look（プリセットと実行中のパラメータ）、Textures（レトロ設定の一括適用）、Meshes（ポリゴン削減のベイク）を持つ。 */
class SRetroRenderPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRetroRenderPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void SetActiveTab(int32 Index);
	/** テスト用の入口。ボタンを押したときと同じ処理を通る。 */
	void TestSelectPreset(ERetroRenderPreset P) { SelectPreset(P); }
	/** 値をプロジェクトのプリセットAsset（無ければ作る）へ保存し、Project Settingsに登録する。Plugin標準のAssetには書かない。 */
	static bool SaveProjectPreset(URetroRenderComponent& Component, ERetroRenderPreset Preset, const FRetroRenderParameters& Values, const FString& TargetPath, FString& OutError);
	void TestPreviewTextures(const TArray<class UTexture2D*>& Textures);

private:
	TSharedRef<SWidget> BuildLook();
	TSharedRef<SWidget> BuildTextures();
	TSharedRef<SWidget> BuildMeshes();
	TSharedRef<SWidget> TabButton(const FText& Label, int32 Index);
	TSharedRef<SWidget> ActionButton(const FText& Label, const FText& Tip, TFunction<void()> Action);

	/** EditorのWorldと、実行中のPIEのWorldに登録されている全てのComponent（PIEを先に並べる）。 */
	TArray<URetroRenderComponent*> LiveComponents() const;
	URetroRenderComponent* Primary() const;
	void SelectPreset(ERetroRenderPreset Preset);
	void PushLook();
	void PullLook();
	void AddActorToLevel();
	void SaveToPresetAsset();
	TArray<class UTexture2D*> SelectedTextures() const;
	TArray<class UStaticMesh*> SelectedMeshes() const;
	FText StatusText() const;

	/** Look・Textures・Meshesのタブを切り替える。 */
	TSharedPtr<SWidgetSwitcher> Switcher;
	/** Lookタブで、プリセットのパラメータを編集するDetails View。 */
	TSharedPtr<IDetailsView> LookDetails;
	/** Texturesタブで、適用するTexture設定を編集するDetails View。 */
	TSharedPtr<IDetailsView> TextureDetails;
	/** Meshesタブで、ポリゴン削減の設定を編集するDetails View。 */
	TSharedPtr<IDetailsView> MeshDetails;
	/** Lookタブが表示・編集する値。パネルが持ち続け、GCで消えないよう強参照にする。 */
	TStrongObjectPtr<URetroLookEditorState> LookState;
	/** Texturesタブの設定。パネルが持ち続ける強参照。 */
	TStrongObjectPtr<URetroTextureOptions> TextureOptions;
	/** Meshesタブの設定。パネルが持ち続ける強参照。 */
	TStrongObjectPtr<URetroDecimateOptions> MeshOptions;
	/** Lookタブで選んでいるプリセット。 */
	ERetroRenderPreset Preset = ERetroRenderPreset::PS1;
	/** LookタブでCRTの重ね掛けを選んでいるか。 */
	bool bCRTOverlay = false;
	/** Texturesタブに出す、適用予定・結果の報告。 */
	FString TextureReport;
	/** Meshesタブに出す、ベイク・差し替えの結果の報告。 */
	FString MeshReport;
	/** Lookタブに出す、LevelのMaterialの走査・組み込みの結果の報告。 */
	FString LevelReport;
};
