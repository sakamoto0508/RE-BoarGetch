#include "DataSync/BoarTuningCommands.h"

#include "Boar/BoarDataAsset.h"
#include "DataSync/BoarTuningSync.h"
#include "DataSync/BoarUITextAsset.h"
#include "DataSync/BoarUITextSync.h"
#include "HAL/IConsoleManager.h"
#include "Logging/MessageLog.h"
#include "MessageLogModule.h"
#include "Misc/App.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "BoarTuningCommands"

namespace
{
	// ボアのBPが参照しているDataAsset。移動や改名をしたときはここを直す。
	const TCHAR* const TuningAssetPath = TEXT("/Game/REBoarGetch/DataAssets/Boar/DA_BoarDataAsset.DA_BoarDataAsset");
	const FName TuningLogName(TEXT("BoarDataSync"));
	const FName TextLogName(TEXT("BoarUITextSync"));
	const FName TuningMenuOwner(TEXT("BoarTuningCommands"));

	using FTuningOperation = bool (*)(const FBoarTuningSyncContext&, FBoarTuningReport&);
	using FTextOperation = bool (*)(const FBoarUITextSyncContext&, FBoarTuningReport&);

	bool IsInteractive()
	{
		return !FApp::IsUnattended() && !IsRunningCommandlet();
	}

	void ShowReport(const FName& LogName, const FString& Title, bool bSucceeded, const FBoarTuningReport& Report)
	{
		// FMessageLogは同じ内容をOutput Logにも出す。
		FMessageLog Log(LogName);
		Log.NewPage(FText::FromString(Title));

		for (const FBoarTuningMessage& Message : Report.Messages)
		{
			const FText Text = FText::FromString(Message.Text);

			switch (Message.Severity)
			{
			case EBoarTuningSeverity::Error:
				Log.Error(Text);
				break;
			case EBoarTuningSeverity::Warning:
				Log.Warning(Text);
				break;
			case EBoarTuningSeverity::Info:
				Log.Info(Text);
				break;
			}
		}

		const FString Summary = FString::Printf(TEXT("%s：%s（エラー%d件、警告%d件）"), *Title, bSucceeded ? TEXT("完了") : TEXT("中止"),
			Report.Count(EBoarTuningSeverity::Error), Report.Count(EBoarTuningSeverity::Warning));

		if (bSucceeded)
			Log.Info(FText::FromString(Summary));
		else
			Log.Error(FText::FromString(Summary));

		if (IsInteractive())
			Log.Open(EMessageSeverity::Info, true);
	}

	void RunOperation(const FString& Title, FTuningOperation Operation)
	{
		FBoarTuningReport Report;
		FBoarTuningSyncContext Context;
		Context.Asset = LoadObject<UBoarDataAsset>(nullptr, TuningAssetPath);
		Context.CsvPath = FPaths::ProjectDir() / TEXT("Tuning/BoarArchetypes.csv");
		Context.BasePath = FPaths::ProjectDir() / TEXT("Tuning/Base/BoarArchetypes.base.csv");
		Context.BackupDirectory = FPaths::ProjectSavedDir() / TEXT("DataSync/Backup");
		Context.SaveAsset = &BoarTuningSync::SaveAssetPackage;

		if (!Context.Asset)
			Report.Error(FString::Printf(TEXT("対象のDataAssetを読み込めません：%s"), TuningAssetPath));

		const bool bSucceeded = Context.Asset && Operation(Context, Report);
		ShowReport(TuningLogName, Title, bSucceeded, Report);
	}

	bool ConfirmTextChanges(const TArray<FString>& Changes)
	{
		const FText Question = FText::Format(LOCTEXT("ConfirmTextImport", "次の{0}件の文章をDataAssetへ反映して保存します。\nExcelによる意図しない変換がないか確認してください（⏎は改行）。\n\n{1}\n\n反映しますか？"),
			FText::AsNumber(Changes.Num()), FText::FromString(FString::Join(Changes, TEXT("\n"))));
		return FMessageDialog::Open(EAppMsgType::YesNo, EAppReturnType::No, Question) == EAppReturnType::Yes;
	}

