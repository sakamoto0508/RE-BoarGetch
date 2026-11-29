#include "ACFCameraPreset.h"
#include "ACFCameraNode.h"

#if WITH_EDITOR
#include "ACFCameraPresetValidation.h"
#include "Misc/DataValidation.h"

// 確認は ACFCameraPresetValidation にある（シーケンスとテストと共有する1つの実装）。
// Data Validation は、保存時、「Validate Assets」、DataValidation のコマンドレットからこれを呼ぶ。
EDataValidationResult UACFCameraPreset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	TArray<FACFCameraPresetIssue> Issues;
	ACFCameraPresetValidation::ValidatePreset(*this, Issues);
	return CombineDataValidationResults(Result, ACFCameraPresetValidation::Report(Issues, Context));
}
#endif
