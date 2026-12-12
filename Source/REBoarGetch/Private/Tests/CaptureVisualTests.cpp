#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Component/CapturePresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Presentation/CaptureVisual.h"

// FCaptureVisualはWorldもActorも使わないため、経過時間と調整値を渡して見た目のカーブだけを確かめる。

namespace CaptureVisualTests
{
	constexpr float Tolerance = 1.0e-3f;

	FCaptureVisualTimeline MakeTimeline()
	{
		FCaptureVisualTimeline Timeline;
		Timeline.DataStart = 0.4f;
		Timeline.DissolveDuration = 0.5f;
		Timeline.FinishDuration = 0.25f;
		return Timeline;
	}

	FCaptureGlowSettings MakeGlow()
	{
		FCaptureGlowSettings Settings;
		Settings.StartColor = FLinearColor(0.f, 0.5f, 1.f);
		Settings.PeakColor = FLinearColor(0.f, 1.f, 1.f);
		Settings.HitFlashDuration = 0.1f;
		Settings.HitFlashColor = FLinearColor::White;
		Settings.HitFlashGlowAmount = 2.f;
		return Settings;
	}
}

// 発光と捕獲リング。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureVisualGlowRingTest, "REBoarGetch.Spec.CaptureVisual.GlowRing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureVisualGlowRingTest::RunTest(const FString& Parameters)
{
	using namespace CaptureVisualTests;
	const FCaptureVisualTimeline Timeline = MakeTimeline();
	const FCaptureGlowSettings Glow = MakeGlow();

	TestEqual(TEXT("確定はデータ化開始+Dissolve+転送完了"), Timeline.GetTotal(), 1.15f, Tolerance);

	const FCaptureGlowSample Hit = FCaptureVisual::SampleGlow(0.f, Timeline, Glow);
	TestEqual(TEXT("命中の瞬間はフラッシュの強さ"), Hit.Amount, 2.f, Tolerance);
	TestTrue(TEXT("命中の瞬間はフラッシュの色"), Hit.Color.Equals(FLinearColor::White));

	FCaptureGlowSettings NoFlash = Glow;
	NoFlash.HitFlashDuration = 0.f;
	const FCaptureGlowSample Plain = FCaptureVisual::SampleGlow(0.f, Timeline, NoFlash);
	TestEqual(TEXT("フラッシュなしは控えめな発光から"), Plain.Amount, 0.15f, Tolerance);
	TestTrue(TEXT("フラッシュなしは開始色"), Plain.Color.Equals(Glow.StartColor));

	const FCaptureGlowSample Peak = FCaptureVisual::SampleGlow(Timeline.DataStart, Timeline, Glow);
	TestEqual(TEXT("データ化開始で最大の発光"), Peak.Amount, 1.f, Tolerance);
	TestTrue(TEXT("データ化開始で最大の色"), Peak.Color.Equals(Glow.PeakColor));

	// リング：広がってから、転送完了に向けて薄くなる。
	const FCaptureRingSample Spawned = FCaptureVisual::SampleRing(0.f, Timeline);
	TestEqual(TEXT("出現時は小さい"), Spawned.ScaleMultiplier, 0.45f, Tolerance);
	TestEqual(TEXT("転送完了前は不透明"), Spawned.Alpha, 0.8f, Tolerance);
	const FCaptureRingSample Expanded = FCaptureVisual::SampleRing(0.5f, Timeline);
	TestEqual(TEXT("広がりきる"), Expanded.ScaleMultiplier, 1.25f, Tolerance);
	TestEqual(TEXT("転送完了の途中で半分の不透明度"),
	          FCaptureVisual::SampleRing(Timeline.GetTotal() - 0.125f, Timeline).Alpha, 0.4f, Tolerance);
	TestEqual(TEXT("確定で見えなくなる"), FCaptureVisual::SampleRing(Timeline.GetTotal(), Timeline).Alpha, 0.f, Tolerance);

	// Cage受信リング：広がりながら薄くなる。
	const FCaptureRingSample Start = FCaptureVisual::SampleReception(0.f, 0.6f);
	TestEqual(TEXT("受信の開始は不透明"), Start.Alpha, FCaptureVisual::ReceptionAlpha, Tolerance);
	TestEqual(TEXT("受信の開始は小さい"), Start.ScaleMultiplier, 0.3f, Tolerance);
	const FCaptureRingSample End = FCaptureVisual::SampleReception(0.6f, 0.6f);
	TestEqual(TEXT("受信の終わりは見えない"), End.Alpha, 0.f, Tolerance);
	TestEqual(TEXT("受信の終わりは広がりきる"), End.ScaleMultiplier, 0.85f, Tolerance);
	return true;
}

