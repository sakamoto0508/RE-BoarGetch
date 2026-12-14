#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Presentation/StageFlow/GameOverPresentationCurves.h"

// FGameOverPresentationCurvesはWorldもActorも使わないため、経過時間と調整値を渡して値だけを確かめる。

namespace GameOverPresentationCurvesTests
{
	constexpr float Tolerance = 1.0e-3f;
}

// ガジェットの発光と画面効果。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameOverCurvesGlowEffectsTest, "REBoarGetch.Spec.GameOverPresentationCurves.GlowEffects",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameOverCurvesGlowEffectsTest::RunTest(const FString& Parameters)
{
	using namespace GameOverPresentationCurvesTests;
	const float Rise = FGameOverPresentationCurves::GlowRiseTime;
	const float Decay = 1.f;

	TestEqual(TEXT("発光は0から立ち上がる"), FGameOverPresentationCurves::GetGadgetGlowAmount(0.f, Decay), 0.f, Tolerance);
	TestEqual(TEXT("立ち上がりの途中は半分"), FGameOverPresentationCurves::GetGadgetGlowAmount(Rise * .5f, Decay), .5f, Tolerance);
	TestEqual(TEXT("立ち上がりきって最大"), FGameOverPresentationCurves::GetGadgetGlowAmount(Rise, Decay), 1.f, Tolerance);
	TestTrue(TEXT("明滅前の減衰は単調に下がる"),
	         FGameOverPresentationCurves::GetGadgetGlowAmount(Rise + .1f, Decay)
	         > FGameOverPresentationCurves::GetGadgetGlowAmount(Rise + .3f, Decay));
	TestEqual(TEXT("減衰しきると0"), FGameOverPresentationCurves::GetGadgetGlowAmount(Rise + Decay, Decay), 0.f, Tolerance);
	TestFalse(TEXT("減衰の終わりちょうどはまだ続く"), FGameOverPresentationCurves::IsGadgetGlowFinished(Rise + Decay, Decay));
	TestTrue(TEXT("減衰の終わりを過ぎたら戻す"), FGameOverPresentationCurves::IsGadgetGlowFinished(Rise + Decay + .01f, Decay));

	// 後半の明滅: Sinが閾値を下回る時刻だけ暗くなる。明滅の始まり以降で、暗い時刻と明るい時刻の両方がある。
	bool bDimmed = false;
	bool bBright = false;
	for (float Age = Rise + Decay * .4f; Age < Rise + Decay * .6f; Age += .005f)
	{
		const float Base = FMath::Pow(1.f - (Age - Rise) / Decay, 1.6f);
		const float Amount = FGameOverPresentationCurves::GetGadgetGlowAmount(Age, Decay);
		bDimmed |= FMath::IsNearlyEqual(Amount, Base * .3f, Tolerance);
		bBright |= FMath::IsNearlyEqual(Amount, Base, Tolerance);
	}
	TestTrue(TEXT("後半は明滅で暗くなる時刻がある"), bDimmed);
	TestTrue(TEXT("後半も明滅していない時刻がある"), bBright);

	TestEqual(TEXT("HUDは開始時に不透明"), FGameOverPresentationCurves::GetHUDOpacity(0.f, .5f), 1.f, Tolerance);
	TestEqual(TEXT("HUDは途中で半分"), FGameOverPresentationCurves::GetHUDOpacity(.25f, .5f), .5f, Tolerance);
	TestEqual(TEXT("HUDは終わりで消える"), FGameOverPresentationCurves::GetHUDOpacity(1.f, .5f), 0.f, Tolerance);

	TestEqual(TEXT("フラッシュは開始時にピーク"), FGameOverPresentationCurves::GetFlashAlpha(.8f, 0.f, .2f), .8f, Tolerance);
	TestEqual(TEXT("フラッシュは2乗で素早く消える"), FGameOverPresentationCurves::GetFlashAlpha(.8f, .1f, .2f), .2f, Tolerance);
	TestEqual(TEXT("フラッシュは時間を過ぎたら0"), FGameOverPresentationCurves::GetFlashAlpha(.8f, 1.f, .2f), 0.f, Tolerance);

	TestEqual(TEXT("警告は0から"), FGameOverPresentationCurves::GetWarningAlpha(0.f, 1.f), 0.f, Tolerance);
	TestEqual(TEXT("警告は途中で半分（Ease In-Out）"), FGameOverPresentationCurves::GetWarningAlpha(.5f, 1.f), .5f, Tolerance);
	TestEqual(TEXT("警告はフェード後に最大"), FGameOverPresentationCurves::GetWarningAlpha(2.f, 1.f), 1.f, Tolerance);
	TestEqual(TEXT("暗転も同じ立ち上がり"), FGameOverPresentationCurves::GetDarkenWeight(.25f, 1.f),
	          FGameOverPresentationCurves::GetWarningAlpha(.25f, 1.f), Tolerance);

	TestEqual(TEXT("ノイズは開始時に指定の強さ"), FGameOverPresentationCurves::GetNoiseAmount(.6f, 0.f, .2f), .6f, Tolerance);
	TestEqual(TEXT("ノイズは直線で弱まる"), FGameOverPresentationCurves::GetNoiseAmount(.6f, .1f, .2f), .3f, Tolerance);
	TestEqual(TEXT("ノイズは時間を過ぎたら0"), FGameOverPresentationCurves::GetNoiseAmount(.6f, .3f, .2f), 0.f, Tolerance);
	return true;
}

