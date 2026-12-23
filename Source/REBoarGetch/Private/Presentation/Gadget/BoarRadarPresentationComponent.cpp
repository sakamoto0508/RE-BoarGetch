#include "Presentation/Gadget/BoarRadarPresentationComponent.h"
#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Gadget/BoarRadarGadget.h"
#include "Gadget/GadgetComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/BoarPlayerCharacter.h"
#include "Presentation/Gadget/BoarRadarPresentationData.h"
#include "UI/Gameplay/BoarRadarWaveformWidget.h"

UBoarRadarPresentationComponent::UBoarRadarPresentationComponent()
{
	// 使用中だけTickする。キャラクターの移動・アニメーションの後に頭上の基準点を決める。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	WaveformWidgetClass = UBoarRadarWaveformWidget::StaticClass();
}

const UBoarRadarPresentationData& UBoarRadarPresentationComponent::GetData() const
{
	return PresentationData ? *PresentationData : *GetDefault<UBoarRadarPresentationData>();
}

//-------------------------------------------------
// 購読
//-------------------------------------------------

void UBoarRadarPresentationComponent::BindCharacter(ABoarPlayerCharacter* PlayerCharacter)
{
	UGadgetComponent* Gadgets = PlayerCharacter ? PlayerCharacter->GetGadgetComponent() : nullptr;
	ObservedCharacter = PlayerCharacter;
	if (ObservedGadgets.Get() != Gadgets)
	{
		if (UGadgetComponent* Previous = ObservedGadgets.Get())
			Previous->OnCurrentGadgetChanged.Remove(CurrentGadgetChangedHandle);
		CurrentGadgetChangedHandle.Reset();
		ObservedGadgets = Gadgets;
		if (Gadgets)
			CurrentGadgetChangedHandle = Gadgets->OnCurrentGadgetChanged.AddUObject(this, &UBoarRadarPresentationComponent::HandleCurrentGadgetChanged);
	}

	HandleCurrentGadgetChanged(Gadgets ? Gadgets->GetCurrentGadget() : nullptr);
}

void UBoarRadarPresentationComponent::HandleCurrentGadgetChanged(AGadgetBase* NewGadget)
{
	BindRadar(Cast<ABoarRadarGadget>(NewGadget));
}

void UBoarRadarPresentationComponent::BindRadar(ABoarRadarGadget* Radar)
{
	if (BoundRadar.Get() == Radar)
		return;

	// 前のレーダーの演出を止め、購読を外す（破棄途中でも二重に止めない）。
	StopPresentation();
	if (ABoarRadarGadget* Previous = BoundRadar.Get())
	{
		Previous->OnRadarActiveChanged.RemoveDynamic(this, &UBoarRadarPresentationComponent::HandleRadarActiveChanged);
		Previous->OnRadarSignalChanged.RemoveDynamic(this, &UBoarRadarPresentationComponent::HandleRadarSignalChanged);
	}
	BoundRadar = Radar;
	ScreenMaterial.Reset();
	GlowMaterial.Reset();
	TerminalMaterialOwner.Reset();

	if (!Radar)
		return;

	Radar->OnRadarActiveChanged.AddUniqueDynamic(this, &UBoarRadarPresentationComponent::HandleRadarActiveChanged);
	Radar->OnRadarSignalChanged.AddUniqueDynamic(this, &UBoarRadarPresentationComponent::HandleRadarSignalChanged);

	// 装備しただけの状態は待機の弱い発光。使用中に付け替わった（通常は起きない）場合も現在の状態へ合わせる。
	EnsureTerminalMaterials();
	ApplyTerminalStandby();
	if (Radar->IsRadarActive())
	{
		HandleRadarSignalChanged(Radar->GetSignalStrength(), Radar->HasDetectedTarget());
		StartPresentation();
	}
}

