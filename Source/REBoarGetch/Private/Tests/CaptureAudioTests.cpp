#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Audio/BoarAudioSettings.h"
#include "Components/AudioComponent.h"
#include "Presentation/CaptureAudio.h"
#include "Engine/GameInstance.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"

// FCaptureAudioはWorldもActorも使わないため、経過時間と段階の時刻を渡して捕獲音の値だけを確かめる。

namespace CaptureAudioTests
{
	constexpr float Tolerance = 1.0e-3f;

	FCaptureAudioTimeline MakeTimeline()
	{
		FCaptureAudioTimeline Timeline;
		Timeline.TeleportStart = 0.2f;
		Timeline.CollapseStart = 0.6f;
		Timeline.End = 0.8f;
		return Timeline;
	}
}

// 転送音：開始値 → 包み込み → 上昇 → 収束で無音、と各段階の境目。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureAudioTransferRiseTest, "REBoarGetch.Spec.CaptureAudio.TransferRise",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureAudioTransferRiseTest::RunTest(const FString& Parameters)
{
	using namespace CaptureAudioTests;
	const FCaptureAudioTimeline Timeline = MakeTimeline();

	const FCaptureAudioSettings Settings;
	const FCaptureTransferRiseSample Start = FCaptureAudio::GetTransferRiseStart(Settings);
	const FCaptureTransferRiseSample AtHit = FCaptureAudio::SampleTransferRise(0.0f, Timeline, Settings);
	TestEqual(TEXT("命中の瞬間は開始値のピッチ"), AtHit.Pitch, Start.Pitch, Tolerance);
	TestEqual(TEXT("命中の瞬間は開始値のLow Pass"), AtHit.LowPassFrequency, Start.LowPassFrequency, Tolerance);
	TestEqual(TEXT("命中の瞬間は開始値の音量"), AtHit.Volume, Start.Volume, Tolerance);

	// 包み込みの終わり（テレポート開始）：包み込みの分だけ上がり、上昇はまだ。
	const FCaptureTransferRiseSample Teleport = FCaptureAudio::SampleTransferRise(Timeline.TeleportStart, Timeline, Settings);
	TestEqual(TEXT("テレポート開始でピッチ+0.12"), Teleport.Pitch, Start.Pitch + 0.12f, Tolerance);
	TestEqual(TEXT("テレポート開始でLow Pass+350"), Teleport.LowPassFrequency, Start.LowPassFrequency + 350.0f, Tolerance);
	TestEqual(TEXT("テレポート開始で音量+0.23"), Teleport.Volume, Start.Volume + 0.23f, Tolerance);

	// 上昇の中間はSmoothStepで半分。
	const FCaptureTransferRiseSample MidRise = FCaptureAudio::SampleTransferRise(0.4f, Timeline, Settings);
	TestEqual(TEXT("上昇の中間はピッチ+0.53の半分"), MidRise.Pitch, Teleport.Pitch + 0.265f, Tolerance);

	// データ化の終わり（収束開始）：最も高く・大きい。
	const FCaptureTransferRiseSample Peak = FCaptureAudio::SampleTransferRise(Timeline.CollapseStart, Timeline, Settings);
	TestEqual(TEXT("収束開始でピッチ最大まで上昇"), Peak.Pitch, Start.Pitch + 0.12f + 0.53f, Tolerance);
	TestEqual(TEXT("収束開始で音量最大"), Peak.Volume, Start.Volume + 0.23f + 0.47f, Tolerance);

	// 捕獲確定：音量0、Low Passは閉じ気味、ピッチはさらに少し上げる。
	const FCaptureTransferRiseSample End = FCaptureAudio::SampleTransferRise(Timeline.End, Timeline, Settings);
	TestEqual(TEXT("確定で無音"), End.Volume, 0.0f, Tolerance);
	TestEqual(TEXT("確定でLow Passを650下げる"), End.LowPassFrequency, Peak.LowPassFrequency - 650.0f, Tolerance);
	TestEqual(TEXT("確定でピッチ+0.13"), End.Pitch, Peak.Pitch + 0.13f, Tolerance);
	const FCaptureTransferRiseSample After = FCaptureAudio::SampleTransferRise(5.0f, Timeline, Settings);
	TestEqual(TEXT("確定後は変わらない"), After.Pitch, End.Pitch, Tolerance);

	// 段階の長さ0（テレポート開始0など）でも値が壊れない。
	FCaptureAudioTimeline Zero;
	const FCaptureTransferRiseSample ZeroSample = FCaptureAudio::SampleTransferRise(0.0f, Zero, Settings);
	TestFalse(TEXT("長さ0でもNaNにならない"), FMath::IsNaN(ZeroSample.Pitch) || FMath::IsNaN(ZeroSample.Volume));
	return true;
}

