#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ACFCameraTestEnvironment.h"
#include "ACFCameraDirector.h"
#include "ACFCameraSettings.h"
#include "ACFCameraSubsystem.h"
#include "Effects/ACFCameraEffect.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "UObject/UObjectGlobals.h"

/**
 * プリセットを渡さない Play ACF Camera Impulse / Recoil は、プロジェクトの DefaultImpulsePreset / DefaultRecoilPreset（ソフト参照）を使う
 * （README「既定の Preset」の章）。直す前は、読み込んだプリセットを何も保持しなかった: そのエフェクトが終わると GC がそれを解放し、
 * 次の衝撃（戦闘中）でまた同期的に読み込んでいた。時間はここで測ってログに出す（Editor のビルドで、ディスクからのクックしていない
 * パッケージ: 目安だけ。クックしたビルドは読み込み方が違う）。
 */
namespace ACFEffectPresetLoad
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* HitPath = TEXT("/ActionCameraFramework/Samples/DA_ACFSample_FinisherHit.DA_ACFSample_FinisherHit");
	const TCHAR* TensionPath = TEXT("/ActionCameraFramework/Samples/DA_ACFSample_FinisherTension.DA_ACFSample_FinisherTension");

	static double TimeImpulseMs(UACFCameraSubsystem& Acf)
	{
		const double T0 = FPlatformTime::Seconds();
		Acf.PlayCameraImpulse(FVector::ZeroVector, 1.f, nullptr);
		return (FPlatformTime::Seconds() - T0) * 1000.0;
	}

	static void EndEffects(UACFCameraSubsystem& Acf)
	{
		Acf.StopAllCameraEffects(true);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFEffectPresetLoadTest, "ActionCameraFramework.Effects.DefaultPresetLoad", ACFEffectPresetLoad::Flags)
bool FACFEffectPresetLoadTest::RunTest(const FString& Parameters)
{
	using namespace ACFEffectPresetLoad;
	UWorld* World = ACFTestEnvironment::FindGameWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UACFCameraSubsystem* Acf = PC && PC->GetLocalPlayer() ? PC->GetLocalPlayer()->GetSubsystem<UACFCameraSubsystem>() : nullptr;
	if (!World || !Acf)
	{
		AddWarning(TEXT("Skipped: needs a game World with the first player's camera (run with -game)."));
		return true;
	}
	UACFCameraSettings* Settings = GetMutableDefault<UACFCameraSettings>();
	ACFTestEnvironment::FGlobalStateGuard Guard;
	Guard.Capture(World, { Settings });
	ON_SCOPE_EXIT { Acf->StopAllCameraEffects(true); Guard.Restore(); };

	const FSoftObjectPath Hit(HitPath);
	EndEffects(*Acf);
	if (Hit.ResolveObject())
	{
		AddWarning(TEXT("Skipped: the sample effect preset is already loaded here (another asset references it)."));
		return true;
	}
	Settings->DefaultImpulsePreset = TSoftObjectPtr<UACFCameraEffectPreset>(Hit);

	// 最初の衝撃: まだ読み込まれていない（この呼び出しで同期的に、またはそれより前のプリロードで読み込まれる）。
	const double FirstMs = TimeImpulseMs(*Acf);
	TestTrue(TEXT("The configured preset is used"), Hit.ResolveObject() != nullptr);
	const double SecondMs = TimeImpulseMs(*Acf);
	// エフェクトが終わり GC が動く（レベルの切り替え、定期的な GC）: プリセットは読み込まれたままでなければならない。
	EndEffects(*Acf);
	const bool bKept = Hit.ResolveObject() != nullptr;
	TestTrue(TEXT("The default preset stays loaded after its effects ended and a GC ran (no reload in combat)"), bKept);
	const double AfterGcMs = TimeImpulseMs(*Acf);
	AddInfo(FString::Printf(TEXT("Default impulse preset: first impulse %.3f ms, second %.3f ms, after effects ended + GC %.3f ms (still loaded: %s)."),
		FirstMs, SecondMs, AfterGcMs, bKept ? TEXT("yes") : TEXT("no, reloaded")));

	// 実行中に設定が変わる: 新しいプリセットを使い（古いキャッシュは無い）、古いものは解放する。
	const FSoftObjectPath Tension(TensionPath);
	Settings->DefaultImpulsePreset = TSoftObjectPtr<UACFCameraEffectPreset>(Tension);
	EndEffects(*Acf);
	Acf->PlayCameraImpulse(FVector::ZeroVector, 1.f, nullptr);
	TestTrue(TEXT("Changed setting: the new preset is used"), Tension.ResolveObject() != nullptr);
	EndEffects(*Acf);
	TestTrue(TEXT("Changed setting: the previous preset is no longer kept"), Hit.ResolveObject() == nullptr);

	// プリセットの設定が無い: 組み込みのもので、何も読み込まない。
	Settings->DefaultImpulsePreset.Reset();
	EndEffects(*Acf);
	const FACFCameraEffectHandle Builtin = Acf->PlayCameraImpulse(FVector::ZeroVector, 1.f, nullptr);
	TestTrue(TEXT("No preset configured: the built-in impulse plays"), Builtin.IsValid() || !Acf->CanPlayCameraEffects());
	EndEffects(*Acf);
	TestTrue(TEXT("No preset configured: the previous preset is released"), Tension.ResolveObject() == nullptr);
	return true;
}

#endif
