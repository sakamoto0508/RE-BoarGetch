#include "UI/CRT/BoarCRTScreen.h"

#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/CRT/BoarCRTImage.h"
#include "UObject/UObjectIterator.h"
#include "ACFTransitionSubsystem.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"

#define LOCTEXT_NAMESPACE "BoarCRTScreen"

namespace BoarCRTScreenParams
{
	const FName RGBSplitIntensity(TEXT("RGBSplitIntensity"));
	const FName GlitchIntensity(TEXT("GlitchIntensity"));
	const FName GlitchAmount(TEXT("GlitchAmount"));
	const FName NoiseIntensity(TEXT("NoiseIntensity"));
	const FName FlickerIntensity(TEXT("FlickerIntensity"));
	const FName Seed(TEXT("Seed"));
	const FName WidgetSize(TEXT("WidgetSize"));

	/** 乱れの模様を切り替える間隔（秒）。毎フレーム変えると砂嵐に見えるため、映像信号らしい粗さに抑える。 */
	constexpr float SeedInterval = 1.f / 24.f;

	/** 減衰カーブの指数。大きいほど早く安定する。 */
	constexpr float SettleExponent = 1.5f;
}

namespace
{
	FAutoConsoleCommand CmdBoarUICRTSignal(
		TEXT("Boar.UI.CRT.Signal"),
		TEXT("表示中のCRT Screenへ信号演出を送ります。引数: Focus | Transition | Warning"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Name = Args.Num() > 0 ? Args[0] : TEXT("Transition");
			EBoarCRTSignal Signal = EBoarCRTSignal::Transition;
			if (Name.Equals(TEXT("Focus"), ESearchCase::IgnoreCase))
			{
				Signal = EBoarCRTSignal::Focus;
			}
			else if (Name.Equals(TEXT("Warning"), ESearchCase::IgnoreCase))
			{
				Signal = EBoarCRTSignal::Warning;
			}

			UBoarCRTScreen::PlaySignalOnAllScreens(Signal);
		}));
}

UBoarCRTScreen::UBoarCRTScreen()
{
	// 通常時はRender Targetを使わず、子を直接描く。演出中だけPlaySignalでRetainする。
	SetRetainRendering(false);
	SetTextureParameter(TEXT("Texture"));
	// 表示専用の枠なので自身はHit Testを受けず、子の入力判定もそのまま通す。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UBoarCRTScreen::SynchronizeProperties()
{
	Super::SynchronizeProperties();

	if (!IsSignalActive())
	{
		// WBPでRetainをONにして保存されても、通常時は直接描画に戻す。
		SetRetainRendering(false);
	}

	if (!IsDesignTime())
	{
		UBoarCRTFeedbackLibrary::WarnUnknownTags(this, FeedbackTags);
	}
}

TSharedRef<SWidget> UBoarCRTScreen::RebuildWidget()
{
	TSharedRef<SWidget> Widget = Super::RebuildWidget();

	// 表示のたびにSlate Widgetが作られるので、ここを「表示開始」とする。DesignerのPreviewでは再生しない。
	if (bPlaySignalOnShow && !IsDesignTime())
	{
		PlaySignalWhenVisible(ShowSignal, ShowSignalDelay);
	}

	return Widget;
}

void UBoarCRTScreen::PlaySignalWhenVisible(EBoarCRTSignal Signal, float Delay)
{
	CancelPendingSignal();
	PendingSignal = Signal;
	PendingDelay = FMath::Max(Delay, 0.f);

	// Level遷移の演出（ACFのOverlay）は全UIより前面に描かれるため、覆われている間に再生しても見えない。
	UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this);
	if (Transitions && Transitions->IsTransitionActive())
	{
		TransitionEventHandle = Transitions->OnTransitionEventNative.AddUObject(this, &UBoarCRTScreen::HandleTransitionEvent);
		return;
	}

	StartPendingCountdown();
}

void UBoarCRTScreen::HandleTransitionEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event)
{
	if (ACFTransition::IsTerminal(Event))
	{
		// イベント配信中に購読を外すと配信側の反復を乱す可能性があるため、解除はTickerの中で行う。
		StartPendingCountdown();
	}
}

