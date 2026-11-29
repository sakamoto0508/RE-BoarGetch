#pragma once

#include "CoreMinimal.h"
#include "ACFCameraPresetValidation.h"
#include "ACFCameraTuning.h"
#include "UObject/SoftObjectPath.h"

class UACFCameraDirector;
class UACFCameraPreset;
class UPackage;

/**
 * 調整した値のうち、プリセットの Asset への適用を待っているもの（README の調整の章）。
 *
 * PIE 中は変更の記録（何が・どの値から・どの値へ変わったか。調整用のコピーは持たない）だけを持つ。共有の Asset への書き込みは
 * 別の明示的な手順で、プレイ中は拒否する。こうして、実行中の要求が足元で Asset の変更を見ることも、Editor のトランザクションが
 * PIE の Undo の範囲に入ることもないようにする（UE は、Undo の履歴に PIE のオブジェクトがあると PIE の終了時に履歴を全て消し、
 * PIE の開始時に Undo の境界を置く）。
 *
 *   Capture  （読み取り専用の実行時の調整 API。パネルを開いている間は1秒に数回、PIE の終了時にも）
 *   Check    （今の Asset との競合と、一時的な候補のコピーへの Preset Validation）
 *   Apply    （1つの FScopedTransaction: Modify / 書き込み / PostEditChangeProperty / MarkPackageDirty。1回の Undo で戻る）
 *   Save     （適用した変更のパッケージだけをディスクへ。失敗は報告し、パッケージは未保存のまま）
 *
 * オブジェクトの参照は持たない。Asset はパスで、プレイヤーと要求はラベル・ハンドルで持つ。ゲームのビルドでは何も動かない。
 */
class FACFCameraTuningChangeSet
{
public:
	/** あるプレイヤーのある要求が調整した、ある Asset のあるノードの、調整できる値1つ。 */
	struct FChange
	{
		/** 誰が調整したか。そのプレイセッションの要求を識別するキー。 */
		FString SourceKey;
		/** 表示用の調整元の名前（例: "PIE 0 / Player 0 / ACFRequest#12 (DebugName)"）。 */
		FString SourceLabel;
		/** 共有のプリセットの Asset（元のもので、調整用のコピーではない）。 */
		FSoftObjectPath Preset;
		/** ノードの識別情報。書き込みの前に毎回確かめる: 位置、クラス、オブジェクト名、ノード全体の並び。 */
		int32 NodeIndex = INDEX_NONE;
		/** ノードのクラス。 */
		FName NodeClass;
		/** ノードのオブジェクト名。 */
		FName NodeName;
		/** プリセットの全ノードのクラスの並び。 */
		TArray<FName> Layout;
		/** 調整したパラメータ。 */
		EACFCameraTuningParameter Parameter = EACFCameraTuningParameter::FollowDamping;
		/** パラメータに対応するノードのプロパティ名。 */
		FName Property;
		/** スカラー値か（false ならベクトル）。 */
		bool bScalar = false;
		/** この要求の調整を最初に見たときの Asset の値（調整した値の元になった値）。 */
		FVector BaseValue = FVector::ZeroVector;
		/** 調整した値。 */
		FVector Value = FVector::ZeroVector;
		/** Apply に含めるか（ユーザーはプレイヤー・要求ごとに変更を外せる）。 */
		bool bInclude = true;

		bool IsChanged() const { return Value != BaseValue; }
	};

	/** 変更がどういう状態か。今の Asset に対して判断する（Undo / Redo や外部での編集が反映されるように）。 */
	enum class EState : uint8
	{
		Unchanged,  // 調整した値 == 元の値: 適用するものは無い
		Pending,    // Asset はまだ元の値: Apply すると書き込む
		Applied,    // Asset は既に調整した値（Apply によるか、他の方法で）
		Conflict,   // Asset・ノード・並びが変更を作ったときと違う、または別のプレイヤーが違う値に調整した
	};

	/** 変更1つの、今の Asset に対する状態。 */
	struct FStatus
	{
		/** 状態。 */
		EState State = EState::Unchanged;
		/** 競合の理由（競合していなければ空）。 */
		FString Reason;
		/** Asset の今の値（読めるとき）。 */
		FVector AssetValue = FVector::ZeroVector;
		/** 適用済みで、そのパッケージに未保存の変更があるか。 */
		bool bUnsaved = false;
	};

	/** Check / Apply / Save の結果。bOk = 頼まれたことをした（またはするはずである）。 */
	struct FReport
	{
		/** 処理が成功したか。 */
		bool bOk = false;
		/** 結果の説明。 */
		FString Message;
		/** 競合の説明。 */
		TArray<FString> Conflicts;
		/** 候補の Asset（変更を適用したものの一時的なコピー）の Preset Validation の結果。 */
		TArray<FACFCameraPresetIssue> Issues;
		/** 検証のエラーの数。 */
		int32 NumErrors = 0;
		/** 検証の警告の数。 */
		int32 NumWarnings = 0;
		/** 検証の情報の数。 */
		int32 NumInfos = 0;
		/** 書き込んだ変更の数（Apply）・保存したパッケージの数（Save）。 */
		int32 NumDone = 0;
		/** 処理の後も未保存の変更が残るパッケージ。 */
		TArray<FString> UnsavedPackages;
	};

	/**
	 * 調整中の要求1つの調整した値を記録する（読み取り専用: GetRequestNodes / GetTuningValue）。新しい項目はその時点の Asset の値を
	 * 元の値にし、既にある項目は調整した値だけを更新する。その要求の変わった値の数を返す。
	 */
	int32 Capture(UACFCameraDirector& Director, FACFCameraRequestHandle Handle, const FString& SourceKey, const FString& SourceLabel);

	/** 要求1つの変更を忘れる（Stop = 捨てる）／全て忘れる。Asset には触れない。 */
	void Discard(const FString& SourceKey);
	void Clear() { Changes.Reset(); }

	const TArray<FChange>& GetChanges() const { return Changes; }
	void SetIncluded(int32 Index, bool bInclude);
	FStatus GetStatus(int32 Index) const;
	int32 CountState(EState State, bool bIncludedOnly) const;
	bool HasUnsavedApplied() const;

	/** Apply が書くものの競合と検証。何も変えない。 */
	FReport Check() const;

	/**
	 * 含める Pending の変更を、1つの Editor のトランザクションで Asset に書く。プレイセッション中、保留中の変更が無いとき、
	 * 競合があるとき、検証エラーがあるとき、bConfirmWarnings でない限り警告があるときは拒否する（何も書かない）。
	 */
	FReport Apply(bool bConfirmWarnings);

	/** 適用した変更のうち、未保存の編集があるパッケージ（そのパッケージだけ）を保存する。 */
	FReport Save();

	/** テスト用: プレイセッションが Apply を止めるか（GEditor->PlayWorld）。 */
	static bool IsPlaySessionRunning();

	/** パッケージ1つをファイルに保存する。失敗したら理由とともに false（読み取り専用のファイル、Asset ではない、保存エラー）。 */
	static bool SavePackage(UPackage& Package, FString& OutError);

private:
	FChange* Find(const FString& SourceKey, const FSoftObjectPath& Preset, int32 NodeIndex, EACFCameraTuningParameter Parameter);
	/** 変更1つの、Asset（並び、ノード、パラメータ、値）と他のプレイヤーの変更に対するその場の確認。 */
	FStatus Evaluate(const FChange& Change) const;

	/** 記録している変更。 */
	TArray<FChange> Changes;
};
