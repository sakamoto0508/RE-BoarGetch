#include "UI/RetroUIRetainerBox.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"
#include "Slate/SRetainerWidget.h"
#include "Styling/WidgetStyle.h"

#define LOCTEXT_NAMESPACE "RetroUI"

DEFINE_LOG_CATEGORY_STATIC(LogRetroUI, Log, All);

static const FName RetroUITexture(TEXT("Texture"));

/**
 * 標準のRetainerに、次の2つを足したもの。
 *  - DPI Scaleを効果のMaterialへ渡す。効果のpxを、設計上のpxとして扱うため。
 *  - 親から受け継いだ色と不透明度（フェードなど）を、中身を描くときに一度だけ掛ける。標準のRetainerは、できた絵を貼るときにも
 *    もう一度掛けるので、フェードすると元のUIより薄くなる。
 */
class SRetroUIRetainer : public SRetainerWidget
{
public:
	/** 効果のMaterial。効果が無いときはnull。寿命はURetroUIRetainerBoxとRetainerが持つ。 */
	TWeakObjectPtr<UMaterialInstanceDynamic> Effect;

	/** 使っていないRender Targetのメモリを返す。次に効果を使うときは、Retainerが必要な大きさに作り直す。 */
	void ReleaseRenderTarget() const
	{
		UTexture* Texture = nullptr;
		if (Effect.IsValid() && Effect->GetTextureParameterValue(RetroUITexture, Texture))
		{
			UTextureRenderTarget2D* Target = Cast<UTextureRenderTarget2D>(Texture);
			if (Target && Target->GameThread_GetRenderTargetResource() && Target->SizeX > 1) Target->ResizeTarget(1, 1);
		}
	}

protected:
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		UMaterialInstanceDynamic* MID = Effect.Get();
		const float Scale = AllottedGeometry.GetAccumulatedLayoutTransform().GetScale();
		if (MID && (Scale != LastScale || LastMID != Effect))
		{
			LastScale = Scale;
			LastMID = Effect;
			MID->SetScalarParameterValue(TEXT("DpiScale"), Scale);
		}
		// オフスクリーンに描かないとき（効果なし・大きすぎてRender Targetを作れないとき）は、普通に描く。
		const FVector2f PixelSize = FVector2f(AllottedGeometry.GetAbsoluteSize());
		if (!IsRenderingToTexture() || PixelSize.GetMax() > float(GetMax2DTextureDimension()))
		{
			return SRetainerWidget::OnPaint(Args, AllottedGeometry, CullingRect, Out, LayerId, Style, bParentEnabled);
		}
		if (Style.GetColorAndOpacityTint() != ContentStyle.GetColorAndOpacityTint())
		{
			const_cast<SRetroUIRetainer*>(this)->RequestRender(); // 描画済みの中身は、受け継いだ色が変わっても自分では描き直さない
		}
		ContentStyle = Style;
		FWidgetStyle Neutral;
		Neutral.SetForegroundColor(Style.GetForegroundColor());
		return SRetainerWidget::OnPaint(Args, AllottedGeometry, CullingRect, Out, LayerId, Neutral, bParentEnabled);
	}

	virtual int32 PaintSlowPath(const FSlateInvalidationContext& Context) override
	{
		FSlateInvalidationContext Content(*Context.WindowElementList, ContentStyle);
		Content.CullingRect = Context.CullingRect;
		Content.ViewOffset = Context.ViewOffset;
		Content.PaintArgs = Context.PaintArgs;
		Content.LayoutScaleMultiplier = Context.LayoutScaleMultiplier;
		Content.IncomingLayerId = Context.IncomingLayerId;
		Content.bParentEnabled = Context.bParentEnabled;
		Content.bAllowFastPathUpdate = Context.bAllowFastPathUpdate;
		return SRetainerWidget::PaintSlowPath(Content);
	}
private:
	/** 今Render Targetへ描いているか（Retainerは、そのときだけ自分をInvalidation Rootとして見せる）。 */
	bool IsRenderingToTexture() const { return Advanced_IsInvalidationRoot(); }

	mutable FWidgetStyle ContentStyle;
	mutable float LastScale = 0.f;
	mutable TWeakObjectPtr<UMaterialInstanceDynamic> LastMID;
};

