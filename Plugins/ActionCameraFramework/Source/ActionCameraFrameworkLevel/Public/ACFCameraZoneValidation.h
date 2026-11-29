#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "ACFCameraPresetValidation.h"

class FDataValidationContext;
class UACFCameraZoneComponent;
enum class EDataValidationResult : uint8;

/**
 * カメラゾーンの静的な確認（README のカメラゾーンの章「Editor での検証」）。Editor 専用。UACFCameraZoneComponent::IsDataValid
 * （Data Validation）、UACFCameraZoneComponent::CheckForErrors（Map Check）、テストが同じ実装を使う。ゾーンは読むだけ。
 * 重大度はプリセットと同じ: Error = 作ったとおりには動かない、Warning = 動くがおそらく意図どおりではない、Info = 許されるが
 * 知っておくとよい。Resolver が順序を決める重なったゾーン（優先度、次に小さい体積）はエラーではない。完全な同点
 * （同じ優先度と体積で、パス名で決まる）だけを警告にする。
 */
struct ACTIONCAMERAFRAMEWORKLEVEL_API FACFCameraZoneIssue
{
	/** 問題の重大度。 */
	EACFCameraPresetIssueSeverity Severity = EACFCameraPresetIssueSeverity::Warning;
	/** 変わらない識別子。例: "ACF.Zone.NoShape"（README に一覧がある）。 */
	FName Id;
	/** 問題の説明。 */
	FText Message;

	/** "[Id] Message". */
	FText ToText() const;
};

namespace ACFCameraZoneValidation
{
	/** ゾーン単体の確認: 形、プリセット、ブレンド、待ち時間、Margin、回転の引き継ぎ。Out に追加する。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API void ValidateZone(const UACFCameraZoneComponent& Zone, TArray<FACFCameraZoneIssue>& Out);

	/** World の他のゾーンと比べた確認（重なり、同点）。Out に追加する。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API void ValidateOverlaps(const UACFCameraZoneComponent& Zone, TArray<FACFCameraZoneIssue>& Out);

	/** Both. */
	ACTIONCAMERAFRAMEWORKLEVEL_API void Validate(const UACFCameraZoneComponent& Zone, TArray<FACFCameraZoneIssue>& Out);

	/** Data Validation: エラー・警告・情報を Context に入れる。エラーが1つでもあれば Invalid、無ければ Valid。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API EDataValidationResult Report(const UACFCameraZoneComponent& Zone, TConstArrayView<FACFCameraZoneIssue> Issues, FDataValidationContext& Context);

	/** Map Check: 問題ごとに、ゾーンの Actor へのリンク付きのメッセージを1つ出す。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API void ReportMapCheck(const UACFCameraZoneComponent& Zone, TConstArrayView<FACFCameraZoneIssue> Issues);

	/** Issues の中で一番高い重大度（空なら Info）。 */
	ACTIONCAMERAFRAMEWORKLEVEL_API EACFCameraPresetIssueSeverity MaxSeverity(TConstArrayView<FACFCameraZoneIssue> Issues);
}

#endif // WITH_EDITOR
