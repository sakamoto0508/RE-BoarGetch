#include "UI/CRT/BoarCRTScreen.h"

#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CoreMisc.h"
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
	const FName BaseSplitRatio(TEXT("BaseSplitRatio"));
	const FName GlitchLineHeight(TEXT("GlitchLineHeight"));
	const FName Seed(TEXT("Seed"));
	const FName WidgetSize(TEXT("WidgetSize"));

	/** 乱れの模様を切り替える間隔（秒）。毎フレーム変えると砂嵐に見えるため、映像信号らしい粗さに抑える。 */
	constexpr float SeedInterval = 1.f / 24.f;

	/** 通常時の横ずれで模様を切り替える間隔（秒）。Overlayの横ノイズと同じ間隔にする。 */
	constexpr float NormalSeedInterval = 1.f / 12.f;

	/** 通常時の横ずれを消すまでの時間（秒）。Overlayの横ノイズの消え方に合わせる。 */
	constexpr float NormalFadeOut = 0.06f;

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

/**
 * 通常時の横ノイズの時刻を数える、全Screen共通の時計。
 * OverlayのMaterialは同じ式で横ノイズを自分で出すので、ここでは「始まった瞬間」だけを見つけて各Screenの横ずれを始める。
 */
struct FBoarCRTNormalNoiseClock
{
	static FBoarCRTNormalNoiseClock& Get()
	{
		static FBoarCRTNormalNoiseClock Clock;
		return Clock;
	}

	void Add(UBoarCRTScreen* Screen)
	{
		Screens.AddUnique(Screen);
		if (!TickerHandle.IsValid())
		{
			LastEvent = INDEX_NONE;
			TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FBoarCRTNormalNoiseClock::Tick));
		}
	}

	void Remove(UBoarCRTScreen* Screen)
	{
		Screens.RemoveAll([Screen](const TWeakObjectPtr<UBoarCRTScreen>& Entry) { return !Entry.IsValid() || Entry.HasSameIndexAndSerialNumber(Screen); });
		if (Screens.IsEmpty() && TickerHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
			TickerHandle.Reset();
		}
	}

private:
	bool Tick(float)
	{
		const EBoarCRTLevel Level = UBoarCRTSettings::GetEffectiveLevel();
		const UMaterialInterface* Overlay = GetDefault<UBoarCRTSettings>()->GetSignalScale(Level) > 0.f ? UBoarCRTSettings::LoadOverlayMaterial(Level) : nullptr;
		float Interval = 0.f;
		float MaxDuration = 0.f;
		// 間隔と長さはOverlayのMaterial Instanceだけに置き、見えている横ノイズと別の値にならないようにする。
		if (!Overlay || !Overlay->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LineNoiseInterval")), Interval)
			|| !Overlay->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LineNoiseDuration")), MaxDuration) || MaxDuration <= 0.f)
			return true;

		// ここから先はCRTOverlay.hlslの横ノイズと同じ式。UI MaterialのTimeも同じアプリ時間で進む（Pause中も止まらない）。
		Interval = FMath::Max(Interval, MaxDuration + 0.05f);
		const double Time = FApp::GetCurrentTime() - GStartTime;
		const int64 Event = FMath::FloorToInt64(Time / Interval);
		const FVector2f Random = EventRandom(static_cast<uint32>(Event));
		const double Age = Time - Event * static_cast<double>(Interval) - Random.X * 0.5 * (Interval - MaxDuration);
		const float Duration = MaxDuration * FMath::Lerp(0.6f, 1.f, Random.Y);
		if (Age < 0.0 || Event == LastEvent)
			return true;

		LastEvent = Event;
		// 表示した時点で終わりかけのノイズには、一瞬だけのずれを付けない。
		const float Remaining = Duration - static_cast<float>(Age);
		if (Remaining < BoarCRTScreenParams::NormalFadeOut)
			return true;

		for (const TWeakObjectPtr<UBoarCRTScreen>& Screen : Screens)
		{
			if (Screen.IsValid())
				Screen->PlayNormalNoise(Remaining);
		}

		return true;
	}

	/** CRTOverlay.hlslのFCRTRandom::Get(Event, 17, 3)のxy。整数演算なのでGPUと同じ値になる。 */
	static FVector2f EventRandom(uint32 Event)
	{
		uint32 X = Event * 1664525u + 1013904223u;
		uint32 Y = 17u * 1664525u + 1013904223u;
		uint32 Z = 3u * 1664525u + 1013904223u;
		X += Y * Z; Y += Z * X; Z += X * Y;
		X ^= X >> 16; Y ^= Y >> 16; Z ^= Z >> 16;
		X += Y * Z; Y += Z * X;
		return FVector2f((X >> 8) / 16777216.f, (Y >> 8) / 16777216.f);
	}

	/** 通常時の横ずれを使う、表示中のScreen。 */
	TArray<TWeakObjectPtr<UBoarCRTScreen>> Screens;

	/** 共通Tickerのハンドル。Screensが空の間は登録しない。 */
	FTSTicker::FDelegateHandle TickerHandle;

	/** 最後に始めた横ノイズの番号。同じノイズで二度始めない。 */
	int64 LastEvent = INDEX_NONE;
};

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

	if (!SignalTickerHandle.IsValid())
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
	if (NormalDistortionScale > 0.f && !IsDesignTime())
	{
		FBoarCRTNormalNoiseClock::Get().Add(this);
	}

	if (bPlaySignalOnShow && !IsDesignTime())
	{
		PlaySignalWhenVisible(ShowSignal, ShowSignalDelay);
	}

	return Widget;
}