void UBoarRadarPresentationComponent::Shutdown()
{
	BindRadar(nullptr);
	if (UGadgetComponent* Gadgets = ObservedGadgets.Get())
		Gadgets->OnCurrentGadgetChanged.Remove(CurrentGadgetChangedHandle);
	CurrentGadgetChangedHandle.Reset();
	ObservedGadgets.Reset();
	ObservedCharacter.Reset();

	if (WaveformWidget)
	{
		WaveformWidget->RemoveFromParent();
		WaveformWidget = nullptr;
	}
}

void UBoarRadarPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shutdown();
	Super::EndPlay(EndPlayReason);
}

//-------------------------------------------------
// 通知
//-------------------------------------------------

void UBoarRadarPresentationComponent::HandleRadarActiveChanged(bool bRadarActive)
{
	if (bRadarActive)
		StartPresentation();
	else
		StopPresentation();
}

void UBoarRadarPresentationComponent::HandleRadarSignalChanged(float SignalStrength, bool bInHasTarget)
{
	TargetStrength = FMath::Clamp(SignalStrength, 0.0f, 1.0f);
	bHasTarget = bInHasTarget;

	// 対象がいなくなったら次のフレームを待たず音を止める（Hold中ならHUDは無反応表示へ戻っていく）。
	if (!bHasTarget || TargetStrength <= 0.0f)
	{
		BeepScheduler.Reset();
		StopBeep();
	}
}

//-------------------------------------------------
// 開始・停止
//-------------------------------------------------

void UBoarRadarPresentationComponent::StartPresentation()
{
	if (bActive)
		return;

	bActive = true;
	DisplayStrength = 0.0f;
	Flash = 0.0f;
	BeepScheduler.Reset();
	if (ABoarRadarGadget* Radar = BoundRadar.Get())
	{
		TargetStrength = Radar->GetSignalStrength();
		bHasTarget = Radar->HasDetectedTarget();
	}

	EnsureTerminalMaterials();
	UpdateAnchor(0.0f, true);
	if (UBoarRadarWaveformWidget* Widget = EnsureWaveformWidget())
		Widget->SetVisibility(ESlateVisibility::HitTestInvisible);

	ApplyDisplayState();
	SetComponentTickEnabled(true);
	UE_LOG(LogREBoarGetch, Verbose, TEXT("[Radar] 反応演出を開始しました"));
}

void UBoarRadarPresentationComponent::StopPresentation()
{
	StopBeep();
	if (!bActive)
		return;

	bActive = false;
	SetComponentTickEnabled(false);
	BeepScheduler.Reset();
	TargetStrength = 0.0f;
	bHasTarget = false;
	DisplayStrength = 0.0f;
	Flash = 0.0f;

	if (WaveformWidget)
		WaveformWidget->SetVisibility(ESlateVisibility::Collapsed);
	ApplyTerminalStandby();
	UE_LOG(LogREBoarGetch, Verbose, TEXT("[Radar] 反応演出を停止しました"));
}

//-------------------------------------------------
// 毎フレーム
//-------------------------------------------------

void UBoarRadarPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 通知を受けずにレーダーが消えた（破棄の順序など）場合も演出を残さない。
	if (!bActive || !BoundRadar.IsValid() || !BoundRadar->IsRadarActive())
	{
		StopPresentation();
		return;
	}

	const UBoarRadarPresentationData& Data = GetData();
	DisplayStrength = FBoarRadarPresentationMath::SmoothSignal(DisplayStrength, bHasTarget ? TargetStrength : 0.0f, DeltaTime, Data.SignalInterpSpeed);
	WavePhase = FBoarRadarPresentationMath::AdvanceWavePhase(WavePhase, DeltaTime, DisplayStrength, Data.IdleWaveSpeed, Data.StrongWaveSpeed);
	Flash = Data.FlashDuration > 0.0f ? FMath::Max(Flash - DeltaTime / Data.FlashDuration, 0.0f) : 0.0f;

	// 発音の間隔は表示用の強度で決め、対象の有無は探知の値そのもので判断する（いなくなったら即無音）。
	if (BeepScheduler.Update(DeltaTime, DisplayStrength, bHasTarget && TargetStrength > 0.0f, Data.MinBeepInterval, Data.MaxBeepInterval))
		PlayBeep();

	UpdateAnchor(DeltaTime, false);
	ApplyDisplayState();
}

