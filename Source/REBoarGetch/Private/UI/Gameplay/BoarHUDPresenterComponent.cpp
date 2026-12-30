#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "REBoarGetch.h"

#include "Gadget/GadgetComponent.h"
#include "Component/HealthComponent.h"
#include "Components/SceneComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Stage/StageConfig.h"
#include "UI/Gameplay/BoarHUDWidget.h"
#include "UI/Common/BoarUILayers.h"

ESlateVisibility UBoarHUDPresenterComponent::GetHUDVisibility(bool bHidden)
{
	return bHidden ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
}

void UBoarHUDPresenterComponent::CreateHUD(TSubclassOf<UBoarHUDWidget> WidgetClass, ABoarPlayerCharacter* PlayerCharacter)
{
	APlayerController* Owner = Cast<APlayerController>(GetOwner());
	if (!Owner || HUDWidget || WidgetClass == nullptr)
		return;

	// Owning PlayerをControllerにすることで、Widgetが正しいLocalPlayer/Inputを参照できるようにする。
	HUDWidget = CreateWidget<UBoarHUDWidget>(Owner, WidgetClass);
	if (HUDWidget == nullptr)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[HUD] PlayerのHUD Widgetを生成できませんでした"));
		return;
	}

	// 通常HUDはResultより低いZOrderに置き、SelfHitTestInvisibleでゲーム入力を遮らない。
	HUDWidget->AddToViewport(BoarUILayer::HUD);
	HUDWidget->SetVisibility(GetHUDVisibility(false));

	// 捕獲数の正本はStageのGameMode。無い施設（ガジェット試用など）では捕獲数の表示ごと隠す。
	ABoarGameMode* StageGameMode = GetStageGameMode();
	HUDWidget->SetCaptureCountAvailable(StageGameMode != nullptr);
	BindGameMode(StageGameMode);
	// WBPに置いた目的の文はLobby用なので、研究所・図鑑では案内が無いときに出さない。
	const auto* BoarOwner = Cast<ABoarPlayerController>(Owner);
	HUDWidget->SetDefaultObjectiveAllowed(!BoarOwner || BoarOwner->IsInLobbyLevel());
	if (!ObjectiveTitle.IsEmpty())
		HUDWidget->SetObjective(ObjectiveTitle, ObjectiveHint);
	HUDWidget->SetDestinationMarker(DestinationAnchor.Get(), DestinationLabel);

	// HUDがOnPossessより後に生成された場合にも対応できるよう、現在のPawnへここでも接続する。
	BindCharacter(PlayerCharacter);
}

void UBoarHUDPresenterComponent::SetHUDHidden(bool bHidden)
{
	if (HUDWidget)
		HUDWidget->SetVisibility(GetHUDVisibility(bHidden));
}

void UBoarHUDPresenterComponent::SetObjective(const FText& Title, const FText& Hint)
{
	ObjectiveTitle = Title;
	ObjectiveHint = Hint;
	if (HUDWidget)
		HUDWidget->SetObjective(Title, Hint);
}

void UBoarHUDPresenterComponent::SetDestinationMarker(USceneComponent* Anchor, const FText& Label)
{
	DestinationAnchor = Anchor;
	DestinationLabel = Label;
	if (HUDWidget)
		HUDWidget->SetDestinationMarker(Anchor, Label);
}

void UBoarHUDPresenterComponent::SetHUDOpacity(float Opacity)
{
	if (HUDWidget)
		HUDWidget->SetRenderOpacity(FMath::Clamp(Opacity, 0.f, 1.f));
}

void UBoarHUDPresenterComponent::BindCharacter(ABoarPlayerCharacter* PlayerCharacter)
{
	// CharacterがBoarPlayerCharacterでない場合はnullptrとなり、既存購読だけを解除する。
	BindHealth(PlayerCharacter ? PlayerCharacter->GetHealthComponent() : nullptr);
	BindStamina(PlayerCharacter);
	BindGadgets(PlayerCharacter ? PlayerCharacter->GetGadgetComponent() : nullptr);
}

void UBoarHUDPresenterComponent::BindHealth(UHealthComponent* HealthComponent)
{
	if (ObservedHealth.Get() != HealthComponent)
	{
		if (UHealthComponent* Previous = ObservedHealth.Get())
		{
			// 非PossessのCharacterからHP変更を受け取らないよう購読解除する（破棄済みなら購読も消えている）。
			Previous->OnHealthChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleHealthChanged);
		}

		ObservedHealth = HealthComponent;
		if (HealthComponent)
		{
			HealthComponent->OnHealthChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleHealthChanged);
		}
	}

	// 変更イベントは次にHPが変わるまで来ないため、現在値をすぐHUDへ反映する（同じComponentでもHUDが作り直された可能性がある）。
	if (const UHealthComponent* Current = ObservedHealth.Get())
	{
		HandleHealthChanged(Current->GetCurrentHealth(), Current->GetMaxHealth());
	}
}

