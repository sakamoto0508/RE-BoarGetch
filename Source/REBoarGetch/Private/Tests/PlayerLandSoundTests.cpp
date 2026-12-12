#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/BoarPlayerCharacter.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerLandSoundTest, "REBoarGetch.Spec.PlayerLandSound",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerLandSoundTest::RunTest(const FString& Parameters)
{
	USoundWave* Land = NewObject<USoundWave>();
	USoundWave* HardLand = NewObject<USoundWave>();

	FBoarPlayerAudioSettings Audio;
	Audio.Land = Land;
	Audio.HardLand = HardLand;
	Audio.MinLandSpeed = 250.0f;
	Audio.HardLandSpeed = 1000.0f;

	// 通常の着地は落下速度で無音・Land・HardLandに分かれる。
	TestNull(TEXT("MinLandSpeed未満は鳴らさない"), ABoarPlayerCharacter::SelectLandSound(Audio, 249.0f, false));
	TestTrue(TEXT("MinLandSpeedちょうどはLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 250.0f, false) == Land);
	TestTrue(TEXT("HardLandSpeed未満はLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 999.0f, false) == Land);
	TestTrue(TEXT("HardLandSpeedちょうどはHardLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 1000.0f, false) == HardLand);

	// 空中アミの急降下からの着地は落下速度に関係なく叩き付けの音。通常の着地には使わない。
	USoundWave* Slam = NewObject<USoundWave>();
	Audio.AirNetSlamLand = Slam;
	TestTrue(TEXT("急降下の着地は遅くても叩き付けの音"), ABoarPlayerCharacter::SelectLandSound(Audio, 0.0f, true) == Slam);
	TestTrue(TEXT("急降下の着地は速くても叩き付けの音"), ABoarPlayerCharacter::SelectLandSound(Audio, 5000.0f, true) == Slam);
	TestTrue(TEXT("通常の強い着地は叩き付けの音を使わない"), ABoarPlayerCharacter::SelectLandSound(Audio, 1500.0f, false) == HardLand);

	// 叩き付けの音が未設定ならHardLandで代用する。
	Audio.AirNetSlamLand = nullptr;
	TestTrue(TEXT("叩き付け未設定の急降下の着地は遅くてもHardLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 0.0f, true) == HardLand);
	TestTrue(TEXT("叩き付け未設定の急降下の着地は速くてもHardLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 5000.0f, true) == HardLand);

	// HardLand未設定ならLandで代用する。
	Audio.HardLand = nullptr;
	TestTrue(TEXT("HardLand未設定の強い着地はLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 1500.0f, false) == Land);
	TestTrue(TEXT("HardLand未設定の急降下の着地はLand"), ABoarPlayerCharacter::SelectLandSound(Audio, 100.0f, true) == Land);

	// 両方未設定なら鳴らさない。
	Audio.Land = nullptr;
	TestNull(TEXT("音源未設定なら鳴らさない"), ABoarPlayerCharacter::SelectLandSound(Audio, 1500.0f, true));

	// 先読みの秒数は、叩き付けと通常の着地で別々に調整できる。
	Audio.LandSoundLeadTime = 0.1f;
	Audio.AirNetSlamLandLeadTime = 0.2f;
	TestEqual(TEXT("通常の着地はLandSoundLeadTime"), ABoarPlayerCharacter::SelectLandSoundLeadTime(Audio, false), 0.1f);
	TestEqual(TEXT("急降下の着地はAirNetSlamLandLeadTime"), ABoarPlayerCharacter::SelectLandSoundLeadTime(Audio, true), 0.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerLandSoundPredictionTest, "REBoarGetch.Spec.PlayerLandSoundPrediction",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerLandSoundPredictionTest::RunTest(const FString& Parameters)
{
	// 着地音の先読みに使う位置は、等加速度運動（x + v t + g t^2 / 2）で求める。
	const FVector Start(100.0f, 200.0f, 1000.0f);
	const FVector Velocity(300.0f, 0.0f, -800.0f);
	const float GravityZ = -1176.0f;
	const FVector Predicted = ABoarPlayerCharacter::PredictFallLocation(Start, Velocity, GravityZ, 0.1f);
	TestEqual(TEXT("水平は速度×時間だけ進む"), Predicted.X, 130.0, 0.01);
	TestEqual(TEXT("横方向の速度0は動かない"), Predicted.Y, 200.0, 0.01);
	TestEqual(TEXT("高さは速度と重力の分だけ下がる"), Predicted.Z, 1000.0 - 80.0 - 5.88, 0.01);
	TestEqual(TEXT("先読み0秒は現在位置"), ABoarPlayerCharacter::PredictFallLocation(Start, Velocity, GravityZ, 0.0f), Start);

	// 接地時の落下速度は、今の下向き速度に重力で増える分を足す（下向きが正）。
	TestEqual(TEXT("0秒後は今の落下速度"), ABoarPlayerCharacter::PredictImpactFallSpeed(-800.0f, GravityZ, 0.0f), 800.0f, 0.01f);
	TestEqual(TEXT("0.1秒後は重力分だけ速い"), ABoarPlayerCharacter::PredictImpactFallSpeed(-800.0f, GravityZ, 0.1f), 917.6f, 0.01f);
	TestEqual(TEXT("重力0（急降下中）は速度そのまま"), ABoarPlayerCharacter::PredictImpactFallSpeed(-1200.0f, 0.0f, 0.1f), 1200.0f, 0.01f);
	return true;
}
#endif
