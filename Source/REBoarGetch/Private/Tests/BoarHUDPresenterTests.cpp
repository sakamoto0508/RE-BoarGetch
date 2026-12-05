#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Component/GadgetComponent.h"
#include "Component/HealthComponent.h"
#include "UI/BoarHUDPresenterComponent.h"
#include "UI/BoarHUDWidget.h"
#include "UObject/Package.h"

// UBoarHUDPresenterComponentのうち、HUD Classの選び方・表示状態と、通知の購読先の付け替えを確かめる。
// HUD Widgetの生成と表示（Viewportへの追加）は、ローカルのPlayerControllerが要るためPIEで確かめる。

// HUD Classの選び方と表示状態。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHUDPresenterClassTest, "REBoarGetch.Spec.HUDPresenter.ClassAndVisibility",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHUDPresenterClassTest::RunTest(const FString& Parameters)
{
	// Classの区別だけを見るため、同じClassを新旧の両方に使う代わりにnullptrとの組み合わせで確かめる。
	const TSubclassOf<UBoarHUDWidget> Normal = UBoarHUDWidget::StaticClass();

	TestTrue(TEXT("通常は新HUD"), UBoarHUDPresenterComponent::ResolveHUDClass(Normal, Normal, false) == Normal);
	TestTrue(TEXT("旧HUDを指定しても未設定なら新HUDのまま"),
	         UBoarHUDPresenterComponent::ResolveHUDClass(Normal, nullptr, true) == Normal);
	TestTrue(TEXT("旧HUDを指定し設定済みなら旧HUD"),
	         UBoarHUDPresenterComponent::ResolveHUDClass(nullptr, Normal, true) == Normal);
	TestTrue(TEXT("旧HUDを指定していなければ設定済みでも使わない"),
	         UBoarHUDPresenterComponent::ResolveHUDClass(nullptr, Normal, false) == nullptr);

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
#endif