URetroUIRetainerBox::URetroUIRetainerBox(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	// 標準のRetainer BoxはVisibleで、空いている所のクリックも受け止めてしまう。包んだだけで操作が変わらないようにする。
	SetVisibilityInternal(ESlateVisibility::SelfHitTestInvisible);
}

FSoftObjectPath URetroUIRetainerBox::GetMaterialPath() { return FSoftObjectPath(TEXT("/RetroRender/M_RetroUI.M_RetroUI")); }

bool URetroUIRetainerBox::IsEffectActive() const
{
	return bRetroEnabled && Preset != ERetroUIPreset::Off && EffectStrength > 0.f;
}

FRetroUIParameters URetroUIRetainerBox::GetParameters() const
{
	FRetroUIParameters P = Preset != ERetroUIPreset::Custom ? MakeRetroUIPreset(Preset) : CustomPresetAsset ? CustomPresetAsset->Parameters : Parameters;
	if (bOverrideTint) P.Tint = Tint;
	P.Sanitize();
	return P;
}

TSharedRef<SWidget> URetroUIRetainerBox::RebuildWidget()
{
	TSharedRef<SRetroUIRetainer> Widget = SNew(SRetroUIRetainer)
		.RenderOnInvalidation(IsRenderOnInvalidation())
		.RenderOnPhase(IsRenderOnPhase())
		.Phase(GetPhase())
		.PhaseCount(GetPhaseCount())
		.StatId(GetFName());
	MyRetainerWidget = Widget;
#if WITH_EDITOR
	Widget->SetIsDesignTime(IsDesignTime());
#endif
	const UPanelSlot* ContentSlot = GetChildrenCount() > 0 ? GetContentSlot() : nullptr;
	if (ContentSlot) Widget->SetContent(ContentSlot->Content ? ContentSlot->Content->TakeWidget() : SNullWidget::NullWidget);
	return Widget;
}

void URetroUIRetainerBox::SynchronizeProperties()
{
	SetRetainRendering(IsEffectActive());
	Super::SynchronizeProperties();
	ApplyEffect();
}

void URetroUIRetainerBox::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	EffectMID = nullptr;
}

void URetroUIRetainerBox::ApplyEffect()
{
	if (!MyRetainerWidget.IsValid()) return; // まだ表示されていない。表示するときにSynchronizePropertiesから呼ばれる。
	SRetroUIRetainer& Widget = static_cast<SRetroUIRetainer&>(*MyRetainerWidget);
	if (!IsEffectActive())
	{
		SetRetainRendering(false);
		Widget.ReleaseRenderTarget();
		return;
	}
	if (!EffectMID)
	{
		UMaterialInterface* Material = Cast<UMaterialInterface>(GetMaterialPath().TryLoad());
		if (!Material)
		{
			// 効果のMaterialが無い環境でも、UIそのものは表示し続ける。
			UE_LOG(LogRetroUI, Error, TEXT("%s: %s is missing. The original UI is shown."), *GetPathName(), *GetMaterialPath().ToString());
			SetRetainRendering(false);
			return;
		}
		EffectMID = UMaterialInstanceDynamic::Create(Material, this);
	}
	const FRetroUIParameters P = GetParameters();
	for (const FRetroUIParameterDescriptor& D : GetRetroUIParameterDescriptors()) EffectMID->SetScalarParameterValue(D.Name, P.*(D.Member));
	if (!bAllowCurvature) EffectMID->SetScalarParameterValue(TEXT("Curvature"), 0.f);
	EffectMID->SetScalarParameterValue(TEXT("EffectStrength"), EffectStrength);
	// UIはガンマ空間で描かれる。カラーピッカーで見えている色のまま使えるように、sRGBの値にして渡す。
	const FColor Encoded = P.Tint.ToFColorSRGB();
	EffectMID->SetVectorParameterValue(TEXT("TintColor"), FLinearColor(Encoded.R / 255.f, Encoded.G / 255.f, Encoded.B / 255.f));
	Widget.SetTextureParameter(RetroUITexture);
	if (Widget.Effect != EffectMID)
	{
		Widget.Effect = EffectMID;
		Widget.SetEffectMaterial(EffectMID);
	}
	else if (Widget.GetEffectMaterial() != EffectMID)
	{
		Widget.SetEffectMaterial(EffectMID); // SynchronizePropertiesで、基底クラスが空のEffect Materialを設定した後
	}
	SetRenderingPhase(0, FMath::Clamp(UpdateInterval, 1, 8));
	SetRetainRendering(true);
}