void UBoarCRTScreen::StartPendingCountdown()
{
	PendingElapsed = 0.f;
	if (PendingTickerHandle.IsValid())
		return;

	// 実時間のCore Tickerを使い、PauseやTime Dilationで待ち時間が伸びないようにする。
	PendingTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime)
	{
		if (TransitionEventHandle.IsValid())
		{
			if (UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this))
			{
				Transitions->OnTransitionEventNative.Remove(TransitionEventHandle);
			}

			TransitionEventHandle.Reset();
		}

		PendingElapsed += DeltaTime;
		if (PendingElapsed < PendingDelay)
			return true;

		PendingTickerHandle.Reset();
		PlaySignal(PendingSignal);
		return false;
	}));
}

void UBoarCRTScreen::CancelPendingSignal()
{
	if (TransitionEventHandle.IsValid())
	{
		if (UACFTransitionSubsystem* Transitions = UACFTransitionSubsystem::Get(this))
		{
			Transitions->OnTransitionEventNative.Remove(TransitionEventHandle);
		}

		TransitionEventHandle.Reset();
	}

	if (PendingTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PendingTickerHandle);
		PendingTickerHandle.Reset();
	}
}

void UBoarCRTScreen::PlaySignal(EBoarCRTSignal Signal, float StrengthScale)
{
	const UBoarCRTSettings* Settings = GetDefault<UBoarCRTSettings>();
	const float LevelScale = Settings->GetSignalScale(UBoarCRTSettings::GetEffectiveLevel()) * FMath::Max(StrengthScale, 0.f);
	if (LevelScale <= 0.f)
		return;

	// 連続操作で演出を積み重ねない。直前の演出と同等以下なら、最短間隔までは無視する。
	if (IsSignalActive() && Elapsed < Settings->MinSignalInterval && Signal <= ActiveSignal)
		return;

	ActivePreset = Settings->GetSignalPreset(Signal);
	// 画面ごとの長さの調整（頻繁に開く画面は短く）を適用する。
	ActivePreset.Duration *= DurationScale;
	ActiveSignal = Signal;
	ActiveScale = LevelScale;
	Elapsed = 0.f;
	LastSeedTime = -1.f;

	const bool bNeedsDistortion = ActivePreset.bUseRetainer &&
		(ActivePreset.RGBSplitIntensity > 0.f || ActivePreset.GlitchIntensity > 0.f || ActivePreset.FlickerIntensity > 0.f);
	if (bNeedsDistortion && !GetEffectMaterialInterface())
	{
		SetEffectMaterial(UBoarCRTSettings::LoadSignalEffectMaterial());
	}

	// Effect Materialが無い環境では、Render Targetだけ確保して素通しになるのを避ける。
	SetRetainRendering(bNeedsDistortion && GetEffectMaterialInterface() != nullptr);

	if ((ActivePreset.NoiseBoost > 0.f || ActivePreset.GlowIntensity > 0.f) && GetContent())
	{
		// Overlayにはノイズ強調、Screenの信号に合わせる発光にはPresetの発光量を送る。
		UWidgetTree::ForWidgetAndChildren(GetContent(), [this](UWidget* Child)
		{
			UBoarCRTImage* Image = Cast<UBoarCRTImage>(Child);
			if (!Image)
				return;

			if (Image->bUseLevelOverlayMaterial)
			{
				Image->PlayPulse(ActivePreset.NoiseBoost * ActiveScale, ActivePreset.Duration);
			}
			else if (Image->bPulseWithScreenSignal)
			{
				Image->PlayPulse(ActivePreset.GlowIntensity * ActiveScale, ActivePreset.Duration);
			}
		});
	}

	TickSignal(0.f);
	if (!SignalTickerHandle.IsValid())
	{
		// 実時間のCore Tickerで進め、Pause中のUIでも同じ長さで終わるようにする。再生中だけ登録する。
		SignalTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime) { return TickSignal(DeltaTime); }));
	}
}

