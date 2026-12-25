#include "UI/Common/BoarUIInput.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Slate/SObjectWidget.h"
#include "Types/ReflectionMetadata.h"
#include "UI/Menu/BoarLobbyWidget.h"

namespace
{
	/** エンジン既定の割り当てから、ゲームパッドの決定・戻るだけを BoarUIInput の割り当てへ置き換えた設定です。 */
	class FBoarUINavigationConfig : public FNavigationConfig
	{
	public:
		FBoarUINavigationConfig()
		{
			// プラットフォーム依存の決定・戻る（仮想キー）を外し、物理ボタンで指定し直します。Enter・Space・Escはそのままです。
			KeyActionRules.Remove(EKeys::Virtual_Gamepad_Accept.GetVirtualKey());
			KeyActionRules.Remove(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
			KeyActionRules.Add(EKeys::Gamepad_FaceButton_Right, EUINavigationAction::Accept);
			KeyActionRules.Add(EKeys::Gamepad_FaceButton_Bottom, EUINavigationAction::Back);
		}
	};

	/** スティックを使ったとみなす傾き。放した状態のわずかなずれで表記が切り替わらない大きさにします。 */
	constexpr float AnalogDeviceThreshold = 0.3f;

	/** 画面へ届く前の入力から、使った機器だけを記録します。入力は消費しません（常にfalseを返す）。 */
	class FBoarInputDeviceTracker : public IInputProcessor
	{
	public:
		explicit FBoarInputDeviceTracker(UBoarUIInputSubsystem& InOwner) : Owner(&InOwner) {}

		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			return Notify(Event.GetKey().IsGamepadKey());
		}

		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& Event) override
		{
			if (Event.GetKey().IsGamepadKey() && FMath::Abs(Event.GetAnalogValue()) >= AnalogDeviceThreshold)
				Notify(true);
			return false;
		}

		virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			if (!Event.GetCursorDelta().IsNearlyZero())
				Notify(false);
			return false;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { return Notify(false); }

		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override { return Notify(false); }

		virtual const TCHAR* GetDebugName() const override { return TEXT("BoarInputDeviceTracker"); }

	private:
		bool Notify(bool bGamepad)
		{
			if (UBoarUIInputSubsystem* Subsystem = Owner.Get())
				Subsystem->NotifyInputDevice(bGamepad);
			return false;
		}

		TWeakObjectPtr<UBoarUIInputSubsystem> Owner;
	};
}

void UBoarUIInputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Slateの無い実行（Commandlet・サーバー）では何もしません。
	if (!FSlateApplication::IsInitialized())
		return;

	FSlateApplication& Slate = FSlateApplication::Get();
	PreviousConfig = Slate.GetNavigationConfig();
	InstalledConfig = MakeShared<FBoarUINavigationConfig>();
	Slate.SetNavigationConfig(InstalledConfig.ToSharedRef());
	Slate.OnFocusChanging().AddUObject(this, &UBoarUIInputSubsystem::HandleFocusChanging);
	DeviceTracker = MakeShared<FBoarInputDeviceTracker>(*this);
	Slate.RegisterInputPreProcessor(DeviceTracker);
}

void UBoarUIInputSubsystem::NotifyInputDevice(bool bGamepad)
{
	if (bUsingGamepad == bGamepad)
		return;

	bUsingGamepad = bGamepad;
	OnInputDeviceChanged.Broadcast(bGamepad);
}

void UBoarUIInputSubsystem::Deinitialize()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		Slate.OnFocusChanging().RemoveAll(this);
		Slate.UnregisterInputPreProcessor(DeviceTracker);
		if (PreviousConfig.IsValid() && Slate.GetNavigationConfig() == InstalledConfig)
			Slate.SetNavigationConfig(PreviousConfig.ToSharedRef());
	}

	PreviousConfig.Reset();
	InstalledConfig.Reset();
	DeviceTracker.Reset();
	Super::Deinitialize();
}

void UBoarUIInputSubsystem::HandleFocusChanging(const FFocusEvent&, const FWeakWidgetPath& OldPath,
	const TSharedPtr<SWidget>& OldWidget, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& NewWidget)
{
	if (!OldWidget || !NewWidget || OldWidget == NewWidget ||
		!OldWidget->IsInteractable() || !NewWidget->IsInteractable())
		return;

	// 一覧行などの子Widgetを含め、同じ画面の操作項目間を移動したときだけ鳴らします。
	for (int32 Index = NewPath.Widgets.Num() - 1; Index >= 0; --Index)
	{
		const TSharedRef<SWidget>& SlateWidget = NewPath.Widgets[Index].Widget;
		if (SlateWidget->GetWidgetClass().GetWidgetType() != SObjectWidget::StaticWidgetClass().GetWidgetType())
			continue;

		UUserWidget* Screen = StaticCastSharedRef<SObjectWidget>(SlateWidget)->GetWidgetObject();
		if (!IsValid(Screen) || !Screen->IsInViewport())
			continue;

		if (Screen->GetGameInstance() != GetGameInstance() || !OldPath.ContainsWidget(&SlateWidget.Get()))
			return;

		// カルーセルはボタンのフォーカスを移さずに選択できるため、画面側が再生を担当します。
		if (const auto* StageSelect = Cast<UBoarLobbyWidget>(Screen); StageSelect && StageSelect->IsStageStepInProgress())
			return;

		if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
			Audio->PlayUISound(Screen, EBoarUISound::Select);
		return;
	}
}
