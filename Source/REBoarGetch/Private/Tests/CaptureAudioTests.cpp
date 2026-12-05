#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/CaptureAudio.h"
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

	const FCaptureTransferRiseSample Start = FCaptureAudio::GetTransferRiseStart();
	const FCaptureTransferRiseSample AtHit = FCaptureAudio::SampleTransferRise(0.0f, Timeline);
	TestEqual(TEXT("命中の瞬間は開始値のピッチ"), AtHit.Pitch, Start.Pitch, Tolerance);
	TestEqual(TEXT("命中の瞬間は開始値のLow Pass"), AtHit.LowPassFrequency, Start.LowPassFrequency, Tolerance);
	TestEqual(TEXT("命中の瞬間は開始値の音量"), AtHit.Volume, Start.Volume, Tolerance);

	// 包み込みの終わり（テレポート開始）：包み込みの分だけ上がり、上昇はまだ。
	const FCaptureTransferRiseSample Teleport = FCaptureAudio::SampleTransferRise(Timeline.TeleportStart, Timeline);
	TestEqual(TEXT("テレポート開始でピッチ+0.12"), Teleport.Pitch, Start.Pitch + 0.12f, Tolerance);
	TestEqual(TEXT("テレポート開始でLow Pass+350"), Teleport.LowPassFrequency, Start.LowPassFrequency + 350.0f, Tolerance);
	TestEqual(TEXT("テレポート開始で音量+0.23"), Teleport.Volume, Start.Volume + 0.23f, Tolerance);

	// 上昇の中間はSmoothStepで半分。
	const FCaptureTransferRiseSample MidRise = FCaptureAudio::SampleTransferRise(0.4f, Timeline);
	TestEqual(TEXT("上昇の中間はピッチ+0.53の半分"), MidRise.Pitch, Teleport.Pitch + 0.265f, Tolerance);

	// データ化の終わり（収束開始）：最も高く・大きい。
	const FCaptureTransferRiseSample Peak = FCaptureAudio::SampleTransferRise(Timeline.CollapseStart, Timeline);
	TestEqual(TEXT("収束開始でピッチ最大まで上昇"), Peak.Pitch, Start.Pitch + 0.12f + 0.53f, Tolerance);
	TestEqual(TEXT("収束開始で音量最大"), Peak.Volume, Start.Volume + 0.23f + 0.47f, Tolerance);

	// 捕獲確定：音量0、Low Passは閉じ気味、ピッチはさらに少し上げる。
	const FCaptureTransferRiseSample End = FCaptureAudio::SampleTransferRise(Timeline.End, Timeline);
	TestEqual(TEXT("確定で無音"), End.Volume, 0.0f, Tolerance);
	TestEqual(TEXT("確定でLow Passを650下げる"), End.LowPassFrequency, Peak.LowPassFrequency - 650.0f, Tolerance);
	TestEqual(TEXT("確定でピッチ+0.13"), End.Pitch, Peak.Pitch + 0.13f, Tolerance);
	const FCaptureTransferRiseSample After = FCaptureAudio::SampleTransferRise(5.0f, Timeline);
	TestEqual(TEXT("確定後は変わらない"), After.Pitch, End.Pitch, Tolerance);

	// 段階の長さ0（テレポート開始0など）でも値が壊れない。
	FCaptureAudioTimeline Zero;
	const FCaptureTransferRiseSample ZeroSample = FCaptureAudio::SampleTransferRise(0.0f, Zero);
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
#endif
