#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.h"
#include "UObject/Object.h"
#include "ACFTransitionPreviewSettings.generated.h"

/** プレビュータブで編集する値（タブの Details View に表示する）。 */
UCLASS(Transient)
class UACFTransitionPreviewSettings : public UObject
{
	GENERATED_BODY()

public:
	/** 今の画面を覆う演出（Close）。 */
	UPROPERTY(EditAnywhere, Category = "Transition")
	FACFTransitionSettings Close;

	/** Hold の後に画面を見せる演出（Open）。Close と別の演出にしてもよい。 */
	UPROPERTY(EditAnywhere, Category = "Transition")
	FACFTransitionSettings Open;

	/** プレビューで、Close と Open の間に覆った画面を保つ秒数。 */
	UPROPERTY(EditAnywhere, Category = "Preview", meta = (ClampMin = "0", ClampMax = "3"))
	float HoldSeconds = 0.4f;

	/** Stop を押すまで、Close・Hold・Open をこのプレビューで繰り返すか。 */
	UPROPERTY(EditAnywhere, Category = "Preview")
	bool bLoop = false;
};

