#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Slate/WidgetRenderer.h"
#include "UI/RetroUIRetainerBox.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

#define RETRO_UI_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "RetroRender.UI." Name, EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

namespace RetroUITests
{
	static float Scalar(const URetroUIRetainerBox* Box, const TCHAR* Name)
	{
		float Value = -1.f;
		if (const UMaterialInstanceDynamic* MID = Box->GetEffectMaterial()) MID->GetScalarParameterValue(FName(Name), Value);
		return Value;
	}
	static TStrongObjectPtr<URetroUIRetainerBox> NewBox(ERetroUIPreset Preset)
	{
		TStrongObjectPtr<URetroUIRetainerBox> Box(NewObject<URetroUIRetainerBox>());
		Box->SetPreset(Preset);
		return Box;
	}
	static const ERetroUIPreset Looks[] = {ERetroUIPreset::GreenTerminal, ERetroUIPreset::AmberTerminal, ERetroUIPreset::ColorCRT, ERetroUIPreset::RetroPixel};
}
using namespace RetroUITests;

RETRO_UI_TEST(FRetroUIParametersTest, "Parameters")
bool FRetroUIParametersTest::RunTest(const FString&)
{
	int32 Floats = 0;
	for (TFieldIterator<FFloatProperty> It(FRetroUIParameters::StaticStruct()); It; ++It) ++Floats;
	TestEqual(TEXT("every float is described"), GetRetroUIParameterDescriptors().Num(), Floats);
	const FRetroUIParameters Neutral;
	const UMaterial* Material = Cast<UMaterial>(URetroUIRetainerBox::GetMaterialPath().TryLoad());
	if (!TestNotNull(TEXT("effect material"), Material)) return false;
	TestEqual(TEXT("material domain"), int32(Material->MaterialDomain), int32(MD_UI));
	for (const FRetroUIParameterDescriptor& D : GetRetroUIParameterDescriptors())
	{
		const FFloatProperty* Property = FindFProperty<FFloatProperty>(FRetroUIParameters::StaticStruct(), D.Name);
		TestTrue(FString::Printf(TEXT("%s names its own member"), D.Name), Property && Property->ContainerPtrToValuePtr<float>(&Neutral) == &(Neutral.*(D.Member)));
		float Unused;
		TestTrue(FString::Printf(TEXT("%s exists in the material"), D.Name), Material->GetScalarParameterValue(FName(D.Name), Unused));
#if WITH_EDITOR
		if (Property)
		{
			TestEqual(FString::Printf(TEXT("%s slider min"), D.Name), Property->GetFloatMetaData(TEXT("ClampMin")), D.Min);
			TestEqual(FString::Printf(TEXT("%s slider max"), D.Name), Property->GetFloatMetaData(TEXT("ClampMax")), D.Max);
		}
#endif
		for (const float Bad : {D.Min - 100.f, D.Max + 100.f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
		{
			FRetroUIParameters P;
			P.*(D.Member) = Bad;
			P.Sanitize();
			TestTrue(FString::Printf(TEXT("%s is clamped"), D.Name), P.*(D.Member) >= D.Min && P.*(D.Member) <= D.Max);
		}
		for (const ERetroUIPreset Preset : Looks)
		{
			const float V = MakeRetroUIPreset(Preset).*(D.Member);
			TestTrue(FString::Printf(TEXT("%s preset %d in range"), D.Name, int32(Preset)), V >= D.Min && V <= D.Max);
		}
	}
	for (const ERetroUIPreset Preset : Looks) TestEqual(TEXT("standard presets never bend the screen"), MakeRetroUIPreset(Preset).Curvature, 0.f);
	FRetroUIParameters Bad;
	Bad.Tint = FLinearColor(std::numeric_limits<float>::quiet_NaN(), 0, 0);
	Bad.Sanitize();
	TestEqual(TEXT("broken tint"), Bad.Tint, FLinearColor::White);
	return true;
}

RETRO_UI_TEST(FRetroUIWidgetTest, "Widget")
bool FRetroUIWidgetTest::RunTest(const FString&)
{
	const TStrongObjectPtr<URetroUIRetainerBox> Box(NewObject<URetroUIRetainerBox>());
	TestEqual(TEXT("off by default"), Box->GetPreset(), ERetroUIPreset::Off);
	TestEqual(TEXT("does not catch clicks on empty space"), Box->GetVisibility(), ESlateVisibility::SelfHitTestInvisible);
	Box->SetPreset(ERetroUIPreset::GreenTerminal); // まだ表示していないWidgetへの設定
	TSharedPtr<SWidget> Slate = Box->TakeWidget();
	TestTrue(TEXT("retained while active"), Box->IsRetainRendering());
	TestEqual(TEXT("mono"), Scalar(Box.Get(), TEXT("Monochrome")), 1.f);

	Box->SetEffectStrength(0.f);
	TestFalse(TEXT("strength 0 draws directly"), Box->IsRetainRendering());
	Box->SetEffectStrength(std::numeric_limits<float>::quiet_NaN());
	TestEqual(TEXT("NaN strength is ignored"), Box->GetEffectStrength(), 0.f);
	Box->SetEffectStrength(5.f);
	TestEqual(TEXT("strength is clamped"), Box->GetEffectStrength(), 1.f);
	for (int32 i = 0; i < 4; ++i)
	{
		Box->SetRetroEnabled(false);
		TestFalse(TEXT("disabled draws directly"), Box->IsRetainRendering());
		Box->SetRetroEnabled(true);
		TestTrue(TEXT("enabled again"), Box->IsRetainRendering() && Box->GetPreset() == ERetroUIPreset::GreenTerminal);
	}
	Box->SetPreset(ERetroUIPreset(77));
	TestEqual(TEXT("invalid preset is ignored"), Box->GetPreset(), ERetroUIPreset::GreenTerminal);

	Box->SetTint(FLinearColor::Red);
	FLinearColor Tint;
	Box->GetEffectMaterial()->GetVectorParameterValue(FName(TEXT("TintColor")), Tint);
	TestTrue(TEXT("tint reaches the material"), Tint.Equals(FLinearColor(1, 0, 0, 1), .01f));
	Box->ClearTint();
	TestEqual(TEXT("tint back to the preset"), Box->GetParameters().Tint, MakeRetroUIPreset(ERetroUIPreset::GreenTerminal).Tint);

	FRetroUIParameters P = Box->GetParameters();
	P.Noise = 99.f;
	P.Curvature = .05f;
	Box->SetParameters(P);
	TestEqual(TEXT("own values select Custom"), Box->GetPreset(), ERetroUIPreset::Custom);
	TestEqual(TEXT("own values are clamped"), Scalar(Box.Get(), TEXT("Noise")), .5f);
	TestEqual(TEXT("curvature needs permission"), Scalar(Box.Get(), TEXT("Curvature")), 0.f);

	const TStrongObjectPtr<URetroUIPresetData> Asset(NewObject<URetroUIPresetData>());
	Asset->Parameters.Glow = .77f;
	Box->SetCustomPresetAsset(Asset.Get());
	TestEqual(TEXT("saved preset"), Scalar(Box.Get(), TEXT("Glow")), .77f);
	Box->SetCustomPresetAsset(nullptr);
	TestEqual(TEXT("own values again"), Scalar(Box.Get(), TEXT("Noise")), .5f);

	const TStrongObjectPtr<URetroUIRetainerBox> Other = NewBox(ERetroUIPreset::RetroPixel);
	TSharedPtr<SWidget> OtherSlate = Other->TakeWidget();
	TestTrue(TEXT("own material per widget"), Other->GetEffectMaterial() && Other->GetEffectMaterial() != Box->GetEffectMaterial());
	TestEqual(TEXT("settings do not leak"), Scalar(Other.Get(), TEXT("Noise")), 0.f);

	Box->ResetRetroUI();
	TestTrue(TEXT("reset"), Box->GetPreset() == ERetroUIPreset::Off && !Box->IsRetainRendering() && Box->GetEffectStrength() == 1.f);
	TestTrue(TEXT("the other widget is untouched"), Other->IsRetainRendering());

	// 破棄して、同じWidgetをもう一度表示する。
	OtherSlate.Reset();
	Other->ReleaseSlateResources(true);
	TestNull(TEXT("released with the widget"), Other->GetEffectMaterial());
	OtherSlate = Other->TakeWidget();
	TestTrue(TEXT("shown again with its settings"), Other->IsRetainRendering() && Scalar(Other.Get(), TEXT("Pixelation")) == 1.f);
	return true;
}

#if WITH_EDITOR
/** Designerでの操作。Presetを選び直しても、自分で調整した値は失われない。Designer用の表示はEditorの中でしか作れない。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRetroUIDesignerTest, "RetroRender.UI.Designer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRetroUIDesignerTest::RunTest(const FString&)
{
	const TStrongObjectPtr<URetroUIRetainerBox> Box(NewObject<URetroUIRetainerBox>());
	FProperty* Property = FindFProperty<FProperty>(URetroUIRetainerBox::StaticClass(), GET_MEMBER_NAME_CHECKED(URetroUIRetainerBox, Preset));
	auto Pick = [&](ERetroUIPreset Preset) { Box->Preset = Preset; FPropertyChangedEvent Event(Property); Box->PostEditChangeProperty(Event); };
	Pick(ERetroUIPreset::GreenTerminal);
	Pick(ERetroUIPreset::AmberTerminal);
	Pick(ERetroUIPreset::Custom);
	TestEqual(TEXT("Custom starts from the last preset"), Box->Parameters.Vignette, MakeRetroUIPreset(ERetroUIPreset::AmberTerminal).Vignette);
	Box->Parameters.Glow = .123f;
	Pick(ERetroUIPreset::ColorCRT);
	Pick(ERetroUIPreset::Custom);
	TestEqual(TEXT("own tuning is kept"), Box->Parameters.Glow, .123f);
	Box->SetDesignerFlags(EWidgetDesignFlags::Designing);
	const TSharedRef<SWidget> Slate = Box->TakeWidget();
	TestTrue(TEXT("the effect is shown in the Designer"), Box->IsRetainRendering() && Box->GetEffectMaterial() != nullptr);
	TestEqual(TEXT("palette category"), Box->GetPaletteCategory().ToString(), FString(TEXT("Retro UI")));
	return true;
}
#endif

/** 実際に描いて画素を比べる。描画なし（-NullRHI）では飛ばす。 */
RETRO_UI_TEST(FRetroUIRenderingTest, "Rendering")
bool FRetroUIRenderingTest::RunTest(const FString&)
{
	if (!FApp::CanEverRender() || GUsingNullRHI) { AddInfo(TEXT("Skipped: no rendering.")); return true; }
	UMaterialInterface* Material = Cast<UMaterialInterface>(URetroUIRetainerBox::GetMaterialPath().TryLoad());
	if (!TestNotNull(TEXT("effect material"), Material)) return false;
	const FVector2D Size(128, 64);
	// 半透明の面の上に、不透明な赤い帯を置いたUI。OutScaleは親のRender Opacity。
	auto Draw = [&](TFunctionRef<UWidget*(UWidget*)> Wrap, float Opacity)
	{
		TStrongObjectPtr<UBorder> Panel(NewObject<UBorder>()), Bar(NewObject<UBorder>());
		Panel->SetBrushColor(FLinearColor(.2f, .4f, .6f, .5f));
		Panel->SetPadding(FMargin(16));
		Bar->SetBrushColor(FLinearColor(.8f, .1f, .05f, 1));
		Panel->SetContent(Bar.Get());
		TStrongObjectPtr<USizeBox> Root(NewObject<USizeBox>());
		Root->AddChild(Wrap(Panel.Get()));
		Root->SetRenderOpacity(Opacity);
		TSharedRef<SWidget> Slate = Root->TakeWidget();
		TStrongObjectPtr<UTextureRenderTarget2D> Target(FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, true));
		Target->ClearColor = FLinearColor(.1f, .1f, .1f, 1);
		Target->UpdateResourceImmediate(true);
		FWidgetRenderer Renderer(true, true); // 画面と同じくガンマ補正あり。なしで描くと、元のUIの側だけがリニアのまま書かれる
		TArray<FColor> Pixels;
		for (int32 i = 0; i < 4; ++i)
		{
			Renderer.DrawWidget(Target.Get(), Slate, Size, .016f);
			FlushRenderingCommands();
#if WITH_EDITOR
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
		}
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
		return Pixels;
	};
	auto Plain = [](UWidget* W) { USizeBox* B = NewObject<USizeBox>(); B->AddChild(W); return static_cast<UWidget*>(B); };
	auto Retro = [](ERetroUIPreset Preset)
	{
		return [Preset](UWidget* W) { URetroUIRetainerBox* B = NewObject<URetroUIRetainerBox>(); B->SetPreset(Preset); B->AddChild(W); return static_cast<UWidget*>(B); };
	};
	auto MaxDiff = [](const TArray<FColor>& A, const TArray<FColor>& B)
	{
		int32 D = A.Num() == B.Num() ? 0 : 255;
		for (int32 i = 0; i < FMath::Min(A.Num(), B.Num()); ++i) D = FMath::Max(D, FMath::Max3(FMath::Abs(A[i].R - B[i].R), FMath::Abs(A[i].G - B[i].G), FMath::Abs(A[i].B - B[i].B)));
		return D;
	};
	const TArray<FColor> Original = Draw(Plain, 1.f);
	TestTrue(TEXT("the test UI is drawn"), Original.Num() == 128 * 64 && Original[32 * 128 + 64].R > Original[32 * 128 + 64].G + 60);
	TestEqual(TEXT("Off is the original, pixel by pixel"), MaxDiff(Original, Draw(Retro(ERetroUIPreset::Off), 1.f)), 0);
	// 効果の無い値のCustomは、オフスクリーンを通っても元の色・半透明・フェードのままになる（8bitの丸めの差は許す）。
	const TArray<FColor> Faded = Draw(Plain, .5f);
	TestTrue(TEXT("the test UI fades"), MaxDiff(Original, Faded) > 20);
	const int32 Neutral = MaxDiff(Original, Draw(Retro(ERetroUIPreset::Custom), 1.f)), Fade = MaxDiff(Faded, Draw(Retro(ERetroUIPreset::Custom), .5f));
	AddInfo(FString::Printf(TEXT("neutral difference %d, faded %d"), Neutral, Fade));
	TestTrue(TEXT("neutral effect keeps the picture"), Neutral <= 3);
	TestTrue(TEXT("neutral effect keeps a fade"), Fade <= 4);
	TArray<TArray<FColor>> All;
	for (const ERetroUIPreset Preset : Looks)
	{
		All.Add(Draw(Retro(Preset), 1.f));
		for (int32 i = -1; i < All.Num() - 1; ++i) TestTrue(FString::Printf(TEXT("preset %d has its own look"), int32(Preset)), MaxDiff(All.Last(), i < 0 ? Original : All[i]) > 12);
	}
	const FColor Green = All[0][33 * 128 + 64], Amber = All[1][33 * 128 + 64];
	TestTrue(TEXT("Green Terminal is green"), Green.G > Green.R && Green.G > Green.B);
	TestTrue(TEXT("Amber Terminal is amber"), Amber.R > Amber.G && Amber.G > Amber.B);
	return true;
}

#undef RETRO_UI_TEST
#endif