// 対象の追跡・経過時間・確定音の選択。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureAudioTargetsTest, "REBoarGetch.Spec.CaptureAudio.Targets",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureAudioTargetsTest::RunTest(const FString& Parameters)
{
	using namespace CaptureAudioTests;
	const FCaptureAudioTimeline Timeline = MakeTimeline();
	// 対象は同一性だけを見るため、常に存在する別々のUObject（クラス）で代用する。
	const UObject* First = UObject::StaticClass();
	const UObject* Second = UPackage::StaticClass();
	const UObject* Other = UClass::StaticClass();

	FCaptureAudio Audio;
	Audio.AddTarget(First);
	TestFalse(TEXT("鳴らしていないときは対象を加えない"), Audio.IsActive());

	Audio.Begin(First);
	Audio.AddTarget(Second);
	TestTrue(TEXT("開始で鳴らす"), Audio.IsActive());
	TestTrue(TEXT("最初の対象"), Audio.Contains(First));
	TestTrue(TEXT("同じNetの2体目も対象"), Audio.Contains(Second));
	TestFalse(TEXT("別のNetの対象ではない"), Audio.Contains(Other));

	Audio.Advance(0.5f);
	TestEqual(TEXT("経過時間を進める"), Audio.GetAge(), 0.5f, Tolerance);
	TestFalse(TEXT("確定前は転送音を続ける"), Audio.IsTransferFinished(Timeline));
	Audio.Advance(0.3f);
	TestTrue(TEXT("確定の時刻で転送音を止める"), Audio.IsTransferFinished(Timeline));

	// 次のNetで始め直すと前の対象は捨て、時間も0に戻す。
	Audio.Begin(Other);
	TestFalse(TEXT("前のNetの対象は捨てる"), Audio.Contains(First));
	TestEqual(TEXT("時間を0に戻す"), Audio.GetAge(), 0.0f);

	Audio.Reset();
	TestFalse(TEXT("止めたら鳴らしていない"), Audio.IsActive());

	TestFalse(TEXT("しきい値未満は通常の確定音"), FCaptureAudio::UseMultiCaptureConfirm(1, 2));
	TestTrue(TEXT("しきい値以上は複数捕獲の確定音"), FCaptureAudio::UseMultiCaptureConfirm(2, 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarManagedSoundEffectVolumeTest, "REBoarGetch.Spec.CaptureAudio.ManagedVolume",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarManagedSoundEffectVolumeTest::RunTest(const FString& Parameters)
{
	constexpr float Master = 0.5f;
	constexpr float Category = 0.4f;
	constexpr float StartMultiplier = 0.25f;
	constexpr float UpdatedMultiplier = 0.8f;
	USoundBase* Sound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/REBoarGetch/Art/Audio/Capture/SFX_Capture_Impact.SFX_Capture_Impact"));
	if (!TestNotNull(TEXT("音源別補正のある既存SE"), Sound))
		return false;

	const float Gain = GetDefault<UBoarAudioSettings>()->GetSoundVolume(Sound);
	TestFalse(TEXT("テスト音源は等倍以外の補正を持つ"), FMath::IsNearlyEqual(Gain, 1.0f));

	auto* Audio = NewObject<UBoarAudioManagerSubsystem>(NewObject<UGameInstance>());
	auto* Voice = NewObject<UAudioComponent>();
	Voice->SetSound(Sound);
	// 実デバイスに依存せず、再生中フラグと停止通知だけで音量管理を検証する。
	Voice->SetActiveFlag(true);
	Audio->RegisterManagedSoundEffect(*Voice, Gain * StartMultiplier);
	Audio->SetMasterVolume(Master);
	Audio->SetSoundEffectVolume(Category);
	TestEqual(TEXT("開始時はMaster・SE・音源補正・演出倍率を一度ずつ掛ける"),
		Voice->VolumeMultiplier, Master * Category * Gain * StartMultiplier, CaptureAudioTests::Tolerance);

	Audio->SetManagedSoundEffectVolume(Voice, UpdatedMultiplier);
	TestEqual(TEXT("演出倍率を差し替えても音源補正を適用する"),
		Voice->VolumeMultiplier, Master * Category * Gain * UpdatedMultiplier, CaptureAudioTests::Tolerance);

	Audio->SetMasterVolume(0.0f);
	TestEqual(TEXT("Masterが0ならComponent音量も0"), Voice->VolumeMultiplier, 0.0f);
	Audio->SetMasterVolume(Master);
	TestEqual(TEXT("設定変更後も最新の演出倍率で復帰する"),
		Voice->VolumeMultiplier, Master * Category * Gain * UpdatedMultiplier, CaptureAudioTests::Tolerance);

	const float FinalVolume = Voice->VolumeMultiplier;
	Voice->SetActiveFlag(false);
	Voice->OnAudioPlayStateChangedNative.Broadcast(Voice, EAudioComponentPlayState::Stopped);
	TestEqual(TEXT("停止通知で登録を解除する"), Audio->ManagedSoundEffects.Num(), 0);
	Audio->SetManagedSoundEffectVolume(Voice, 0.0f);
	Audio->SetSoundEffectVolume(0.0f);
	TestEqual(TEXT("停止済みComponentの音量は書き換えない"), Voice->VolumeMultiplier, FinalVolume);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureAudioPlaybackTest, "REBoarGetch.Spec.CaptureAudio.PlaybackWithoutAssets",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureAudioPlaybackTest::RunTest(const FString& Parameters)
{
	const UObject* First = UObject::StaticClass();
	const UObject* Second = UPackage::StaticClass();
	FCaptureAudioPlayback Audio;
	const FCaptureAudioSettings Settings;
	Audio.Begin(nullptr, First, nullptr, nullptr, Settings);
	Audio.AddTarget(Second);
	Audio.Update(nullptr, 1.f, CaptureAudioTests::MakeTimeline(), Settings);
	TestTrue(TEXT("音源がなくても先頭の対象を追跡する"), Audio.Contains(First));
	TestTrue(TEXT("音源がなくても複数体を確定音の対象にする"), Audio.Contains(Second));

	Audio.Stop(nullptr);
	Audio.PlayConfirmation(nullptr, nullptr, Settings.ConfirmVolume);
	TestFalse(TEXT("正常確定で対象の追跡を終了する"), Audio.IsActive());
	TestFalse(TEXT("音源がなければ確定音の余韻を保持しない"), Audio.HasConfirmationVoice());

	Audio.Begin(nullptr, Second, nullptr, nullptr, Settings);
	Audio.Stop(nullptr);
	Audio.Stop(nullptr);
	TestFalse(TEXT("中断で対象を解放し、停止を繰り返せる"), Audio.IsActive());
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureAudioSettingsTest, "REBoarGetch.Spec.CaptureAudio.SettingsParity",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureAudioSettingsTest::RunTest(const FString& Parameters)
{
	using namespace CaptureAudioTests;
	const FCaptureAudioTimeline Timeline = MakeTimeline();
	const FCaptureAudioSettings Defaults;
	TestEqual(TEXT("網命中音の旧下限"), Defaults.ImpactPitchMin, .97f);
	TestEqual(TEXT("網命中音の旧上限"), Defaults.ImpactPitchMax, 1.03f);
	TestEqual(TEXT("網命中音の旧音量"), Defaults.ImpactVolume, 1.f);
	TestEqual(TEXT("確定音の旧音量"), Defaults.ConfirmVolume, 1.f);

	// 移管前の係数を期待値に固定し、命中前から転送終了後まで同じ実時間で比較します。
	constexpr float Step = .01f;
	for (int32 Index = -2; Index <= 100; ++Index)
	{
		const float Age = Index * Step;
		const float Envelop = FMath::Clamp(Age / Timeline.TeleportStart, 0.f, 1.f);
		const float Rise = FMath::SmoothStep(0.f, 1.f,
			FMath::Clamp((Age - Timeline.TeleportStart) / (Timeline.CollapseStart - Timeline.TeleportStart), 0.f, 1.f));
		const float Collapse = FMath::SmoothStep(0.f, 1.f,
			FMath::Clamp((Age - Timeline.CollapseStart) / (Timeline.End - Timeline.CollapseStart), 0.f, 1.f));
		const FCaptureTransferRiseSample Sample = FCaptureAudio::SampleTransferRise(Age, Timeline, Defaults);
		TestEqual(FString::Printf(TEXT("旧Pitch %.2fs"), Age), Sample.Pitch, .78f + .12f * Envelop + .53f * Rise + .13f * Collapse);
		TestEqual(FString::Printf(TEXT("旧LowPass %.2fs"), Age), Sample.LowPassFrequency, 450.f + 350.f * Envelop + 2600.f * Rise - 650.f * Collapse);
		TestEqual(FString::Printf(TEXT("旧Volume %.2fs"), Age), Sample.Volume, (.12f + .23f * Envelop + .47f * Rise) * (1.f - Collapse));
	}

	FCaptureAudioSettings Custom = Defaults;
	Custom.BaseVolume = .05f;
	Custom.VolumeEnvelop = .12f;
	Custom.BasePitch = .9f;
	Custom.PitchEnvelop = .15f;
	Custom.BaseLowPass = 1000.f;
	Custom.LowPassEnvelop = 200.f;
	const FCaptureTransferRiseSample Start = FCaptureAudio::GetTransferRiseStart(Custom);
	TestEqual(TEXT("設定した開始音量"), Start.Volume, .05f, Tolerance);
	TestEqual(TEXT("設定した開始Pitch"), Start.Pitch, .9f, Tolerance);
	TestEqual(TEXT("設定した開始LowPass"), Start.LowPassFrequency, 1000.f, Tolerance);
	const FCaptureTransferRiseSample Envelop = FCaptureAudio::SampleTransferRise(Timeline.TeleportStart, Timeline, Custom);
	TestEqual(TEXT("設定した包み込み音量"), Envelop.Volume, .17f, Tolerance);
	TestEqual(TEXT("設定した包み込みPitch"), Envelop.Pitch, 1.05f, Tolerance);
	TestEqual(TEXT("設定した包み込みLowPass"), Envelop.LowPassFrequency, 1200.f, Tolerance);

	Custom.VolumeRise = -2.f;
	Custom.LowPassRise = -5000.f;
	Custom.PitchRise = -2.f;
	const FCaptureTransferRiseSample Minimum = FCaptureAudio::SampleTransferRise(Timeline.CollapseStart, Timeline, Custom);
	TestEqual(TEXT("負の音量は無音"), Minimum.Volume, 0.f);
	TestEqual(TEXT("負のLowPassは0Hz"), Minimum.LowPassFrequency, 0.f);
	TestTrue(TEXT("ピッチ倍率は正の値"), Minimum.Pitch > 0.f);
	return true;
}
#endif
