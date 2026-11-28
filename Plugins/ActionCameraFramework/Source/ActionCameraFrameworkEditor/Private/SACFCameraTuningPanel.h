#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTuningPanelModel.h"
#include "ACFCameraDiagnosticsModel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

template <typename OptionType> class SComboBox;
class SVerticalBox;

/**
 * PIE のカメラを調整・診断する Editor のタブ。ビューは、選んだ World・プレイヤー・要求を共有する。
 * タブを開いている間、Slate の Timer がモデルを定期的に読む。実行時の調整と、プリセットの Check / Apply / Save は
 * モデルを通して行う。
 */
class SACFCameraTuningPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SACFCameraTuningPanel) {}
		/** テストは Director を直接結び付ける（PIE は要らない）。 */
		SLATE_ARGUMENT(TWeakObjectPtr<UACFCameraDirector>, DirectorForTesting)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** モデルを読み直す（Timer もこれを行う）。テストのために public。 */
	void Refresh();

	FACFCameraTuningPanelModel& GetModel() { return *Model; }
	int32 GetNumListedRequests() const { return RequestItems.Num(); }
	int32 GetNumListedNodes() const { return NodeItems.Num(); }
	int32 GetNumParameterRows() const { return Rows.Num(); }

	// ボタンと入力欄の処理（テストはクリックと同じようにこれを呼ぶ）。
	FReply OnStart();
	FReply OnStop();
	FReply OnResetAll();
	FReply OnCompare();
	FReply OnResetParameter(EACFCameraTuningParameter Parameter);
	void OnComponentCommitted(double Value, ETextCommit::Type Commit, EACFCameraTuningParameter Parameter, int32 Axis);
	void OnRequestSelected(TSharedPtr<FACFCameraRequestInfo> Item, ESelectInfo::Type Info);
	void OnNodeSelected(TSharedPtr<FACFCameraTuningNodeInfo> Item, ESelectInfo::Type Info);

	// プリセットの Asset に適用する変更（README の調整の章）。
	FReply OnCheckChanges();
	FReply OnApplyChanges();
	FReply OnSaveChanges();
	FReply OnClearChanges();
	void SetConfirmWarnings(bool bConfirm) { bConfirmWarnings = bConfirm; }
	bool CanApply() const;
	int32 GetNumChangeRows() const { return NumChangeRows; }
	const FString& GetValidationText() const { return ValidationText; }
	FText GetChangeStateText(int32 ChangeIndex) const;
	FText GetChangesSummary() const;

	// 同じ対象の Profiler / Debugger / Composition のビュー（README の診断の章）。
	enum class EView : uint8 { Tuning, Profiler, Debugger, Composition };
	void SetActiveView(EView View);
	EView GetActiveView() const { return ActiveView; }
	FACFCameraDiagnosticsModel& GetDiagnostics() { return *Diagnostics; }
	FReply OnStartProfiling();
	FReply OnStopProfiling();
	FReply OnResetStatistics();
	FReply OnCaptureBaseline();
	/** 表示しているビューの文字（テストは、ユーザーが読むものを読む）。 */
	const FString& GetProfilerText() const { return ProfilerText; }
	const FString& GetDebuggerText() const { return DebuggerText; }
	const FString& GetCompositionText() const { return CompositionText; }
	/** 行った診断の更新の回数（表示しているビューの分だけ行う。テストがそれを確かめる）。 */
	int32 GetNumDiagnosticsRefreshes() const { return NumDiagnosticsRefreshes; }
	/** 実際に計算し直した計測の統計の回数（最大で1秒に1回と、ボタンの後）。 */
	int32 GetNumProfileComputations() const { return NumProfileComputations; }

