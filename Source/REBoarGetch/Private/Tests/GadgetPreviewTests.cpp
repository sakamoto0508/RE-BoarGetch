#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Texture2D.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UI/Facility/BoarGadgetPreviewImage.h"

// 試用プレビュー（映像・紹介画像・表示なし）の選び方と、本編のアミの映像設定の回帰テスト。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetPreviewTest, "REBoarGetch.Spec.GadgetPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarGadgetPreviewTest::RunTest(const FString& Parameters)
{
	UTexture2D* Sheet = UTexture2D::CreateTransient(64, 32);
	UTexture2D* Still = UTexture2D::CreateTransient(16, 16);
	FBoarGadgetPreviewClip Clip;
	TestFalse(TEXT("未設定は映せない"), Clip.IsPlayable());
	Clip.Sheet = Sheet;
	Clip.Columns = 2;
	Clip.Rows = 2;
	Clip.FrameCount = 4;
	TestTrue(TEXT("並びに収まれば映せる"), Clip.IsPlayable());
	Clip.FrameCount = 5;
	TestFalse(TEXT("並びより多いコマ数は映せない"), Clip.IsPlayable());
	Clip.FrameCount = 4;

	auto* Image = NewObject<UBoarGadgetPreviewImage>();
	TestFalse(TEXT("Materialが無ければ出さない"), Image->ShowPreview(Clip, Still) || Image->ShowNoSignal());
	Image->PreviewMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/REBoarGetch/UI/GadgetPreview/MI_UI_GadgetPreview.MI_UI_GadgetPreview"));
	if (!TestNotNull(TEXT("本編のMaterial"), Image->PreviewMaterial.Get()))
		return false;
	TestTrue(TEXT("映像を優先する"), Image->ShowPreview(Clip, Still) && Image->GetDisplayedTexture() == Sheet);
	TestTrue(TEXT("映像が無ければ紹介画像"), Image->ShowPreview({}, Still) && Image->GetDisplayedTexture() == Still);
	TestTrue(TEXT("どちらも無ければ出さない"), !Image->ShowPreview({}, nullptr) && Image->GetDisplayedTexture() == nullptr);

	const auto NoSignal = [Image]
	{
		const auto* Material = Cast<UMaterialInstanceDynamic>(Image->GetBrush().GetResourceObject());
		float Value = -1.f;
		return Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NoSignal")), Value) ? Value : -1.f;
	};
	TestTrue(TEXT("砂嵐の間は画像を持たない"), Image->ShowPreview(Clip, Still) && Image->ShowNoSignal() && Image->GetDisplayedTexture() == nullptr);
	TestEqual(TEXT("砂嵐を映す"), NoSignal(), 1.f);
	TestTrue(TEXT("砂嵐から映像へ戻る"), Image->ShowPreview(Clip, Still) && Image->GetDisplayedTexture() == Sheet);
	TestEqual(TEXT("映像では砂嵐を消す"), NoSignal(), 0.f);

	const auto NetClass = LoadClass<AGadgetBase>(nullptr, TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C"));
	const UGadgetDataAsset* Net = NetClass ? NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition() : nullptr;
	if (!TestTrue(TEXT("アミの映像が設定されている"), Net && Net->PreviewClip.IsPlayable()))
		return false;
	const FBoarGadgetPreviewClip& NetClip = Net->PreviewClip;
	TestTrue(TEXT("コマの並びが画像の大きさを割り切る"), NetClip.Sheet->GetSizeX() % NetClip.Columns == 0 && NetClip.Sheet->GetSizeY() % NetClip.Rows == 0);
	return true;
}
#endif