	void RunTextOperation(const FString& Title, FTextOperation Operation)
	{
		FBoarTuningReport Report;
		FBoarUITextSyncContext Context;
		Context.CsvPath = FPaths::ProjectDir() / TEXT("Tuning/UITexts.csv");
		Context.BasePath = FPaths::ProjectDir() / TEXT("Tuning/Base/UITexts.base.csv");
		Context.BackupDirectory = FPaths::ProjectSavedDir() / TEXT("DataSync/Backup");
		Context.SaveAsset = &BoarTuningSync::SaveAssetPackage;

		if (IsInteractive())
			Context.ConfirmChanges = &ConfirmTextChanges;

		for (const TCHAR* Path : BoarUITextAsset::GetSyncedAssetPaths())
		{
			if (UObject* Asset = LoadObject<UObject>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPaths::GetBaseFilename(Path))))
				Context.Assets.Add(Asset);
			else
				Report.Error(FString::Printf(TEXT("対象のDataAssetを読み込めません：%s"), Path));
		}

		BoarUITextAsset::WarnUnlistedAssets(BoarUITextAsset::FindCandidateAssetPaths(), Report);
		const bool bSucceeded = !Report.HasErrors() && Operation(Context, Report);
		ShowReport(TextLogName, Title, bSucceeded, Report);
	}

	// ボア調整値と表示テキストのどちらの再生成でも使う確認。
	bool ConfirmRegenerate()
	{
		if (!IsInteractive())
			return true;

		const FText Question = LOCTEXT("ConfirmRegenerate", "CSVの内容を破棄し、DataAssetの値から作り直します。\n未取り込みの変更は失われます（旧ファイルはSaved/DataSync/Backupへ退避します）。\n\n実行しますか？");
		return FMessageDialog::Open(EAppMsgType::YesNo, EAppReturnType::No, Question) == EAppReturnType::Yes;
	}

	void RunExport()
	{
		RunOperation(TEXT("ボア調整値のExport"), &BoarTuningSync::Export);
	}

	void RunImport()
	{
		RunOperation(TEXT("ボア調整値のImport"), &BoarTuningSync::Import);
	}

	void RunRegenerate()
	{
		if (ConfirmRegenerate())
			RunOperation(TEXT("ボア調整値CSVの再生成"), &BoarTuningSync::Regenerate);
	}

	void RunTextExport()
	{
		RunTextOperation(TEXT("表示テキストのExport"), &BoarUITextSync::Export);
	}

	void RunTextImport()
	{
		RunTextOperation(TEXT("表示テキストのImport"), &BoarUITextSync::Import);
	}

	void RunTextRegenerate()
	{
		if (ConfirmRegenerate())
			RunTextOperation(TEXT("表示テキストCSVの再生成"), &BoarUITextSync::Regenerate);
	}

	void RegisterMenu()
	{
		FToolMenuOwnerScoped Owner(TuningMenuOwner);
		FToolMenuSection& Section = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("BoarTuning", LOCTEXT("Section", "ボア調整値（CSV）"));

		Section.AddMenuEntry("BoarTuningExport", LOCTEXT("Export", "Export（DataAsset → CSV）"),
			LOCTEXT("ExportTip", "DataAssetの値をTuning/BoarArchetypes.csvへ書き出します。CSVに未取り込みの変更があれば中止します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunExport)));
		Section.AddMenuEntry("BoarTuningImport", LOCTEXT("Import", "Import（CSV → DataAsset）"),
			LOCTEXT("ImportTip", "CSVの変更をDataAssetへ取り込んで保存します。衝突やエラーが1件でもあれば中止します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunImport)));
		Section.AddMenuEntry("BoarTuningRegenerate", LOCTEXT("Regenerate", "CSVを破棄して再生成"),
			LOCTEXT("RegenerateTip", "CSVとBaseを退避してから、DataAssetの値で作り直します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunRegenerate)));

		FToolMenuSection& TextSection = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("BoarUIText", LOCTEXT("TextSection", "表示テキスト（CSV）"));

		TextSection.AddMenuEntry("BoarUITextExport", LOCTEXT("TextExport", "Export（DataAsset → CSV）"),
			LOCTEXT("TextExportTip", "DataAssetの文章をTuning/UITexts.csvへ書き出します。CSVに未取り込みの変更があれば中止します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunTextExport)));
		TextSection.AddMenuEntry("BoarUITextImport", LOCTEXT("TextImport", "Import（CSV → DataAsset）"),
			LOCTEXT("TextImportTip", "変更の一覧を確認してから、CSVの文章をDataAssetへ取り込んで保存します。衝突やエラーが1件でもあれば中止します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunTextImport)));
		TextSection.AddMenuEntry("BoarUITextRegenerate", LOCTEXT("TextRegenerate", "CSVを破棄して再生成"),
			LOCTEXT("TextRegenerateTip", "CSVとBaseを退避してから、DataAssetの文章で作り直します。"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunTextRegenerate)));
	}
}

void FBoarTuningCommands::Register()
{
	FMessageLogModule& MessageLog = FModuleManager::LoadModuleChecked<FMessageLogModule>("MessageLog");
	MessageLog.RegisterLogListing(TuningLogName, LOCTEXT("LogLabel", "ボア調整値の同期"));
	MessageLog.RegisterLogListing(TextLogName, LOCTEXT("TextLogLabel", "表示テキストの同期"));

	IConsoleManager& Console = IConsoleManager::Get();
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarTuning.Export"), TEXT("ボア調整値をDataAssetからCSVへ書き出す。"), FConsoleCommandDelegate::CreateStatic(&RunExport)));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarTuning.Import"), TEXT("ボア調整値をCSVからDataAssetへ取り込んで保存する。"), FConsoleCommandDelegate::CreateStatic(&RunImport)));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarTuning.Regenerate"), TEXT("CSVを破棄し、DataAssetから作り直す。旧ファイルは退避する。"), FConsoleCommandDelegate::CreateStatic(&RunRegenerate)));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarUIText.Export"), TEXT("表示テキストをDataAssetからCSVへ書き出す。"), FConsoleCommandDelegate::CreateStatic(&RunTextExport)));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarUIText.Import"), TEXT("表示テキストをCSVからDataAssetへ取り込んで保存する。"), FConsoleCommandDelegate::CreateStatic(&RunTextImport)));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("BoarUIText.Regenerate"), TEXT("表示テキストのCSVを破棄し、DataAssetから作り直す。旧ファイルは退避する。"), FConsoleCommandDelegate::CreateStatic(&RunTextRegenerate)));

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterMenu));
}

void FBoarTuningCommands::Unregister()
{
	for (IConsoleObject* Command : ConsoleCommands)
		IConsoleManager::Get().UnregisterConsoleObject(Command);

	ConsoleCommands.Empty();

	if (UToolMenus::IsToolMenuUIEnabled())
		UToolMenus::UnregisterOwner(TuningMenuOwner);

	// 終了時はMessageLogモジュールが先に破棄されていることがある。
	if (FMessageLogModule* MessageLog = FModuleManager::GetModulePtr<FMessageLogModule>("MessageLog"))
	{
		MessageLog->UnregisterLogListing(TuningLogName);
		MessageLog->UnregisterLogListing(TextLogName);
	}
}

#undef LOCTEXT_NAMESPACE