void UBoarRadarPresentationComponent::UpdateAnchor(float DeltaSeconds, bool bSnap)
{
	const ABoarRadarGadget* Radar = BoundRadar.Get();
	const ACharacter* Character = Radar ? Cast<ACharacter>(Radar->GetOwner()) : nullptr;
	if (!Character)
		Character = ObservedCharacter.Get();
	if (!Character)
		return;

	// 頭の骨ではなくCapsuleの上端を基準にし、首・頭のアニメーションの揺れを拾わない。
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Center = Capsule ? Capsule->GetComponentLocation() : Character->GetActorLocation();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const FVector Target = Center + FVector(0.0, 0.0, HalfHeight + GetData().HeadOffset);
	BodyLocation = Center;

	// 水平はそのまま追い、高さだけ補間する（カメラ旋回・移動で遅れず、着地などの急な上下だけをなじませる）。
	const float Speed = GetData().AnchorHeightInterpSpeed;
	const double Z = bSnap || Speed <= 0.0f ? Target.Z : FMath::FInterpTo(AnchorLocation.Z, Target.Z, DeltaSeconds, Speed);
	AnchorLocation = FVector(Target.X, Target.Y, Z);
}

void UBoarRadarPresentationComponent::ApplyDisplayState()
{
	if (WaveformWidget)
	{
		FBoarRadarWaveformState State;
		State.Strength = DisplayStrength;
		State.Flash = Flash;
		State.Phase = WavePhase;
		WaveformWidget->SetWaveformState(State);
		WaveformWidget->SetAnchorWorldLocation(AnchorLocation);
		WaveformWidget->SetBodyWorldLocation(BodyLocation);
	}
	ApplyTerminalActive();
}

//-------------------------------------------------
// HUD
//-------------------------------------------------

UBoarRadarWaveformWidget* UBoarRadarPresentationComponent::EnsureWaveformWidget()
{
	if (WaveformWidget)
		return WaveformWidget;

	// 画面を持つローカルのPlayerControllerにだけ作る。
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer() || !WaveformWidgetClass)
		return nullptr;

	WaveformWidget = CreateWidget<UBoarRadarWaveformWidget>(PC, WaveformWidgetClass);
	if (!WaveformWidget)
		return nullptr;

	WaveformWidget->SetPresentationData(PresentationData);
	WaveformWidget->AddToViewport(WaveformZOrder);
	WaveformWidget->SetVisibility(ESlateVisibility::Collapsed);
	return WaveformWidget;
}

bool UBoarRadarPresentationComponent::WasWaveformDrawn() const
{
	return WaveformWidget && WaveformWidget->IsVisible() && WaveformWidget->WasDrawnLastPaint();
}

FVector2D UBoarRadarPresentationComponent::GetWaveformPanelPosition() const
{
	return WaveformWidget ? WaveformWidget->GetLastPanelPosition() : FVector2D::ZeroVector;
}

//-------------------------------------------------
// ビープ
//-------------------------------------------------

void UBoarRadarPresentationComponent::PlayBeep()
{
	++BeepCount;
	// 発音と同時にHUD・端末を光らせる（音源が未設定でも光は同期させる）。
	Flash = 1.0f;

	const UBoarRadarPresentationData& Data = GetData();
	if (!Data.BeepSound)
	{
		if (!bReportedMissingBeepSound)
		{
			bReportedMissingBeepSound = true;
			UE_LOG(LogREBoarGetch, Warning, TEXT("[Radar] ビープ音源が未設定のため、発光だけを行います（%s）"), *GetNameSafe(PresentationData));
		}
		return;
	}

	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;
	if (!Audio)
		return;

	// 前の音が残っていれば止めてから鳴らし、同時に重ねない。
	StopBeep();
	BeepComponent = Audio->SpawnSoundEffect2D(this, Data.BeepSound, Data.BeepVolume, 1.0f);
}

