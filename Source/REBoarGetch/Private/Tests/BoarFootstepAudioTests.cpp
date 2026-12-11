#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimNotify_BoarFootstep.h"
#include "Audio/BoarAudioTypes.h"
#include "Math/RandomStream.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarFootstepVariationTest, "REBoarGetch.Spec.BoarFootstepVariation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarFootstepVariationTest::RunTest(const FString& Parameters)
{
	// 既定値は1歩ごとにピッチが変わる範囲で、元の高さ（1）を含む。
	const FBoarArchetypeAudioSettings Defaults;
	TestTrue(TEXT("既定のピッチ範囲は幅を持つ"), Defaults.FootstepPitchVariation.Min < Defaults.FootstepPitchVariation.Max);
	TestTrue(TEXT("既定のピッチ範囲は1を含む"), Defaults.FootstepPitchVariation.Contains(1.0f));
	TestTrue(TEXT("既定の音量揺らぎは1を超えない"), Defaults.FootstepVolumeVariation.Max <= 1.0f);

	FBoarArchetypeAudioSettings Audio;
	Audio.FootstepVolume = 0.5f;
	Audio.FootstepPitchVariation = FFloatInterval(0.9f, 1.1f);
	Audio.FootstepVolumeVariation = FFloatInterval(0.8f, 1.0f);

	FRandomStream Stream(1234);
	bool bPitchChanged = false;
	float FirstPitch = -1.0f;
	for (int32 Step = 0; Step < 32; ++Step)
	{
		const UAnimNotify_BoarFootstep::FBoarFootstepVariation Variation =
			UAnimNotify_BoarFootstep::MakeBoarFootstepVariation(Audio, 2.0f, Stream);

		// 音量はFootstepVolume×Notifyの倍率×揺らぎ。
		TestTrue(TEXT("音量は揺らぎの範囲内"), Variation.Volume >= 0.5f * 2.0f * 0.8f - KINDA_SMALL_NUMBER
			&& Variation.Volume <= 0.5f * 2.0f * 1.0f + KINDA_SMALL_NUMBER);
		TestTrue(TEXT("ピッチは揺らぎの範囲内"), Variation.Pitch >= 0.9f - KINDA_SMALL_NUMBER
			&& Variation.Pitch <= 1.1f + KINDA_SMALL_NUMBER);

		if (FirstPitch < 0.0f)
			FirstPitch = Variation.Pitch;
		else if (!FMath::IsNearlyEqual(FirstPitch, Variation.Pitch))
			bPitchChanged = true;
	}
	TestTrue(TEXT("1歩ごとにピッチが変わる"), bPitchChanged);

	// 1〜1なら揺らさない（Sound Cue側で揺らす場合の設定）。
	Audio.FootstepPitchVariation = FFloatInterval(1.0f, 1.0f);
	Audio.FootstepVolumeVariation = FFloatInterval(1.0f, 1.0f);
	const UAnimNotify_BoarFootstep::FBoarFootstepVariation Fixed =
		UAnimNotify_BoarFootstep::MakeBoarFootstepVariation(Audio, 1.0f, Stream);
	TestEqual(TEXT("揺らぎ無しのピッチは1"), Fixed.Pitch, 1.0f);
	TestEqual(TEXT("揺らぎ無しの音量はFootstepVolume"), Fixed.Volume, 0.5f);

	return true;
}
#endif
