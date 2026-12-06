#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Cage/CageStatePresentationTimeline.h"

// FCageStatePresentationTimelineはWorldもActorも使わないため、破壊からの経過・復旧Timerの残り・時間倍率を渡して演出量だけを確かめる。
// 時間配分は既定値（電気0.15秒／Burst 0.25秒／消失0.6秒、再構築は復旧の0.8秒前・ホログラム0.6秒前・組み上がり0.1秒前）。

namespace CageStatePresentationTimelineTests
{
	constexpr float Tolerance = 1.0e-3f;

	/** 復旧Timerがまだ無い（破壊の通知直後）ことを表す残り時間。 */
	constexpr float NoTimer = -1.f;
}

// 破壊側：電気が走り、Burstの後に柵が上から消え、消え切ったら警告灯だけが残る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCageStateTimelineBreakTest, "REBoarGetch.Spec.CageStatePresentationTimeline.Break",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCageStateTimelineBreakTest::RunTest(const FString& Parameters)
{
	using namespace CageStatePresentationTimelineTests;
	const FCageStatePresentationTimings T;

	const FCageStatePresentationFrame Start = FCageStatePresentationTimeline::Evaluate(T, 0.f, NoTimer, 1.f);
	TestEqual(TEXT("破壊の瞬間は柵が全部残る"), Start.FrameRemain, 1.f, Tolerance);
	TestEqual(TEXT("電気は0から走り始める"), Start.ShortCircuit, 0.f, Tolerance);
	TestEqual(TEXT("警告灯はまだ点かない"), Start.Warning, 0.f, Tolerance);

	const FCageStatePresentationFrame Run = FCageStatePresentationTimeline::Evaluate(T, .075f, NoTimer, 1.f);
	TestEqual(TEXT("電気の走り途中"), Run.ShortCircuit, .5f, Tolerance);

	const FCageStatePresentationFrame Burst = FCageStatePresentationTimeline::Evaluate(T, .2f, NoTimer, 1.f);
	TestEqual(TEXT("Burst中は電気が最大"), Burst.ShortCircuit, 1.f, Tolerance);
	TestEqual(TEXT("Burst中はまだ消えない"), Burst.FrameRemain, 1.f, Tolerance);
	TestEqual(TEXT("Burst中は切断線なし"), Burst.CutEdge, 0.f, Tolerance);

	const FCageStatePresentationFrame Mid = FCageStatePresentationTimeline::Evaluate(T, .425f, NoTimer, 1.f);
	TestEqual(TEXT("消失の途中は半分残る"), Mid.FrameRemain, .5f, Tolerance);
	TestEqual(TEXT("消失中は切断線を出す"), Mid.CutEdge, 1.f, Tolerance);
	TestEqual(TEXT("電気は消失に合わせて弱まる"), Mid.ShortCircuit, .5f, Tolerance);
	TestEqual(TEXT("消灯は消失に合わせて進む"), Mid.Disabled, .5f, Tolerance);

	const FCageStatePresentationFrame Done = FCageStatePresentationTimeline::Evaluate(T, .6f, NoTimer, 1.f);
	TestEqual(TEXT("消失の終わりで台座だけ"), Done.FrameRemain, 0.f, Tolerance);
	TestEqual(TEXT("消え切ったら切断線なし"), Done.CutEdge, 0.f, Tolerance);
	TestEqual(TEXT("消え切ったら電気なし（常時Particleを残さない）"), Done.ShortCircuit, 0.f, Tolerance);
	TestEqual(TEXT("消え切ったら完全に消灯"), Done.Disabled, 1.f, Tolerance);
	TestEqual(TEXT("機能停止中は警告灯"), Done.Warning, 1.f, Tolerance);

	const FCageStatePresentationFrame Idle = FCageStatePresentationTimeline::Evaluate(T, 3.f, 5.f, 1.f);
	TestFalse(TEXT("復旧まで遠い間は再構築しない"), Idle.bReconstructing);
	TestEqual(TEXT("機能停止が続く"), Idle.Warning, 1.f, Tolerance);
	return true;
}