void URetroUIRetainerBox::SetPreset(ERetroUIPreset NewPreset)
{
	if (NewPreset > ERetroUIPreset::Custom) return;
	Preset = NewPreset;
	ApplyEffect();
}

void URetroUIRetainerBox::SetEffectStrength(float NewStrength)
{
	if (!FMath::IsFinite(NewStrength)) return;
	EffectStrength = FMath::Clamp(NewStrength, 0.f, 1.f);
	ApplyEffect();
}

void URetroUIRetainerBox::SetRetroEnabled(bool bEnable)
{
	bRetroEnabled = bEnable;
	ApplyEffect();
}

void URetroUIRetainerBox::SetCustomPresetAsset(URetroUIPresetData* Asset)
{
	CustomPresetAsset = Asset;
	SetPreset(ERetroUIPreset::Custom);
}

void URetroUIRetainerBox::SetParameters(const FRetroUIParameters& NewParameters)
{
	Parameters = NewParameters;
	Parameters.Sanitize();
	SetCustomPresetAsset(nullptr);
}

void URetroUIRetainerBox::SetTint(FLinearColor NewTint)
{
	bOverrideTint = true;
	Tint = NewTint;
	ApplyEffect();
}

void URetroUIRetainerBox::ClearTint()
{
	bOverrideTint = false;
	ApplyEffect();
}

void URetroUIRetainerBox::ResetRetroUI()
{
	// Designerで設定した値は、Widget Blueprintのクラスが持つWidget Treeの同じ名前のWidgetにある。
	const URetroUIRetainerBox* Authored = nullptr;
	const UUserWidget* Owner = GetTypedOuter<UUserWidget>();
	for (UClass* Class = Owner ? Owner->GetClass() : nullptr; Class && !Authored; Class = Class->GetSuperClass())
	{
		const UWidgetBlueprintGeneratedClass* Generated = Cast<UWidgetBlueprintGeneratedClass>(Class);
		const UWidgetTree* Template = Generated ? Generated->GetWidgetTreeArchetype() : nullptr;
		if (Template) Authored = Cast<URetroUIRetainerBox>(Template->FindWidget(GetFName()));
	}
	if (!Authored) Authored = GetDefault<URetroUIRetainerBox>();
	Preset = Authored->Preset;
	EffectStrength = Authored->EffectStrength;
	bRetroEnabled = Authored->bRetroEnabled;
	bOverrideTint = Authored->bOverrideTint;
	Tint = Authored->Tint;
	CustomPresetAsset = Authored->CustomPresetAsset;
	Parameters = Authored->Parameters;
	ApplyEffect();
}

#if WITH_EDITOR
const FText URetroUIRetainerBox::GetPaletteCategory() { return LOCTEXT("Palette", "Retro UI"); }

bool URetroUIRetainerBox::CanEditChange(const FProperty* Property) const
{
	// 基底クラスの項目は、このWidgetが管理する。
	return Super::CanEditChange(Property) && !(Property && Property->GetOwnerClass() == URetainerBox::StaticClass());
}

void URetroUIRetainerBox::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	// Customへ切り替えたとき、直前に見ていたプリセットから調整を始められるようにする。自分で調整した値は上書きしない。
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(URetroUIRetainerBox, Preset) && Preset != ERetroUIPreset::Custom && Preset != ERetroUIPreset::Off)
	{
		bool bUntouched = false;
		for (int32 i = 0; i <= int32(ERetroUIPreset::Custom); ++i)
		{
			const FRetroUIParameters Standard = MakeRetroUIPreset(ERetroUIPreset(i));
			bUntouched |= FRetroUIParameters::StaticStruct()->CompareScriptStruct(&Parameters, &Standard, PPF_None);
		}
		if (bUntouched) Parameters = MakeRetroUIPreset(Preset);
	}
	Super::PostEditChangeProperty(Event);
}
#endif

#undef LOCTEXT_NAMESPACE
