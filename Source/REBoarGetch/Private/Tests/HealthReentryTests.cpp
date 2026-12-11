#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Component/HealthComponent.h"
#include "Tests/ReentryTestProbe.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarHealthReentryTest, "REBoarGetch.Spec.Health.Reentry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarHealthReentryTest::RunTest(const FString& Parameters)
{
	UHealthComponent* Health = NewObject<UHealthComponent>();
	UReentryTestProbe* Probe = NewObject<UReentryTestProbe>();
	Health->InitializeHealth();
	Health->OnHealthChanged.AddUniqueDynamic(Probe, &UReentryTestProbe::HandleHealth);
	Health->OnDeath.AddUniqueDynamic(Probe, &UReentryTestProbe::HandleDeath);
	const float MaxHP = Health->GetMaxHealth();
	TArray<float> HealthEvents;
	int32 Deaths = 0;
	Probe->OnHealth = [&](float HP) { HealthEvents.Add(HP); };
	Probe->OnDeath = [&] { ++Deaths; };

	Health->TakeDamage(1.f);
	TestEqual(TEXT("通常ダメージ"), Health->GetCurrentHealth(), MaxHP - 1.f);
	TestEqual(TEXT("通常ダメージで死亡しない"), Deaths, 0);
	Health->TakeDamage(MaxHP);
	Health->TakeDamage(1.f);
	TestTrue(TEXT("死亡後の追加ダメージでは通知しない"), HealthEvents == TArray<float>{MaxHP - 1.f, 0.f});
	TestEqual(TEXT("致死遷移を一度だけ通知する"), Deaths, 1);

	Health->ResetHealth();
	Probe->OnHealth = [&](float HP)
	{
		if (HP > 0.f)
			Health->TakeDamage(MaxHP);
	};
	Health->TakeDamage(1.f);
	TestTrue(TEXT("HP通知中の致死ダメージを適用する"), Health->IsDead());
	TestEqual(TEXT("再入した致死ダメージを一度だけ通知する"), Deaths, 2);

	// 前の検証の購読処理（HPが残っていれば致死ダメージ）がこのResetの通知で動かないよう、先に外す。
	Probe->OnHealth = nullptr;
	Health->ResetHealth();
	Probe->OnHealth = [&](float HP)
	{
		if (HP == 0.f)
			Health->ResetHealth();
	};
	Probe->OnDeath = [&]
	{
		TestTrue(TEXT("Reset要求があっても死亡通知の時点では0 HP"), Health->IsDead());
		++Deaths;
	};
	Health->TakeDamage(MaxHP);
	TestEqual(TEXT("HP通知中のResetで死亡通知が欠落しない"), Deaths, 3);
	TestEqual(TEXT("通知後にResetを適用する"), Health->GetCurrentHealth(), MaxHP);

	Probe->OnHealth = nullptr;
	Probe->OnDeath = [&]
	{
		++Deaths;
		if (Deaths == 4)
		{
			Health->ResetHealth();
			Health->TakeDamage(MaxHP);
		}
	};
	Health->TakeDamage(MaxHP);
	TestEqual(TEXT("死亡通知からのResetと再致死を要求順に処理する"), Deaths, 5);
	TestTrue(TEXT("再度死亡した状態を保持する"), Health->IsDead());
	return true;
}
#endif