void UBoarCRTScreen::PlaySignalWhenVisible(EBoarCRTSignal Signal, float Delay, float StrengthScale)
{
	CancelPendingSignal();
	PendingSignal = Signal;
	PendingDelay = FMath::Max(Delay, 0.f);
	PendingStrength = StrengthScale;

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
		PlaySignal(PendingSignal, PendingStrength);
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
	ActivePreset.HoldDuration *= DurationScale;
	bNormalNoiseActive = false;
	ActiveSignal = Signal;
	ActiveScale = LevelScale;
	StartActivePreset();

	if (ActivePreset.NoiseBoost <= 0.f && ActivePreset.GlowIntensity <= 0.f)
		return;

	// Overlayにはノイズ強調、Screenの信号に合わせる発光にはPresetの発光量を送る。
	UWidgetTree::ForWidgetAndChildren(this, [this](UWidget* Child)
	{
		UBoarCRTImage* Image = Cast<UBoarCRTImage>(Child);
		if (!Image)
			return;

		if (Image->bUseLevelOverlayMaterial)
		{
			Image->PlayPulse(ActivePreset.NoiseBoost * ActiveScale, ActivePreset.Duration, ActivePreset.HoldDuration);
		}
		else if (Image->bPulseWithScreenSignal)
		{
			Image->PlayPulse(ActivePreset.GlowIntensity * ActiveScale, ActivePreset.Duration);
		}
	});
}

void UBoarCRTScreen::PlayNormalNoise(float Duration)
{
	// 表示開始・警告の演出を優先し、重ねない。
	if (SignalTickerHandle.IsValid() || PendingTickerHandle.IsValid() || TransitionEventHandle.IsValid() || !IsVisible())
		return;

	const UBoarCRTSettings* Settings = GetDefault<UBoarCRTSettings>();
	ActivePreset = Settings->NormalNoise;
	ActivePreset.Duration = Duration;
	ActiveScale = Settings->GetSignalScale(UBoarCRTSettings::GetEffectiveLevel());
	bNormalNoiseActive = true;
	StartActivePreset();
}

void UBoarCRTScreen::StartActivePreset()
{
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

	ActiveOverlays.Reset();
	UWidgetTree::ForWidgetAndChildren(this, [this](UWidget* Child)
	{
		UBoarCRTImage* Image = Cast<UBoarCRTImage>(Child);
		if (Image && Image->bUseLevelOverlayMaterial)
		{
			ActiveOverlays.Add(Image);
		}
	});

	SetEffectScalar(BoarCRTScreenParams::BaseSplitRatio, ActivePreset.BaseSplitRatio);
	SetEffectScalar(BoarCRTScreenParams::GlitchLineHeight, ActivePreset.GlitchLineHeight);
	TickSignal(0.f);
	if (!SignalTickerHandle.IsValid())
	{
		// 実時間のCore Tickerで進め、Pause中のUIでも同じ長さで終わるようにする。再生中だけ登録する。
		SignalTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime) { return TickSignal(DeltaTime); }));
	}
}

void UBoarCRTScreen::UpdateRetainAnchor()
{
	const FGeometry& Geometry = GetPaintSpaceGeometry();
	const bool bAnchored = IsRetainRendering() && Geometry.GetLocalSize().Y > 0.0;
	// Render Targetの左上が画面のどのpxに当たるか。走査線は整数pxで描くので、丸めて渡す。
	const FVector2D Origin = bAnchored ? FVector2D(Geometry.GetAccumulatedRenderTransform().GetTranslation()) : FVector2D::ZeroVector;
	for (const TWeakObjectPtr<UBoarCRTImage>& Overlay : ActiveOverlays)
	{
		if (Overlay.IsValid())
		{
			Overlay->SetRetainAnchor(FVector2D(FMath::RoundToDouble(Origin.X), FMath::RoundToDouble(Origin.Y)), bAnchored ? Geometry.Scale : 0.f);
		}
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
	// 通常時の横ずれは短く一定に出し、横ノイズと一緒に消す。
	const float Settle = FMath::Clamp((Elapsed - ActivePreset.HoldDuration) / FMath::Max(Duration - ActivePreset.HoldDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const float Envelope = bNormalNoiseActive
			? FMath::Min((Duration - Elapsed) / BoarCRTScreenParams::NormalFadeOut, 1.f)
			: FMath::Pow(1.f - Settle, BoarCRTScreenParams::SettleExponent);
	const float Distortion = Envelope * ActiveScale * (bNormalNoiseActive ? NormalDistortionScale : DistortionScale);

	if (Elapsed - LastSeedTime >= (bNormalNoiseActive ? BoarCRTScreenParams::NormalSeedInterval : BoarCRTScreenParams::SeedInterval))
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

	UpdateRetainAnchor();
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
	bNormalNoiseActive = false;

	// 通常描画へ戻し、演出の無い時間はRender Targetの更新コストを掛けない。
	SetRetainRendering(false);
	UpdateRetainAnchor();
	ActiveOverlays.Reset();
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
	FBoarCRTNormalNoiseClock::Get().Remove(this);
	CancelPendingSignal();
	StopSignal();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UBoarCRTScreen::BeginDestroy()
{
	FBoarCRTNormalNoiseClock::Get().Remove(this);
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
