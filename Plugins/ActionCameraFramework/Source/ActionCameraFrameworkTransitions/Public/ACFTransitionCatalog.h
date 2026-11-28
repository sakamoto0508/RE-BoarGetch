#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.h"
#include "ACFTransitionCatalog.generated.h"

/** 画面の演出の分類（作り方の違い。README の Transition の章）。 */
UENUM(BlueprintType)
enum class EACFTransitionCategory : uint8
{
	Fade,
	WipeMask,
	IrisSpiral,
	Distortion,
	Digital,
	OverlayAnimation,
	CameraScreenshot,
	CardLoading,
};

/** 演出の ID 1つ分の、変わらない説明。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionEffectInfo
{
	GENERATED_BODY()

	/** 演出。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionEffect Effect = EACFTransitionEffect::None;

	/** カタログの固定 ID。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	int32 Id = 0;

	/** 演出の名前。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	FString Name;

	/** 演出の分類。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionCategory Category = EACFTransitionCategory::Fade;

	/** Close で画面をキャプチャし（UI を含むゲーム画面の静止画）、それを歪める。キャプチャが無いとき（RHI が無い、
	 *  キャプチャの失敗）は、代わりに手続き的な見た目で描く。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	bool bUsesSnapshot = false;

	/** Open でも、直前の Close で取ったキャプチャを使い続ける（Cross Dissolve: 古い画面 → 新しい実際の画面）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	bool bOpenUsesSnapshot = false;

	/** 演出の描き方の1行の説明。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	FString Description;
};

namespace ACFTransition
{
	inline constexpr int32 NumEffects = static_cast<int32>(EACFTransitionEffect::SubjectIris);

	/** 演出の情報。無効な値には None の項目を返す。 */
	ACTIONCAMERAFRAMEWORKTRANSITIONS_API const FACFTransitionEffectInfo& GetEffectInfo(EACFTransitionEffect Effect);

	/** 全ての演出（ID の順）。 */
	ACTIONCAMERAFRAMEWORKTRANSITIONS_API const TArray<FACFTransitionEffectInfo>& GetAllEffects();

	/** 演出の調整済みの既定の見た目（標準のプリセットはここから作る）。 */
	ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionSettings MakeDefaultSettings(EACFTransitionEffect Effect, EACFTransitionPhase Phase = EACFTransitionPhase::Close);

	/** "41"、"SpiralClose"、"Spiral Close"、"spiralclose" → 演出（分からなければ None）。 */
	ACTIONCAMERAFRAMEWORKTRANSITIONS_API EACFTransitionEffect ParseEffect(const FString& Text);

	inline EACFTransitionEffect FromId(int32 Id)
	{
		return (Id >= 1 && Id <= NumEffects) ? static_cast<EACFTransitionEffect>(Id) : EACFTransitionEffect::None;
	}
}