bool UBoarCRTScreen::TickSignal(float DeltaTime)
{
	Elapsed += DeltaTime;
	const float Duration = FMath::Max(ActivePreset.Duration, KINDA_SMALL_NUMBER);
	const float Alpha = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);

	if (Alpha >= 1.f)
	{
		SignalTickerHandle.Reset();
		StopSignal();
		return false;
	}

	// 開始直後が最も乱れ、信号が安定するように減衰させる。
	const float Envelope = FMath::Pow(1.f - Alpha, BoarCRTScreenParams::SettleExponent);
	const float Distortion = Envelope * ActiveScale * DistortionScale;

	if (Elapsed - LastSeedTime >= BoarCRTScreenParams::SeedInterval)
	{
		LastSeedTime = Elapsed;
		SetEffectScalar(BoarCRTScreenParams::Seed, FMath::FRandRange(0.f, 100.f));
	}

	if (UMaterialInstanceDynamic* Effect = IsRetainRendering() ? GetEffectMaterial() : nullptr)
	{
		// px指定の値をUVへ換算するため、Slate単位（1080p基準）の大きさを渡す。
		const FVector2D Size = GetCachedGeometry().GetLocalSize();
		Effect->SetVectorParameterValue(BoarCRTScreenParams::WidgetSize, FLinearColor(FMath::Max(Size.X, 1.0), FMath::Max(Size.Y, 1.0), 0.f, 0.f));
	}

	SetEffectScalar(BoarCRTScreenParams::RGBSplitIntensity, ActivePreset.RGBSplitIntensity * Distortion);
	SetEffectScalar(BoarCRTScreenParams::GlitchIntensity, ActivePreset.GlitchIntensity * Distortion);
	SetEffectScalar(BoarCRTScreenParams::GlitchAmount, ActivePreset.GlitchAmount * Envelope);
	SetEffectScalar(BoarCRTScreenParams::NoiseIntensity, ActivePreset.NoiseBoost * Envelope * ActiveScale);
	SetEffectScalar(BoarCRTScreenParams::FlickerIntensity, ActivePreset.FlickerIntensity * Envelope * ActiveScale);
	return true;
}

void UBoarCRTScreen::StopSignal()
{
	if (SignalTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SignalTickerHandle);
		SignalTickerHandle.Reset();
	}

	SetEffectScalar(BoarCRTScreenParams::RGBSplitIntensity, 0.f);
	SetEffectScalar(BoarCRTScreenParams::GlitchIntensity, 0.f);
	SetEffectScalar(BoarCRTScreenParams::GlitchAmount, 0.f);
	SetEffectScalar(BoarCRTScreenParams::NoiseIntensity, 0.f);
	SetEffectScalar(BoarCRTScreenParams::FlickerIntensity, 0.f);
	Elapsed = 0.f;
	ActiveScale = 0.f;

	// 通常描画へ戻し、演出の無い時間はRender Targetの更新コストを掛けない。
	SetRetainRendering(false);
}

void UBoarCRTScreen::SetEffectScalar(FName ParameterName, float Value)
{
	if (!IsRetainRendering())
		return;

	if (UMaterialInstanceDynamic* Effect = GetEffectMaterial())
	{
		Effect->SetScalarParameterValue(ParameterName, Value);
	}
}

void UBoarCRTScreen::PlaySignalOnAllScreens(EBoarCRTSignal Signal)
{
	for (TObjectIterator<UBoarCRTScreen> It; It; ++It)
	{
		UBoarCRTScreen* Screen = *It;
		const UWorld* World = Screen ? Screen->GetWorld() : nullptr;
		// WBPのTemplateやDesignerのPreviewではなく、ゲーム中に表示されているものだけへ送る。
		if (!Screen || Screen->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || !Screen->GetCachedWidget()
			|| !World || !World->IsGameWorld())
		{
			continue;
		}

		Screen->PlaySignal(Signal);
	}
}

void UBoarCRTScreen::ReleaseSlateResources(bool bReleaseChildren)
{
	// 画面を閉じた・作り直したときに、Retain状態や待機中の演出を次の表示へ残さない。
	CancelPendingSignal();
	StopSignal();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UBoarCRTScreen::BeginDestroy()
{
	CancelPendingSignal();

	if (SignalTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SignalTickerHandle);
		SignalTickerHandle.Reset();
	}

	Super::BeginDestroy();
}

#if WITH_EDITOR
const FText UBoarCRTScreen::GetPaletteCategory()
{
	return LOCTEXT("PaletteCategory", "REBoarGetch");
}
#endif

#undef LOCTEXT_NAMESPACE