void UBoarRadarPresentationComponent::StopBeep()
{
	UAudioComponent* Component = BeepComponent.Get();
	BeepComponent.Reset();
	if (!IsValid(Component) || !Component->IsPlaying())
		return;

	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (UBoarAudioManagerSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr)
		Audio->StopManagedSound(Component, 0.0f);
	else
		Component->Stop();
}

//-------------------------------------------------
// 端末
//-------------------------------------------------

void UBoarRadarPresentationComponent::EnsureTerminalMaterials()
{
	ABoarRadarGadget* Radar = BoundRadar.Get();
	if (!Radar || TerminalMaterialOwner.Get() == Radar)
		return;

	TerminalMaterialOwner = Radar;
	ScreenMaterial.Reset();
	GlowMaterial.Reset();

	const UBoarRadarPresentationData& Data = GetData();
	TInlineComponentArray<UMeshComponent*> Meshes(Radar);
	for (UMeshComponent* Mesh : Meshes)
	{
		if (!ScreenMaterial.IsValid())
		{
			const int32 Index = Mesh->GetMaterialIndex(Data.ScreenSlotName);
			if (Index != INDEX_NONE)
				ScreenMaterial = Mesh->CreateDynamicMaterialInstance(Index);
		}
		if (!GlowMaterial.IsValid())
		{
			const int32 Index = Mesh->GetMaterialIndex(Data.GlowSlotName);
			if (Index != INDEX_NONE)
				GlowMaterial = Mesh->CreateDynamicMaterialInstance(Index);
		}
	}

	if (!ScreenMaterial.IsValid() || !GlowMaterial.IsValid())
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Radar] 端末のMaterial Slot（%s / %s）が %s に見つかりません。端末の発光は行いません"),
			*Data.ScreenSlotName.ToString(), *Data.GlowSlotName.ToString(), *GetNameSafe(Radar));
}

void UBoarRadarPresentationComponent::ApplyTerminalActive()
{
	const UBoarRadarPresentationData& Data = GetData();
	const FLinearColor Color = Data.GetSignalColor(DisplayStrength);
	const float Pulse = Flash * Data.TerminalFlashPulse;

	if (UMaterialInstanceDynamic* Screen = ScreenMaterial.Get())
	{
		Screen->SetScalarParameterValue(Data.SignalStrengthParameter, DisplayStrength);
		Screen->SetScalarParameterValue(Data.PulseParameter, Pulse);
		Screen->SetScalarParameterValue(Data.WavePhaseParameter, WavePhase);
		Screen->SetVectorParameterValue(Data.EmissiveColorParameter, Color);
		Screen->SetScalarParameterValue(Data.EmissiveIntensityParameter, Data.ScreenActiveIntensity);
	}
	if (UMaterialInstanceDynamic* Glow = GlowMaterial.Get())
	{
		Glow->SetScalarParameterValue(Data.SignalStrengthParameter, DisplayStrength);
		Glow->SetScalarParameterValue(Data.PulseParameter, Pulse);
		Glow->SetVectorParameterValue(Data.EmissiveColorParameter, Color);
		Glow->SetScalarParameterValue(Data.EmissiveIntensityParameter, Data.GlowActiveIntensity);
	}
}

void UBoarRadarPresentationComponent::ApplyTerminalStandby()
{
	const UBoarRadarPresentationData& Data = GetData();
	for (UMaterialInstanceDynamic* Material : { ScreenMaterial.Get(), GlowMaterial.Get() })
	{
		if (!Material)
			continue;
		Material->SetScalarParameterValue(Data.SignalStrengthParameter, 0.0f);
		Material->SetScalarParameterValue(Data.PulseParameter, 0.0f);
		Material->SetVectorParameterValue(Data.EmissiveColorParameter, Data.NormalColor);
	}
	if (UMaterialInstanceDynamic* Screen = ScreenMaterial.Get())
		Screen->SetScalarParameterValue(Data.EmissiveIntensityParameter, Data.ScreenStandbyIntensity);
	if (UMaterialInstanceDynamic* Glow = GlowMaterial.Get())
		Glow->SetScalarParameterValue(Data.EmissiveIntensityParameter, Data.GlowStandbyIntensity);
}
