#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

class FDataValidationContext;
class UACFCameraNode;
class UACFCameraPreset;
enum class EDataValidationResult : uint8;

/**
 * カメラのプリセットの Asset の静的な確認。Editor 専用。
 *
 * 1つの実装を、UACFCameraPreset::IsDataValid（Data Validation: 保存時、「Validate Assets」、コマンドレット）、
 * UACFCameraSequence::IsDataValid（ショットの間のプリセットのトランジション）、テストが使う。プリセットは読むだけ: 直したり、範囲に
 * 収めたり、保存したりはしない。実行時の値（NaN の対象、無効なノードの出力など）はカメラの健全性の確認（ACFCameraHealth.h）の
 * 仕事で、このファイルのものではない。ここにはゲームのビルドで動くものは無い。
 *
 * README「Preset の検証」。
 */

/** Error: 作ったとおりには動かない。Warning: 動くが、おそらく意図どおりではない。Info: 許されるが、知っておくとよい。 */
enum class EACFCameraPresetIssueSeverity : uint8
{
	Info,
	Warning,
	Error,
};

/** 見つかった問題1つ。プリセットの階層の問題（ブレンド、ノードが無い、トランジション）では Node / NodeIndex は空。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraPresetIssue
{
	/** 問題の重大度。 */
	EACFCameraPresetIssueSeverity Severity = EACFCameraPresetIssueSeverity::Warning;

	/** 変わらない識別子。例: "ACF.Param.NonFinite"（README に全ての一覧がある）。 */
	FName Id;

	/** 問題のあるプリセット。 */
	const UACFCameraPreset* Preset = nullptr;
	/** 問題のあるノード（プリセットの階層の問題なら null）。 */
	const UACFCameraNode* Node = nullptr;
	/** プリセットの Nodes の中でのノードの位置。 */
	int32 NodeIndex = INDEX_NONE;

	/** パラメータの問題での、ノード・プリセットの中のプロパティのパス（"PivotDamping.Time.X"）。それ以外は空。 */
	FString Property;

	/** 問題の説明。 */
	FText Message;
	/** 直し方。 */
	FText Fix;

	/** Data Validation が表示する文字: "[Id] Node 1 (Orbital Follow): Message Fix"。 */
	FText ToText() const;
};

namespace ACFCameraPresetValidation
{
	/** 1つのプリセットの構造（役割、段、参照）、パラメータ、Collision があるか。OutIssues に追加する。 */
	ACTIONCAMERAFRAMEWORK_API void ValidatePreset(const UACFCameraPreset& Preset, TArray<FACFCameraPresetIssue>& OutIssues);

	/**
	 * From が To へブレンドすることを知る必要がある問題（例: 続くシーケンスのショット）。ブレンドの間、入ってくるカメラ（To）の
	 * PostBlend のノードが、ブレンドの最初のフレームからブレンド後の姿勢に対して動く。
	 */
	ACTIONCAMERAFRAMEWORK_API void ValidateTransition(const UACFCameraPreset* From, const UACFCameraPreset* To, TArray<FACFCameraPresetIssue>& OutIssues);

	/** プリセットに有効な PostBlend のノード（Collision）があれば true: そのカメラは出力のガードの制約を公開する。 */
	ACTIONCAMERAFRAMEWORK_API bool HasCollision(const UACFCameraPreset* Preset);

	/** 問題を Data Validation の Context に追加する（Error / Warning / Info）。エラーが1つでもあれば Invalid、無ければ Valid。 */
	ACTIONCAMERAFRAMEWORK_API EDataValidationResult Report(TConstArrayView<FACFCameraPresetIssue> Issues, FDataValidationContext& Context);
}

#endif // WITH_EDITOR
