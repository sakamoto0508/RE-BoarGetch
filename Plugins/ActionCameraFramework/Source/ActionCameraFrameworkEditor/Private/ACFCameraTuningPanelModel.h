#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTuning.h"
#include "ACFCameraTuningChangeSet.h"
#include "Engine/EngineTypes.h"
#include "UObject/WeakObjectPtrTemplates.h"

class UACFCameraDirector;
class ULocalPlayer;
class UWorld;

/**
 * Editor のカメラの選択、実行時の調整セッションの操作、保留中のプリセットの変更を持つ。
 * 対象は、PIE の World とローカルプレイヤーの弱参照、要求のハンドル、ノードの位置とクラスから解決する。
 * プリセットへの書き込みは明示的な操作で、変更の記録（Change Set）に任せる。
 */
class FACFCameraTuningPanelModel
{
public:
	/** 選択肢に出す PIE の World 1つ。 */
	struct FWorldEntry
	{
		/** World。寿命は延ばさない。 */
		TWeakObjectPtr<UWorld> World;
		/** 表示名。 */
		FString Label;
	};

	/** 選択肢に出すローカルプレイヤー1人。 */
	struct FPlayerEntry
	{
		/** ローカルプレイヤー。寿命は延ばさない。 */
		TWeakObjectPtr<ULocalPlayer> Player;
		/** GameInstance の中でのプレイヤーの番号。 */
		int32 Index = INDEX_NONE;
		/** 表示名。 */
		FString Label;
	};

	/** 選んでいるノードのパラメータの1行（または、要求がそれを調整できない理由）。 */
	struct FParameterRow
	{
		/** パラメータ。 */
		EACFCameraTuningParameter Parameter = EACFCameraTuningParameter::FollowDamping;
		/** 調整できるか。 */
		bool bAvailable = false;
		/** 調整できない理由（調整できるときは空）。 */
		FString Reason;
		/** 今の値。 */
		FACFCameraTuningValue Value;
		/** 入力欄の下限。 */
		double Min = 0.0;
		/** 入力欄の上限。 */
		double Max = 0.0;
	};

	/** Editor から調整できるのは PIE の World だけ（Editor の World、プレビュー、動いていない World はできない）。 */
	static bool IsTunableWorldType(EWorldType::Type Type) { return Type == EWorldType::PIE; }
	static void GetPIEWorlds(TArray<FWorldEntry>& Out);
	static void GetPlayers(UWorld* World, TArray<FPlayerEntry>& Out);

	// --- 選択（各段は、その下の段を消す） ------------------------------------------------------------------------------
	void SelectWorld(UWorld* World);
	void SelectPlayer(ULocalPlayer* Player);
	void SelectRequest(FACFCameraRequestHandle Handle);
	void SelectNode(int32 NodeIndex, FName NodeClass);

	UWorld* GetWorld() const { return World.Get(); }
	ULocalPlayer* GetPlayer() const { return Player.Get(); }
	FACFCameraRequestHandle GetRequest() const { return Request; }
	int32 GetNodeIndex() const { return NodeIndex; }

	/**
	 * 無効になったもの（World が無い・もう PIE ではない、プレイヤーが削除された、要求が終わった、ノードのクラスが変わった）を捨てる。
	 * 選択が変わったら true を返す。軽い処理で、パネルを開いている間は1秒に数回呼ばれる。
	 */
	bool Validate();

	/** 選んでいるプレイヤーの Director。無ければ null（PIE が無い、プレイヤーが古い）。テストは代わりに Director を直接結び付けられる。 */
	UACFCameraDirector* ResolveDirector() const;
	void SetDirectorForTesting(UACFCameraDirector* Director);

	// --- Queries -------------------------------------------------------------------------------------------------
	void GetRequests(TArray<FACFCameraRequestInfo>& Out) const;
	void GetNodes(TArray<FACFCameraTuningNodeInfo>& Out) const;
	/** 選んでいるノードのパラメータの行。その後に、要求が調整できないパラメータとその理由の行。 */
	void GetParameterRows(TArray<FParameterRow>& Out) const;
	FACFCameraTuningStatus GetStatus() const;
	bool IsTuning() const { return GetStatus().bTuning; }

