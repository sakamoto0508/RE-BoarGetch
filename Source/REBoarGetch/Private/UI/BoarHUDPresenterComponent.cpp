#include "UI/BoarHUDPresenterComponent.h"
#include "REBoarGetch.h"

#include "Component/GadgetComponent.h"
#include "Component/HealthComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "Stage/StageConfig.h"
#include "UI/BoarHUDWidget.h"
#include "UI/BoarUILayers.h"

TSubclassOf<UBoarHUDWidget> UBoarHUDPresenterComponent::ResolveHUDClass(TSubclassOf<UBoarHUDWidget> Normal,
	TSubclassOf<UBoarHUDWidget> Legacy, bool bUseLegacy)
{
	return bUseLegacy && Legacy ? Legacy : Normal;
}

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

	BindGameMode();

	// HUDがOnPossessより後に生成された場合にも対応できるよう、現在のPawnへここでも接続する。
	BindCharacter(PlayerCharacter);
}

void UBoarHUDPresenterComponent::RecreateHUD(TSubclassOf<UBoarHUDWidget> WidgetClass, ABoarPlayerCharacter* PlayerCharacter)
{
	if (!HUDWidget)
		return;

	// Result表示中の非表示や演出中の透明度を、作り直したHUDへ引き継ぐ。
	const ESlateVisibility PreviousVisibility = HUDWidget->GetVisibility();
	const float PreviousOpacity = HUDWidget->GetRenderOpacity();
	HUDWidget->RemoveFromParent();
	HUDWidget = nullptr;

	CreateHUD(WidgetClass, PlayerCharacter);

	if (HUDWidget)
	{
		HUDWidget->SetVisibility(PreviousVisibility);
		HUDWidget->SetRenderOpacity(PreviousOpacity);
	}
}

void UBoarHUDPresenterComponent::SetHUDHidden(bool bHidden)
{
	if (HUDWidget)
		HUDWidget->SetVisibility(GetHUDVisibility(bHidden));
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
	if (ObservedHealth != HealthComponent)
	{
		if (ObservedHealth)
		{
			// 破棄済み/非PossessのCharacterからHP変更を受け取らないよう購読解除する。
			ObservedHealth->OnHealthChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleHealthChanged);
		}

		ObservedHealth = HealthComponent;
		if (ObservedHealth)
		{
			ObservedHealth->OnHealthChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleHealthChanged);
		}
	}

	// 変更イベントは次にHPが変わるまで来ないため、現在値をすぐHUDへ反映する（同じComponentでもHUDが作り直された可能性がある）。
	if (ObservedHealth)
	{
		HandleHealthChanged(ObservedHealth->GetCurrentHealth(), ObservedHealth->GetMaxHealth());
	}
}

void UBoarHUDPresenterComponent::BindStamina(ABoarPlayerCharacter* PlayerCharacter)
{
	if (ObservedStaminaCharacter != PlayerCharacter)
	{
		// 破棄済み/非PossessのCharacterからスタミナ変更を受け取らないよう購読解除する。
		if (ObservedStaminaCharacter)
		{
			ObservedStaminaCharacter->OnStaminaChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleStaminaChanged);
		}

		ObservedStaminaCharacter = PlayerCharacter;
		if (ObservedStaminaCharacter)
		{
			// AddUniqueDynamicでOnPossess/HUD生成の二経路から呼ばれても重複登録しない。
			ObservedStaminaCharacter->OnStaminaChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleStaminaChanged);
		}
	}

	// HUDの作り直しやRetry直後でも古い表示を残さないよう、現在値を即時反映する。
	if (ObservedStaminaCharacter)
	{
		HandleStaminaChanged(
			ObservedStaminaCharacter->GetCurrentStamina(),
			ObservedStaminaCharacter->GetMaxStamina(),
			ObservedStaminaCharacter->IsDashLockedByExhaustion());
	}
}

void UBoarHUDPresenterComponent::BindGadgets(UGadgetComponent* GadgetComponent)
{
	if (ObservedGadgets != GadgetComponent)
	{
		// Pawn切替前のComponentから通知が来ないよう、先に古いDelegateを外す。
		if (ObservedGadgets)
		{
			ObservedGadgets->OnGadgetLoadoutChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged);
		}

		ObservedGadgets = GadgetComponent;
		if (ObservedGadgets)
		{
			// AddUniqueDynamicでOnPossess/HUD生成の二経路から呼ばれても重複登録しない。
			ObservedGadgets->OnGadgetLoadoutChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged);
		}
	}

	// Component切替直後のスロット内容と選択Indexを、次の変更を待たずHUDへ反映する。
	HandleGadgetLoadoutChanged();
}

void UBoarHUDPresenterComponent::Shutdown()
{
	if (ABoarGameMode* GameMode = GetStageGameMode())
	{
		GameMode->OnCapturedBoarCountChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleCapturedBoarCountChanged);
	}

	if (ObservedHealth)
	{
		ObservedHealth->OnHealthChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleHealthChanged);
		ObservedHealth = nullptr;
	}

	if (ObservedStaminaCharacter)
	{
		ObservedStaminaCharacter->OnStaminaChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleStaminaChanged);
		ObservedStaminaCharacter = nullptr;
	}

	if (ObservedGadgets)
	{
		ObservedGadgets->OnGadgetLoadoutChanged.RemoveDynamic(this, &UBoarHUDPresenterComponent::HandleGadgetLoadoutChanged);
		ObservedGadgets = nullptr;
	}
}

void UBoarHUDPresenterComponent::BindGameMode()
{
	ABoarGameMode* GameMode = GetStageGameMode();
	if (!GameMode)
		return;

	GameMode->OnCapturedBoarCountChanged.AddUniqueDynamic(this, &UBoarHUDPresenterComponent::HandleCapturedBoarCountChanged);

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
	if (!HUDWidget || !ObservedGadgets)
		return;

	// HUD仕様は4枠固定。空スロットはnullptrのClassとしてそのままWidgetへ渡す。
	TArray<TSubclassOf<AGadgetBase>> GadgetSlots;
	GadgetSlots.Reserve(ObservedGadgets->GetGadgetSlotCount());

	for (int32 SlotIndex = 0; SlotIndex < ObservedGadgets->GetGadgetSlotCount(); ++SlotIndex)
	{
		GadgetSlots.Add(ObservedGadgets->GetGadgetSlotClass(SlotIndex));
	}

	HUDWidget->UpdateGadgetSlots(GadgetSlots, ObservedGadgets->GetCurrentGadgetSlotIndex());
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
