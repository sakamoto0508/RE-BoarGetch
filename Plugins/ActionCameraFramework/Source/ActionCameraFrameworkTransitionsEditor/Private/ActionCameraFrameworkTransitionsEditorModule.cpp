#include "ACFTransitionCatalog.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ICookInfo.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SACFTransitionPreviewPanel.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "ActionCameraFrameworkTransitionsEditor"

/**
 * Transition の Editor モジュール（README「Editor Preview」の章）。ほかの ACF ツールと同じ場所（Window > Developer Tools >
 * Debug、「ACF Camera Tuning」と並ぶ）に「ACF Transition Preview」タブを登録し、コンソールコマンド ACF.Transition.OpenPreview を追加する。
 *
 * クック: Transition の Material と標準のプリセットはソフトパスでしか参照されないため、そのままではクッカーが見つけられない。
 * このモジュールは、/ActionCameraFramework/Transitions 以下の全てのパッケージ（Samples を除く）を、全ての cook-by-the-book に
 * 追加する（UE::Cook::FDelegates::ModifyCook）。そのため、プロジェクトはプラグインを有効にするだけでよい。サンプルの Map も、
 * クックのコマンドラインに -ACFCookTransitionSamples があれば追加する（BuildCookRun:
 * -additionalcookeroptions=-ACFCookTransitionSamples）。
 */
class FActionCameraFrameworkTransitionsEditorModule : public IModuleInterface
{
public:
	static inline const FName TabName = TEXT("ACFTransitionPreview");

	virtual void StartupModule() override
	{
		ModifyCookHandle = UE::Cook::FDelegates::ModifyCook.AddStatic(&FActionCameraFrameworkTransitionsEditorModule::AddTransitionContentToCook);
		if (!FSlateApplication::IsInitialized())
		{
			return; // Slate が無い（コマンドレットなど）ときは、タブを登録しない
		}
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
			{
				return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SACFTransitionPreviewPanel)];
			}))
			.SetDisplayName(LOCTEXT("Tab", "ACF Transition Preview"))
			.SetTooltipText(LOCTEXT("TabTip", "Preview the Action Camera Framework screen transitions and tune their settings."))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetDeveloperToolsDebugCategory());
		bRegistered = true;
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FActionCameraFrameworkTransitionsEditorModule::RegisterBlueprintToolbar));
	}

	virtual void ShutdownModule() override
	{
		UE::Cook::FDelegates::ModifyCook.Remove(ModifyCookHandle);
		if (bRegistered && FSlateApplication::IsInitialized())
		{
			UToolMenus::UnRegisterStartupCallback(this);
			UToolMenus::UnregisterOwner(this);
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
		}
	}

	static void OpenPreview()
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->TryInvokeTab(TabName);
		}
	}

private:
	void RegisterBlueprintToolbar()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("AssetEditor.BlueprintEditor.ToolBar");
		FToolMenuEntry Button = FToolMenuEntry::InitToolBarButton("ACFTransitionPreview",
			FUIAction(FExecuteAction::CreateStatic(&FActionCameraFrameworkTransitionsEditorModule::OpenPreview)),
			LOCTEXT("BlueprintPreview", "Transition Preview"),
			LOCTEXT("BlueprintPreviewTip", "Preview an ACF screen transition or preset while editing this Blueprint."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Play"));
		Toolbar->FindOrAddSection("ACF").AddEntry(Button);
	}

	static void AddTransitionContentToCook(UE::Cook::ICookInfo&, TArray<UE::Cook::FPackageCookRule>& Rules)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.ScanPathsSynchronous({ TEXT("/ActionCameraFramework/Transitions") }, false);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(TEXT("/ActionCameraFramework/Transitions"), Assets, true);
		const bool bSamples = FParse::Param(FCommandLine::Get(), TEXT("ACFCookTransitionSamples"));
		TSet<FName> Added;
		for (const FAssetData& Asset : Assets)
		{
			const bool bSample = Asset.PackagePath.ToString().StartsWith(TEXT("/ActionCameraFramework/Transitions/Samples"));
			if ((bSample && !bSamples) || Added.Contains(Asset.PackageName))
			{
				continue;
			}
			Added.Add(Asset.PackageName);
			UE::Cook::FPackageCookRule& Rule = Rules.AddDefaulted_GetRef();
			Rule.PackageName = Asset.PackageName;
			Rule.InstigatorName = TEXT("ActionCameraFrameworkTransitions");
			Rule.CookRule = UE::Cook::EPackageCookRule::AddToCook;
		}
		UE_LOG(LogACFTransition, Display, TEXT("ACF Transitions: %d packages added to the cook (sample maps %s)."), Added.Num(), bSamples ? TEXT("included") : TEXT("not included; -ACFCookTransitionSamples adds them"));
	}

	FDelegateHandle ModifyCookHandle;
	bool bRegistered = false;
};

static FAutoConsoleCommand GACFOpenTransitionPreview(TEXT("ACF.Transition.OpenPreview"), TEXT("Opens the ACF Transition Preview tab (editor)."), FConsoleCommandDelegate::CreateLambda([]()
{
	FActionCameraFrameworkTransitionsEditorModule::OpenPreview();
}));

IMPLEMENT_MODULE(FActionCameraFrameworkTransitionsEditorModule, ActionCameraFrameworkTransitionsEditor)

#undef LOCTEXT_NAMESPACE