	// --- 操作（実行時の調整 API。メッセージが何が起きたかを伝える） ----------------------------------------------------
	EACFCameraTuningResult Start();
	EACFCameraTuningResult Stop();
	/** 選んでいるノードのパラメータに書く。無効な値は実行時の処理が拒否し、何も変えない。 */
	EACFCameraTuningResult SetValue(EACFCameraTuningParameter Parameter, const FVector& Value);
	EACFCameraTuningResult SetComponent(EACFCameraTuningParameter Parameter, int32 Axis, double Value);
	EACFCameraTuningResult ResetParameter(EACFCameraTuningParameter Parameter);
	EACFCameraTuningResult ResetAll();

	/**
	 * 2つ目の要求や Rig を使わない A / B の比較。「Show Original」は全てのノードの調整した値を覚えてから元に戻し（要求は Rig の
	 * 状態を保つ）、「Show Tuned」はそれを書き戻す。元の値を表示している間は編集できない。対象が変わったとき・調整を止めたとき・
	 * パネルを閉じたときに比較は終わる。
	 */
	EACFCameraTuningResult ToggleCompare();
	bool IsShowingOriginal() const { return bShowingOriginal; }

	const FString& GetLastMessage() const { return LastMessage; }

	// --- プリセットの Asset のために記録する変更（ACFCameraTuningChangeSet.h、README の調整の章） --------------------
	FACFCameraTuningPanelModel();
	~FACFCameraTuningPanelModel();
	FACFCameraTuningPanelModel(const FACFCameraTuningPanelModel&) = delete;
	FACFCameraTuningPanelModel& operator=(const FACFCameraTuningPanelModel&) = delete;

	/**
	 * 全ての PIE のプレイヤー（またはテスト用の Director）の、調整中の全ての要求の調整した値を記録する。読み取り専用。パネルは
	 * 更新のたびに呼び、PIE が終わる直前にもう一度呼ばれる（その後、調整用のコピーは無くなるため）。
	 * 元の値をプレビューしている要求は、前に記録した調整した値を保つ。
	 */
	int32 CaptureAll();
	FACFCameraTuningChangeSet& GetChangeSet() { return ChangeSet; }
	const FACFCameraTuningChangeSet& GetChangeSet() const { return ChangeSet; }
	/** Check / Apply / Save を行い、結果を最後のメッセージにする。 */
	FACFCameraTuningChangeSet::FReport CheckChanges();
	FACFCameraTuningChangeSet::FReport ApplyChanges(bool bConfirmWarnings);
	FACFCameraTuningChangeSet::FReport SaveChanges();
	/** 選んでいるプレイヤーの要求のキー・ラベル（変更の記録がこの名前で記録する）。 */
	FString MakeSourceKey(FACFCameraRequestHandle Handle) const;
	FString MakeSourceLabel(const FACFCameraRequestInfo& Info) const;

private:
	void OnPrePIEEnded(bool bIsSimulating);
	/** PIE の終了を受けるための登録。破棄時に外す。 */
	FDelegateHandle PrePIEEndedHandle;
	/** プリセットの Asset に適用する変更の記録。 */
	FACFCameraTuningChangeSet ChangeSet;

	EACFCameraTuningResult Report(EACFCameraTuningResult Result, const FString& What);
	bool NodeMatches(UACFCameraDirector& Director) const;
	void ClearCompare();

	/** 選んでいる PIE の World。寿命は延ばさない。 */
	TWeakObjectPtr<UWorld> World;
	/** 選んでいるローカルプレイヤー。寿命は延ばさない。 */
	TWeakObjectPtr<ULocalPlayer> Player;
	/** 選んでいる要求。 */
	FACFCameraRequestHandle Request;
	/** 選んでいるノードの位置。 */
	int32 NodeIndex = INDEX_NONE;
	/** 選んでいるノードのクラス（変わっていたら書き込まない）。 */
	FName NodeClass;
	/** テストが直接結び付けた Director。寿命は延ばさない。 */
	TWeakObjectPtr<UACFCameraDirector> TestDirector;

	/** A / B の比較で退避した、調整した値1つ。 */
	struct FStashed
	{
		/** ノードの位置。 */
		int32 NodeIndex = INDEX_NONE;
		/** パラメータ。 */
		EACFCameraTuningParameter Parameter = EACFCameraTuningParameter::FollowDamping;
		/** 調整した値。 */
		FVector Value = FVector::ZeroVector;
	};
	/** A / B の比較で退避した、調整した値。 */
	TArray<FStashed> CompareStash;
	/** 元の値を表示しているか。 */
	bool bShowingOriginal = false;
	/** 最後の操作の結果のメッセージ。 */
	FString LastMessage;
};