// データ化とテレポート光。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureVisualDataTeleportTest, "REBoarGetch.Spec.CaptureVisual.DataTeleport",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureVisualDataTeleportTest::RunTest(const FString& Parameters)
{
	using namespace CaptureVisualTests;
	const FCaptureVisualTimeline Timeline = MakeTimeline();

	const FCaptureDataSample Begin = FCaptureVisual::SampleData(0.f, Timeline, 0.35f);
	TestEqual(TEXT("データ化の開始は消えていない"), Begin.DissolveProgress, 0.f, Tolerance);
	TestEqual(TEXT("データ化の開始は強く光る"), Begin.GlowAmount, 1.45f, Tolerance);
	TestEqual(TEXT("データ化の開始は上昇しない"), Begin.RiseProgress, 0.f, Tolerance);
	TestEqual(TEXT("データ化の開始は元の幅"), Begin.WidthScale, 1.f, Tolerance);

	const FCaptureDataSample Dissolved = FCaptureVisual::SampleData(Timeline.DissolveDuration, Timeline, 0.35f);
	TestEqual(TEXT("Dissolveの終わりで0.84"), Dissolved.DissolveProgress, 0.84f, Tolerance);
	TestEqual(TEXT("Dissolveの終わりで発光は1"), Dissolved.GlowAmount, 1.f, Tolerance);

	const FCaptureDataSample Finished = FCaptureVisual::SampleData(Timeline.DissolveDuration + Timeline.FinishDuration, Timeline, 0.35f);
	TestTrue(TEXT("転送完了で1を超えて完全に消える"), Finished.DissolveProgress > 1.f);
	TestEqual(TEXT("転送完了で上昇しきる"), Finished.RiseProgress, 1.f, Tolerance);
	TestEqual(TEXT("転送完了で細くなる"), Finished.WidthScale, 0.35f, Tolerance);

	// テレポート光：データ化の少し前に出し、捕獲確定までの時間をVFXへ渡す。
	TestEqual(TEXT("データ化の少し前に出す"), FCaptureVisual::GetTeleportStart(Timeline, 0.3f), 0.1f, Tolerance);
	TestEqual(TEXT("先行時間が長くても0より前にしない"), FCaptureVisual::GetTeleportStart(Timeline, 1.f), 0.f);
	TestEqual(TEXT("確定までの時間"), FCaptureVisual::GetTeleportCommitTime(Timeline, 0.1f), 1.05f, Tolerance);
	TestEqual(TEXT("確定までの時間には下限がある"), FCaptureVisual::GetTeleportCommitTime(Timeline, 5.f), 0.05f, Tolerance);

	const FVector Capture(10.0, 20.0, 30.0);
	const FCaptureTeleportShape Fallback = FCaptureVisual::GetTeleportShape(Capture, nullptr);
	TestTrue(TEXT("Meshが無ければ捕獲位置"), Fallback.Foot.Equals(Capture));
	TestEqual(TEXT("Meshが無ければ既定の半径"), Fallback.Radius, 60.f, Tolerance);

	const TPair<FVector, FVector> Bounds(FVector(0.0, 0.0, 50.0), FVector(40.0, 70.0, 50.0));
	const FCaptureTeleportShape Shape = FCaptureVisual::GetTeleportShape(Capture, &Bounds);
	TestTrue(TEXT("足元はBoundsの底"), Shape.Foot.Equals(FVector::ZeroVector));
	TestEqual(TEXT("半径は横の大きい方"), Shape.Radius, 70.f, Tolerance);
	TestEqual(TEXT("高さはBoundsの高さ"), Shape.Height, 100.f, Tolerance);

	const TPair<FVector, FVector> Tiny(FVector::ZeroVector, FVector(1.0, 1.0, 1.0));
	const FCaptureTeleportShape Small = FCaptureVisual::GetTeleportShape(Capture, &Tiny);
	TestEqual(TEXT("小さすぎる半径は下限まで"), Small.Radius, 20.f, Tolerance);
	TestEqual(TEXT("小さすぎる高さは下限まで"), Small.Height, 30.f, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureVisualRestoreTest, "REBoarGetch.Spec.CaptureVisual.TargetRestore",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCaptureVisualRestoreTest::RunTest(const FString& Parameters)
{
	auto* FirstMesh = NewObject<USkeletalMeshComponent>();
	auto* SecondMesh = NewObject<USkeletalMeshComponent>();
	FirstMesh->SetVisibility(false);
	SecondMesh->SetVisibility(false);

	FCaptureVisualTarget First;
	First.Mesh = FirstMesh;
	FCaptureVisualTarget Second;
	Second.Mesh = SecondMesh;

	TestTrue(TEXT("最初の対象を復元する"), First.RestoreVisuals());
	TestTrue(TEXT("元メッシュを表示する"), FirstMesh->IsVisible());
	TestFalse(TEXT("もう一方の対象は変更しない"), SecondMesh->IsVisible());
	FirstMesh->SetVisibility(false);
	TestFalse(TEXT("同じ対象を再度復元しない"), First.RestoreVisuals());
	TestFalse(TEXT("復元後の表示変更を保持する"), FirstMesh->IsVisible());
	TestTrue(TEXT("もう一方の対象も個別に復元できる"), Second.RestoreVisuals());
	TestTrue(TEXT("もう一方の元メッシュを表示する"), SecondMesh->IsVisible());

	FCaptureVisualTarget Missing;
	TestTrue(TEXT("元メッシュが無効でも後片付けできる"), Missing.RestoreVisuals());
	return true;
}

#endif