void UBoarHUDPresenterComponent::BindStamina(ABoarPlayerCharacter* PlayerCharacter)
{
	if (ObservedStaminaCharacter.Get() != PlayerCharacter)
	{
		// 非PossessのCharacterからスタミナ変更を受け取らないよう購読解除する。
		if (ABoarPlayerCharacter* Previous = ObservedStaminaCharacter.Get())
		{
			Previous->OnStaminaChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleStaminaChanged);
		}

		ObservedStaminaCharacter = PlayerCharacter;
		if (PlayerCharacter)
		{
			// AddUniqueDynamicでOnPossess/HUD生成の二経路から呼ばれても重複登録しない。
			PlayerCharacter->OnStaminaChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleStaminaChanged);
		}
	}

	// HUDの作り直しやRetry直後でも古い表示を残さないよう、現在値を即時反映する。
	if (const ABoarPlayerCharacter* Current = ObservedStaminaCharacter.Get())
	{
		HandleStaminaChanged(Current->GetCurrentStamina(), Current->GetMaxStamina(), Current->IsDashLockedByExhaustion());
	}
}

void UBoarHUDPresenterComponent::BindGadgets(UGadgetComponent* GadgetComponent)
{
	if (ObservedGadgets.Get() != GadgetComponent)
	{
		// Pawn切替前のComponentから通知が来ないよう、先に古いDelegateを外す。
		if (UGadgetComponent* Previous = ObservedGadgets.Get())
		{
			Previous->OnGadgetLoadoutChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged);
		}

		ObservedGadgets = GadgetComponent;
		if (GadgetComponent)
		{
			// AddUniqueDynamicでOnPossess/HUD生成の二経路から呼ばれても重複登録しない。
			GadgetComponent->OnGadgetLoadoutChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged);
		}
	}

	// Component切替直後のスロット内容と選択Indexを、次の変更を待たずHUDへ反映する。
	HandleGadgetLoadoutChanged();
}

void UBoarHUDPresenterComponent::Shutdown()
{
	SetDestinationMarker(nullptr, FText::GetEmpty());
	BindGameMode(nullptr);
	BindCharacter(nullptr);
}

void UBoarHUDPresenterComponent::BindGameMode(ABoarGameMode* GameMode)
{
	if (ObservedGameMode.Get() != GameMode)
	{
		if (ABoarGameMode* Previous = ObservedGameMode.Get())
		{
			Previous->OnCapturedBoarCountChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleCapturedBoarCountChanged);
		}

		ObservedGameMode = GameMode;
		if (GameMode)
		{
			GameMode->OnCapturedBoarCountChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleCapturedBoarCountChanged);
		}
	}

	if (!GameMode)
		return;

	// Delegateは次回変更時まで発火しないため、生成直後の初期値は明示的に反映する。
	const UStageConfig* StageConfig = GameMode->GetStageConfig();
	HandleCapturedBoarCountChanged(GameMode->GetCapturedBoarCount(), StageConfig ? StageConfig->TargetCaptureCount : 0);
}

ABoarGameMode* UBoarHUDPresenterComponent::GetStageGameMode() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetAuthGameMode<ABoarGameMode>() : nullptr;
}

void UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged()
{
	const UGadgetComponent* Gadgets = ObservedGadgets.Get();
	if (!HUDWidget || !Gadgets)
		return;

	// HUD仕様は4枠固定。空スロットはnullptrのClassとしてそのままWidgetへ渡す。
	TArray<TSubclassOf<AGadgetBase>> GadgetSlots;
	GadgetSlots.Reserve(Gadgets->GetGadgetSlotCount());

	for (int32 SlotIndex = 0; SlotIndex < Gadgets->GetGadgetSlotCount(); ++SlotIndex)
	{
		GadgetSlots.Add(Gadgets->GetGadgetSlotClass(SlotIndex));
	}

	HUDWidget->UpdateGadgetSlots(GadgetSlots, Gadgets->GetCurrentGadgetSlotIndex());
	HUDWidget->UpdateGadgetSlotAvailability(GetGadgetSlotAvailability(Gadgets));
}

TArray<bool> UBoarHUDPresenterComponent::GetGadgetSlotAvailability(const UGadgetComponent* GadgetComponent)
{
	TArray<bool> Selectable;
	if (!GadgetComponent)
		return Selectable;

	Selectable.Reserve(GadgetComponent->GetGadgetSlotCount());
	for (int32 SlotIndex = 0; SlotIndex < GadgetComponent->GetGadgetSlotCount(); ++SlotIndex)
		Selectable.Add(GadgetComponent->IsSlotSelectable(SlotIndex));
	return Selectable;
}

void UBoarHUDPresenterComponent::HandleCapturedBoarCountChanged(int32 CurrentCount, int32 TargetCount)
{
	if (HUDWidget)
	{
		// 値は加工せず、GameModeが通知した現在数と目標数を表示層へ中継する。
		HUDWidget->UpdateCaptureCount(CurrentCount, TargetCount);
	}
}

void UBoarHUDPresenterComponent::HandleHealthChanged(float CurrentHealth, float MaxHealth)
{
	if (HUDWidget)
	{
		// HealthComponentのfloat値をそのままWidgetへ渡し、表示形式はWidget側へ任せる。
		HUDWidget->UpdateHealth(CurrentHealth, MaxHealth);
	}
}

void UBoarHUDPresenterComponent::HandleStaminaChanged(float CurrentStamina, float MaxStamina, bool bDashLocked)
{
	if (HUDWidget)
	{
		// 表示形式（割合・色・透明度）はWidget側へ任せる。
		HUDWidget->UpdateStamina(CurrentStamina, MaxStamina, bDashLocked);
	}
}
