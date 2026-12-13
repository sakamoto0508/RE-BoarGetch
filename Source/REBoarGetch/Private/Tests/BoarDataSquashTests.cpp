#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/Transfer/BoarDataSquash.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"

// 潰れ・圧縮（消える側）と展開（現れる側）の大きさの式、決まった長さへの収め方を、値だけで確かめる。

namespace BoarDataSquashTests
{
	constexpr float Tolerance = 1.0e-4f;

	FBoarDataSquashShape MakeShape()
	{
		FBoarDataSquashShape Shape;
		Shape.SquashedHeight = .1f;
		Shape.Bulge = 1.5f;
		Shape.CompressedSize = .05f;
		Shape.CompressedGlow = 3.f;
		return Shape;
	}
}

// 消える側：元の大きさ → 縦に潰れ横に膨らむ → データの塊。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDataSquashSquashTest, "REBoarGetch.Spec.BoarDataSquash.Squash",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDataSquashSquashTest::RunTest(const FString& Parameters)
{
	using namespace BoarDataSquashTests;

	const FBoarDataSquashShape Shape = MakeShape();
	const FBoarTweenSettings Squash(.2f, EBoarEase::Linear);
	const FBoarTweenSettings Compress(.1f, EBoarEase::Linear);

	TestTrue(TEXT("潰れ始める前は元の大きさ"), FBoarDataSquashCurves::Squash(Shape, Squash, Compress, -.1f).Equals(FVector::OneVector, Tolerance));

	const FVector Half = FBoarDataSquashCurves::Squash(Shape, Squash, Compress, .1f);
	TestEqual(TEXT("潰れの半分で横は膨らみ途中"), static_cast<float>(Half.X), 1.25f, Tolerance);
	TestEqual(TEXT("潰れの半分で縦は潰れ途中"), static_cast<float>(Half.Z), .55f, Tolerance);

	const FVector Flat = FBoarDataSquashCurves::Squash(Shape, Squash, Compress, .2f);
	TestEqual(TEXT("潰れきると横はBulge"), static_cast<float>(Flat.Y), 1.5f, Tolerance);
	TestEqual(TEXT("潰れきると縦はSquashedHeight"), static_cast<float>(Flat.Z), .1f, Tolerance);

	const FVector Block = FBoarDataSquashCurves::Squash(Shape, Squash, Compress, 1.f);
	TestTrue(TEXT("圧縮しきるとデータの塊"), Block.Equals(FVector(.05f), Tolerance));

	TestEqual(TEXT("元の大きさの明るさは1"), FBoarDataSquashCurves::Glow(Shape, 0.f), 1.f, Tolerance);
	TestEqual(TEXT("データの塊の明るさはCompressedGlow"), FBoarDataSquashCurves::Glow(Shape, 2.f), 3.f, Tolerance);
	return true;
}

// 現れる側：データの塊 → 横へ広がる → 元の大きさ（Squashの逆）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDataSquashExpandTest, "REBoarGetch.Spec.BoarDataSquash.Expand",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDataSquashExpandTest::RunTest(const FString& Parameters)
{
	using namespace BoarDataSquashTests;

	const FBoarDataSquashShape Shape = MakeShape();
	const FBoarTweenSettings Decompress(.1f, EBoarEase::Linear);
	const FBoarTweenSettings Unsquash(.2f, EBoarEase::OutBack);

	TestTrue(TEXT("届く前はデータの塊"), FBoarDataSquashCurves::Expand(Shape, Decompress, Unsquash, -.1f).Equals(FVector(.05f), Tolerance));

	const FVector Flat = FBoarDataSquashCurves::Expand(Shape, Decompress, Unsquash, .1f);
	TestEqual(TEXT("広がりきると横はBulge"), static_cast<float>(Flat.X), 1.5f, Tolerance);
	TestEqual(TEXT("広がりきると縦はSquashedHeight"), static_cast<float>(Flat.Z), .1f, Tolerance);

	TestTrue(TEXT("OutBackなら途中で縦が伸びすぎる"), FBoarDataSquashCurves::Expand(Shape, Decompress, Unsquash, .25f).Z > 1.f);
	TestTrue(TEXT("終わると元の大きさ"), FBoarDataSquashCurves::Expand(Shape, Decompress, Unsquash, 1.f).Equals(FVector::OneVector, Tolerance));
	return true;
}

// 弾ける時刻が決まっている場合（Boarの捕獲）は、設定を決まった長さに収める。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarDataSquashFitTest, "REBoarGetch.Spec.BoarDataSquash.FitTo",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarDataSquashFitTest::RunTest(const FString& Parameters)
{
	using namespace BoarDataSquashTests;

	FBoarPlayerTransferDeparture D;
	D.ScanDuration = .2f;
	D.SquashDelay = 0.f;
	D.Squash.Duration = .2f;
	D.Compress.Duration = .1f;

	const FBoarPlayerTransferDeparture Long = D.FitTo(1.f);
	TestEqual(TEXT("短い設定は長さちょうどに収まる"), Long.GetTotalDuration(), 1.f, Tolerance);
	TestEqual(TEXT("余りは潰れ始めるまでの間に足す"), Long.SquashDelay, .5f, Tolerance);
	TestEqual(TEXT("潰れの長さは変えない"), Long.Squash.Duration, .2f, Tolerance);

	const FBoarPlayerTransferDeparture Short = D.FitTo(.25f);
	TestEqual(TEXT("長い設定も長さちょうどに収まる"), Short.GetTotalDuration(), .25f, Tolerance);
	TestEqual(TEXT("区間の比率は保つ"), Short.Squash.Duration / Short.Compress.Duration, 2.f, Tolerance);

	TestEqual(TEXT("負の長さは0に丸める"), D.FitTo(-1.f).GetTotalDuration(), 0.f, Tolerance);
	return true;
}

#endif