// 周囲のBoarの跳ね返りとダウンカメラ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameOverCurvesKnockbackCameraTest, "REBoarGetch.Spec.GameOverPresentationCurves.KnockbackCamera",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameOverCurvesKnockbackCameraTest::RunTest(const FString& Parameters)
{
	using namespace GameOverPresentationCurvesTests;
	const FVector Player(0.0, 0.0, 0.0);
	const FVector Forward(1.0, 0.0, 0.0);
	const FVector CameraBehind(-1.0, 0.0, 0.0);

	TestTrue(TEXT("プレイヤーから離れる向き（高さは無視）"),
	         FGameOverPresentationCurves::GetKnockbackDirection(Player, FVector(0.0, 200.0, 50.0), Forward, CameraBehind)
	         .Equals(FVector(0.0, 1.0, 0.0), Tolerance));
	TestTrue(TEXT("重なっていればプレイヤーの後ろへ"),
	         FGameOverPresentationCurves::GetKnockbackDirection(Player, Player, Forward, FVector::ZeroVector)
	         .Equals(FVector(-1.0, 0.0, 0.0), Tolerance));

	// カメラ側（後ろ）にいるBoarは横へ逃がし、カメラからも少し離す。
	const FVector Side = FGameOverPresentationCurves::GetKnockbackDirection(
		Player, FVector(-200.0, 10.0, 0.0), Forward, CameraBehind);
	TestTrue(TEXT("カメラ側のBoarは横向きが主になる"), FMath::Abs(Side.Y) > FMath::Abs(Side.X));
	TestTrue(TEXT("カメラからは離れる"), Side.X > 0.0);
	TestTrue(TEXT("元いた側（+Y）へ逃がす"), Side.Y > 0.0);
	TestTrue(TEXT("水平の単位ベクトル"), FMath::IsNearlyEqual(Side.Size(), 1.0, 1.0e-3) && FMath::IsNearlyZero(Side.Z));

	const FVector Start(100.0, 0.0, 0.0);
	const FVector Offset(0.0, 300.0, 0.0);
	TestTrue(TEXT("跳ね返りの開始は元の位置"),
	         FGameOverPresentationCurves::GetKnockbackLocation(Start, Offset, 35.f, 0.f).Equals(Start, Tolerance));
	TestEqual(TEXT("途中で最も高く跳ねる"),
	          static_cast<float>(FGameOverPresentationCurves::GetKnockbackLocation(Start, Offset, 35.f, .5f).Z), 35.f, Tolerance);
	TestEqual(TEXT("途中までにEase Outで大きく進む（0.75）"),
	          static_cast<float>(FGameOverPresentationCurves::GetKnockbackLocation(Start, Offset, 35.f, .5f).Y), 225.f, Tolerance);
	TestTrue(TEXT("終わりは押し出し切って着地"),
	         FGameOverPresentationCurves::GetKnockbackLocation(Start, Offset, 35.f, 1.f).Equals(Start + Offset, Tolerance));

	const FGameOverCameraSample Begin = FGameOverPresentationCurves::SampleCamera(0.f, 1.4f, .6f, nullptr, 2.6f);
	TestEqual(TEXT("カメラ開始時は後退0"), Begin.Retreat, 0.f, Tolerance);
	TestEqual(TEXT("カメラ開始時は持ち上げ0"), Begin.Rise, 0.f, Tolerance);
	const FGameOverCameraSample Mid = FGameOverPresentationCurves::SampleCamera(.6f, 1.4f, .6f, nullptr, 2.6f);
	TestEqual(TEXT("持ち上げは後退より先に終わる"), Mid.Rise, 1.f, Tolerance);
	TestTrue(TEXT("後退はまだ途中"), Mid.Retreat > 0.f && Mid.Retreat < 1.f);
	TestEqual(TEXT("後退は時間で終わる"), FGameOverPresentationCurves::SampleCamera(2.f, 1.4f, .6f, nullptr, 2.6f).Retreat, 1.f, Tolerance);

	FGameOverCameraSample Done;
	Done.Retreat = 1.f;
	Done.Rise = 1.f;
	const FRotator Level(-10.f, 30.f, 0.f);
	const FRotator Down = FGameOverPresentationCurves::GetCameraRotation(Level, -40.f, 12.f, Done);
	TestEqual(TEXT("見下ろしへ持ち上がる"), static_cast<float>(Down.Pitch), -40.f, Tolerance);
	TestEqual(TEXT("Yawはわずかに回り込む"), static_cast<float>(Down.Yaw), 42.f, Tolerance);
	const FRotator Steep(-60.f, 0.f, 0.f);
	TestEqual(TEXT("元が更に下向きならPitchはそのまま"),
	          static_cast<float>(FGameOverPresentationCurves::GetCameraRotation(Steep, -40.f, 12.f, Done).Pitch), -60.f, Tolerance);
	return true;
}
#endif