// 再構築側：復旧Timerの残りだけで進み、台座の再起動→ホログラム→下から実体化→復旧の順になる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCageStateTimelineReconstructTest, "REBoarGetch.Spec.CageStatePresentationTimeline.Reconstruct",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCageStateTimelineReconstructTest::RunTest(const FString& Parameters)
{
	using namespace CageStatePresentationTimelineTests;
	const FCageStatePresentationTimings T;
	const float Elapsed = 9.f;

	TestFalse(TEXT("復旧0.8秒前より前は再構築しない"), FCageStatePresentationTimeline::Evaluate(T, Elapsed, .9f, 1.f).bReconstructing);

	const FCageStatePresentationFrame Boot = FCageStatePresentationTimeline::Evaluate(T, Elapsed, .8f, 1.f);
	TestTrue(TEXT("復旧0.8秒前で再構築開始"), Boot.bReconstructing);
	TestEqual(TEXT("再起動は0から"), Boot.Reboot, 0.f, Tolerance);
	TestEqual(TEXT("再構築中は警告灯を消す"), Boot.Warning, 0.f, Tolerance);
	TestEqual(TEXT("ホログラムはまだ出ない"), Boot.Hologram, 0.f, Tolerance);
	TestEqual(TEXT("実体はまだ台座だけ"), Boot.FrameRemain, 0.f, Tolerance);

	const FCageStatePresentationFrame Booting = FCageStatePresentationTimeline::Evaluate(T, Elapsed, .7f, 1.f);
	TestEqual(TEXT("再起動の途中"), Booting.Reboot, .5f, Tolerance);
	TestEqual(TEXT("再起動に合わせて点灯"), Booting.Disabled, .5f, Tolerance);

	const FCageStatePresentationFrame Holo = FCageStatePresentationTimeline::Evaluate(T, Elapsed, .55f, 1.f);
	TestEqual(TEXT("ホログラムがフェードイン中"), Holo.Hologram, .5f, Tolerance);
	TestEqual(TEXT("実体化ラインが下から上がり始める"), Holo.FrameRemain, .1f, Tolerance);
	TestEqual(TEXT("実体化中は切断線を出す"), Holo.CutEdge, 1.f, Tolerance);

	const FCageStatePresentationFrame Half = FCageStatePresentationTimeline::Evaluate(T, Elapsed, .35f, 1.f);
	TestEqual(TEXT("実体化が半分"), Half.FrameRemain, .5f, Tolerance);

	const FCageStatePresentationFrame Built = FCageStatePresentationTimeline::Evaluate(T, Elapsed, .1f, 1.f);
	TestEqual(TEXT("復旧0.1秒前で組み上がる"), Built.FrameRemain, 1.f, Tolerance);
	TestEqual(TEXT("組み上がったら切断線なし"), Built.CutEdge, 0.f, Tolerance);

	// Pause・Stage停止ではTimerの残りが止まるので、経過時間が進んでも再構築は同じ位置で止まる。
	const FCageStatePresentationFrame Frozen = FCageStatePresentationTimeline::Evaluate(T, Elapsed + 60.f, .35f, 1.f);
	TestEqual(TEXT("Timerが止まれば実体化も止まる"), Frozen.FrameRemain, Half.FrameRemain, Tolerance);
	TestEqual(TEXT("Timerが止まればホログラムも止まる"), Frozen.Hologram, Half.Hologram, Tolerance);
	return true;
}

// 復旧待ちが短いときは、破壊→再構築の順を保ったまま全体を縮める。0秒なら演出を省く。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCageStateTimelineShortDelayTest, "REBoarGetch.Spec.CageStatePresentationTimeline.ShortDelay",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCageStateTimelineShortDelayTest::RunTest(const FString& Parameters)
{
	using namespace CageStatePresentationTimelineTests;
	const FCageStatePresentationTimings T;

	TestEqual(TEXT("十分長い待ちは等倍"), FCageStatePresentationTimeline::ComputeTimeScale(T, 10.f), 1.f, Tolerance);
	TestEqual(TEXT("消失0.6秒＋再構築0.8秒に満たない待ちは縮める"), FCageStatePresentationTimeline::ComputeTimeScale(T, .7f), .5f, Tolerance);
	TestEqual(TEXT("待ち0秒は演出を省く"), FCageStatePresentationTimeline::ComputeTimeScale(T, 0.f), 0.f, Tolerance);
	TestEqual(TEXT("負の待ちも演出を省く"), FCageStatePresentationTimeline::ComputeTimeScale(T, -1.f), 0.f, Tolerance);

	// 待ち0.7秒（倍率0.5）：消失は0.3秒で終わり、再構築は復旧の0.4秒前（＝破壊から0.3秒）から始まって重ならない。
	const float Scale = .5f;
	const FCageStatePresentationFrame Broken = FCageStatePresentationTimeline::Evaluate(T, .3f, .41f, Scale);
	TestFalse(TEXT("縮めても消失の終わりまでは再構築しない"), Broken.bReconstructing);
	TestEqual(TEXT("縮めた消失が終わる"), Broken.FrameRemain, 0.f, Tolerance);
	const FCageStatePresentationFrame Rebuild = FCageStatePresentationTimeline::Evaluate(T, .3f, .4f, Scale);
	TestTrue(TEXT("縮めた再構築が始まる"), Rebuild.bReconstructing);

	// 倍率0（待ち0秒）では即座に機能停止の見た目になる（直後にACageの復旧通知で通常の見た目へ戻る）。
	const FCageStatePresentationFrame Instant = FCageStatePresentationTimeline::Evaluate(T, 0.f, NoTimer, 0.f);
	TestEqual(TEXT("倍率0は即座に消える"), Instant.FrameRemain, 0.f, Tolerance);
	TestEqual(TEXT("倍率0は電気を出さない"), Instant.ShortCircuit, 0.f, Tolerance);
	return true;
}
#endif
