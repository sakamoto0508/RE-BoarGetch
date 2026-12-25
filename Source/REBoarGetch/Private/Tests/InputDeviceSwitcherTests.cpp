#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Core/BoarGameInstance.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UI/Common/BoarInputDeviceSwitcher.h"
#include "UI/Common/BoarUIInput.h"
#include "UI/Gameplay/BoarResultWidget.h"

// 操作表記が、画面へ届く前の入力（キー・マウス・スティック）から判定した機器へ切り替わることを確かめる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarInputDeviceSwitcherTest, "REBoarGetch.Spec.InputDeviceSwitcher",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarInputDeviceSwitcherTest::RunTest(const FString&)
{
	if (!TestTrue(TEXT("Slateがある実行"), FSlateApplication::IsInitialized()))
		return false;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	auto* Input = Instance->GetSubsystem<UBoarUIInputSubsystem>();
	if (!TestNotNull(TEXT("入力のSubsystem"), Input))
		return false;

	// 画面の部品はWidgetTree経由でWorldを知るため、本番と同じWBPの画面を使う。
	const TCHAR* Paths[] = {
		TEXT("/Game/REBoarGetch/BP/WBP/Menu/WBP_PauseMenu_CRT.WBP_PauseMenu_CRT_C"),
		TEXT("/Game/REBoarGetch/BP/WBP/Archive/WBP_ArchiveDisplaySelection_CRT.WBP_ArchiveDisplaySelection_CRT_C"),
		TEXT("/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyStageSelect_CRT.WBP_LobbyStageSelect_CRT_C"),
	};
	FSlateApplication& Slate = FSlateApplication::Get();
	const auto Press = [&Slate](const FKey& Key)
	{
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
		Slate.ProcessKeyDownEvent(Event);
		Slate.ProcessKeyUpEvent(Event);
	};
	const auto Stick = [&Slate](float Value)
	{
		Slate.ProcessAnalogInputEvent(FAnalogInputEvent(EKeys::Gamepad_LeftX, FModifierKeysState(), 0, false, 0, 0, Value));
	};

	for (const TCHAR* Path : Paths)
	{
		Input->NotifyInputDevice(false);
		UClass* Class = LoadClass<UUserWidget>(nullptr, Path);
		auto* Screen = Class ? CreateWidget<UUserWidget>(Instance, Class) : nullptr;
		if (!TestNotNull(Path, Screen))
			continue;

		auto* Switcher = Cast<UBoarInputDeviceSwitcher>(Screen->WidgetTree->FindWidget(TEXT("InputGuideSwitcher")));
		if (!TestNotNull(TEXT("切り替え部品"), Switcher))
			continue;

		TestEqual(TEXT("キーボード用とゲームパッド用の2つを持つ"), Switcher->GetNumWidgets(), 2);
		const TSharedRef<SWidget> Slot = Switcher->TakeWidget();
		TestEqual(TEXT("最初はキーボードの表記"), Switcher->GetActiveWidgetIndex(), 0);

		Press(EKeys::Gamepad_Special_Left);
		TestEqual(TEXT("ゲームパッドのボタンで切り替わる"), Switcher->GetActiveWidgetIndex(), 1);
		Press(EKeys::ScrollLock);
		TestEqual(TEXT("キーで戻る"), Switcher->GetActiveWidgetIndex(), 0);
		Stick(0.1f);
		TestEqual(TEXT("スティックのわずかなずれでは切り替わらない"), Switcher->GetActiveWidgetIndex(), 0);
		Stick(0.9f);
		TestEqual(TEXT("スティックを倒すと切り替わる"), Switcher->GetActiveWidgetIndex(), 1);

		// 作り直した画面は、開いた時点の機器から始まる。
		Switcher->ReleaseSlateResources(true);
		Input->NotifyInputDevice(false);
		TestEqual(TEXT("破棄した後は通知を受けない"), Switcher->GetActiveWidgetIndex(), 1);
	}
	return true;
}
#endif
