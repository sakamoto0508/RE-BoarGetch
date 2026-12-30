#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Gadget/GadgetComponent.h"
#include "Component/HealthComponent.h"
#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "UI/Gameplay/BoarHUDWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

// UBoarHUDPresenterComponentのうち、HUDの表示状態と、通知の購読先の付け替えを確かめる。
// HUD Widgetの生成と表示（Viewportへの追加）は、ローカルのPlayerControllerが要るためPIEで確かめる。

// HUDの表示状態。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHUDPresenterClassTest, "REBoarGetch.Spec.HUDPresenter.Visibility",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHUDPresenterClassTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("表示中はゲーム入力を遮らない"), UBoarHUDPresenterComponent::GetHUDVisibility(false),
	          ESlateVisibility::SelfHitTestInvisible);
	TestEqual(TEXT("非表示は詰める"), UBoarHUDPresenterComponent::GetHUDVisibility(true), ESlateVisibility::Collapsed);
	return true;
}

// 購読先の付け替え：新しい通知元だけを購読し、古い通知元からは外す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHUDPresenterBindingTest, "REBoarGetch.Spec.HUDPresenter.Binding",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHUDPresenterBindingTest::RunTest(const FString& Parameters)
{
	UBoarHUDPresenterComponent* Presenter = NewObject<UBoarHUDPresenterComponent>(GetTransientPackage());
	UHealthComponent* OldHealth = NewObject<UHealthComponent>(GetTransientPackage());
	UHealthComponent* NewHealth = NewObject<UHealthComponent>(GetTransientPackage());
	UGadgetComponent* OldGadgets = NewObject<UGadgetComponent>(GetTransientPackage());
	UGadgetComponent* NewGadgets = NewObject<UGadgetComponent>(GetTransientPackage());

	// HUD未生成でも購読でき、現在値の反映は何もしない。
	Presenter->BindHealth(OldHealth);
	Presenter->BindGadgets(OldGadgets);
	TestTrue(TEXT("HPの通知を購読する"), OldHealth->OnHealthChanged.IsBound());
	TestTrue(TEXT("ガジェットの通知を購読する"), OldGadgets->OnGadgetLoadoutChanged.IsBound());

	Presenter->BindHealth(OldHealth);
	TestTrue(TEXT("同じ通知元へ付け直しても購読したまま"), OldHealth->OnHealthChanged.IsBound());
	TestTrue(TEXT("同じ通知元なら購読先は変わらない"), Presenter->GetObservedHealth() == OldHealth);

	Presenter->BindHealth(NewHealth);
	Presenter->BindGadgets(NewGadgets);
	TestFalse(TEXT("付け替えたら古いHPからは外す"), OldHealth->OnHealthChanged.IsBound());
	TestFalse(TEXT("付け替えたら古いガジェットからは外す"), OldGadgets->OnGadgetLoadoutChanged.IsBound());
	TestTrue(TEXT("新しいHPを購読する"), NewHealth->OnHealthChanged.IsBound());
	TestTrue(TEXT("新しいガジェットを購読する"), NewGadgets->OnGadgetLoadoutChanged.IsBound());

	// Characterが無い（Possess解除）なら購読を外すだけ。
	Presenter->BindCharacter(nullptr);
	TestFalse(TEXT("Characterが無ければHPの購読を外す"), NewHealth->OnHealthChanged.IsBound());
	TestFalse(TEXT("Characterが無ければガジェットの購読を外す"), NewGadgets->OnGadgetLoadoutChanged.IsBound());
	TestNull(TEXT("購読先は空"), Presenter->GetObservedHealth());

	// 終了時はすべて外す。
	Presenter->BindHealth(OldHealth);
	Presenter->BindGadgets(OldGadgets);
	Presenter->Shutdown();
	TestFalse(TEXT("終了時にHPの購読を外す"), OldHealth->OnHealthChanged.IsBound());
	TestFalse(TEXT("終了時にガジェットの購読を外す"), OldGadgets->OnGadgetLoadoutChanged.IsBound());
	TestNull(TEXT("終了後の購読先は空"), Presenter->GetObservedGadgets());
	return true;
}

// 施設の「今の目的」：WBPに置いた元の文はLobby用なので、許可した場所でだけ出す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHUDObjectiveFallbackTest, "REBoarGetch.Spec.HUDPresenter.ObjectiveFallback",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHUDObjectiveFallbackTest::RunTest(const FString& Parameters)
{
	UClass* HUDClass = LoadClass<UBoarHUDWidget>(nullptr, TEXT("/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyHUD_CRT.WBP_LobbyHUD_CRT_C"));
	if (!TestNotNull(TEXT("施設のHUD"), HUDClass))
		return false;

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto* HUD = CreateWidget<UBoarHUDWidget>(World, HUDClass);
	if (!TestNotNull(TEXT("HUDを生成"), HUD))
		return false;
	// Slateの実体を保持している間だけWidgetの参照が有効になる。
	const TSharedRef<SWidget> Slate = HUD->TakeWidget();
	const UWidget* Panel = HUD->WidgetTree->FindWidget(TEXT("ObjectiveScreen"));
	const auto* Text = Cast<UTextBlock>(HUD->WidgetTree->FindWidget(TEXT("ObjectiveText")));
	if (!TestTrue(TEXT("目的の枠と文"), Panel && Text))
		return false;

	const FString Default = Text->GetText().ToString();
	const FText Guide = FText::FromString(TEXT("ObjectiveFallbackTest"));
	auto IsShown = [Panel] { return Panel->GetVisibility() != ESlateVisibility::Collapsed; };

	HUD->SetDefaultObjectiveAllowed(true);
	HUD->SetObjective(FText::GetEmpty(), FText::GetEmpty());
	TestTrue(TEXT("Lobbyでは案内が無くても元の文を出す"), IsShown());
	TestEqual(TEXT("元の文"), Text->GetText().ToString(), Default);

	HUD->SetDefaultObjectiveAllowed(false);
	TestFalse(TEXT("ほかの施設では案内が無ければ枠ごと隠す"), IsShown());
	HUD->SetObjective(Guide, FText::GetEmpty());
	TestTrue(TEXT("ほかの施設でも案内があれば出す"), IsShown());
	TestEqual(TEXT("案内の文"), Text->GetText().ToString(), Guide.ToString());
	HUD->SetObjective(FText::GetEmpty(), FText::GetEmpty());
	TestFalse(TEXT("案内が終わったら隠す"), IsShown());
	return true;
}
#endif