private:
	TSharedRef<SWidget> MakeTargetSelectors();
	TSharedRef<SWidget> MakeTuningActions();
	TSharedRef<SWidget> MakeTuningView();
	TSharedRef<SWidget> MakeProfilerView();
	TSharedRef<SWidget> MakeDebuggerView();
	TSharedRef<SWidget> MakeCompositionView();
	void RefreshDiagnostics();
	/** 表示しているビュー。 */
	EView ActiveView = EView::Tuning;
	/** Profiler のビューの文字。 */
	FString ProfilerText;
	/** Debugger のビューの文字。 */
	FString DebuggerText;
	/** Composition のビューの文字。 */
	FString CompositionText;
	/** 行った診断の更新の回数。 */
	int32 NumDiagnosticsRefreshes = 0;
	/** 最後に計測の統計を計算した時刻（実時間・秒）。 */
	double LastProfileUpdate = 0.0;
	/** 計測の統計を計算し直すべきか（ボタンの後など）。 */
	bool bProfileDirty = true;
	/** 計測の統計を計算し直した回数。 */
	int32 NumProfileComputations = 0;

	TSharedRef<SWidget> MakeChangesSection();
	void RebuildChangesBox();
	FText GetChangeDescription(int32 Index) const;
	void ShowReport(const FACFCameraTuningChangeSet::FReport& Report);
	/** 変更の一覧の行を並べる Box。 */
	TSharedPtr<SVerticalBox> ChangesBox;
	/** 変更の一覧の形（変わったときだけ行を作り直す）。 */
	FString ChangesShape;
	/** 変更の一覧の行の数。 */
	int32 NumChangeRows = 0;
	/** 最後の検証の結果の文字。 */
	FString ValidationText;
	/** 警告があっても Apply することを確認したか。 */
	bool bConfirmWarnings = false;

	EActiveTimerReturnType OnTimer(double CurrentTime, float DeltaTime);
	void RebuildParameterBox();
	TSharedRef<SWidget> MakeParameterRow(int32 RowIndex, const FText& Tooltip);
	TSharedRef<ITableRow> MakeRequestRow(TSharedPtr<FACFCameraRequestInfo> Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> MakeNodeRow(TSharedPtr<FACFCameraTuningNodeInfo> Item, const TSharedRef<STableViewBase>& Owner);
	bool CanStart() const;
	bool CanEdit() const;
	FText GetTargetText() const;

	/** 選択と操作を持つモデル。 */
	TSharedPtr<FACFCameraTuningPanelModel> Model;
	/** Model より後に宣言して、先に破棄する（モデルを参照し、自分が強制した Profiler を解放するため）。 */
	TSharedPtr<FACFCameraDiagnosticsModel> Diagnostics;

	/** World の選択肢。 */
	TArray<TSharedPtr<FACFCameraTuningPanelModel::FWorldEntry>> WorldItems;
	/** プレイヤーの選択肢。 */
	TArray<TSharedPtr<FACFCameraTuningPanelModel::FPlayerEntry>> PlayerItems;
	/** 要求の一覧の項目。 */
	TArray<TSharedPtr<FACFCameraRequestInfo>> RequestItems;
	/** ノードの一覧の項目。 */
	TArray<TSharedPtr<FACFCameraTuningNodeInfo>> NodeItems;
	/** パラメータの行。 */
	TArray<FACFCameraTuningPanelModel::FParameterRow> Rows;
	/** パラメータの Box の形（ノード・パラメータ・調整できるか）。変わったときだけ作り直す。 */
	FString RowsShape;

	/** World を選ぶ Combo Box。 */
	TSharedPtr<SComboBox<TSharedPtr<FACFCameraTuningPanelModel::FWorldEntry>>> WorldCombo;
	/** プレイヤーを選ぶ Combo Box。 */
	TSharedPtr<SComboBox<TSharedPtr<FACFCameraTuningPanelModel::FPlayerEntry>>> PlayerCombo;
	/** 要求の一覧。 */
	TSharedPtr<SListView<TSharedPtr<FACFCameraRequestInfo>>> RequestList;
	/** ノードの一覧。 */
	TSharedPtr<SListView<TSharedPtr<FACFCameraTuningNodeInfo>>> NodeList;
	/** パラメータの行を並べる Box。 */
	TSharedPtr<SVerticalBox> ParameterBox;
};
