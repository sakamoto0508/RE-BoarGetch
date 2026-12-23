#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimNotify_BoarBrakeDust.h"
#include "Animation/AnimSequenceBase.h"
#include "Boar/BoarDataAsset.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"

// 切り返しの踏ん張り土煙（NS_BoarBrakeDust / AnimNotify_BoarBrakeDust）の回帰テスト。
// 見た目（量・広がり・同期）はPIEで確認する。ここでは土煙の方向の解決と、Notify・Niagara・切り返し設定のつながりだけを検証する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarBrakeDustDirectionTest, "REBoarGetch.Spec.BoarBrakeDust.Direction",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarBrakeDustDirectionTest::RunTest(const FString& Parameters)
{
	constexpr float MinSpeed = 50.0f;
	const FVector Up = FVector::UpVector;

	// 走っている間は速度の向き（減速直前の移動方向）を使い、正面（旋回で変わりうる）には引きずられない。
	const FVector Moving = UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(FVector(0, 400, 0), FVector(1, 0, 0), Up, MinSpeed);
	TestTrue(TEXT("走行中は速度の向き"), Moving.Equals(FVector(0, 1, 0), 1.0e-4f));

	// ほぼ止まっているときは正面へ戻す。縦の速度（落下・坂）は「動いている」に数えない。
	const FVector Slow = UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(FVector(10, 0, -500), FVector(0, -1, 0), Up, MinSpeed);
	TestTrue(TEXT("低速では正面"), Slow.Equals(FVector(0, -1, 0), 1.0e-4f));

	// 坂：地面の接平面に沿わせ、地面へ潜る・浮く向きにしない。
	const FVector SlopeNormal = FVector(-0.5f, 0.0f, 1.0f).GetSafeNormal();
	const FVector OnSlope = UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(FVector(400, 0, 0), FVector(1, 0, 0), SlopeNormal, MinSpeed);
	TestTrue(TEXT("坂でも単位ベクトル"), OnSlope.IsUnit(1.0e-3f));
	TestTrue(TEXT("坂の接平面上"), FMath::Abs(FVector::DotProduct(OnSlope, SlopeNormal)) < 1.0e-3f);
	TestTrue(TEXT("坂でも前方（上り）へ"), OnSlope.X > 0.0f && OnSlope.Z > 0.0f);

	// 有効な方向が無い（停止中で正面が法線と平行・法線がゼロ）ときもゼロベクトルを返さない。
	const FVector Degenerate = UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(FVector::ZeroVector, Up, Up, MinSpeed);
	TestTrue(TEXT("縮退時も単位ベクトル"), Degenerate.IsUnit(1.0e-3f));
	TestTrue(TEXT("縮退時も地面に沿う"), FMath::Abs(Degenerate.Z) < 1.0e-3f);

	const FVector NoNormal = UAnimNotify_BoarBrakeDust::ResolveBrakeDirection(FVector(0, 0, 0), FVector(1, 0, 0), FVector::ZeroVector, MinSpeed);
	TestTrue(TEXT("法線ゼロは真上とみなす"), NoNormal.Equals(FVector(1, 0, 0), 1.0e-4f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarBrakeDustAssetTest, "REBoarGetch.Spec.BoarBrakeDust.Assets",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarBrakeDustAssetTest::RunTest(const FString& Parameters)
{
	const UAnimSequenceBase* Brace = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/REBoarGetch/Animation/Boar/A_Boar_PivotBrace.A_Boar_PivotBrace"));
	const UNiagaraSystem* Dust = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/REBoarGetch/Art/VFX/Boar/NS_BoarBrakeDust.NS_BoarBrakeDust"));
	const UBoarDataAsset* BoarData = LoadObject<UBoarDataAsset>(nullptr, TEXT("/Game/REBoarGetch/DataAssets/Boar/DA_BoarDataAsset.DA_BoarDataAsset"));
	if (!TestNotNull(TEXT("踏ん張りアニメ"), Brace) || !TestNotNull(TEXT("土煙Niagara"), Dust) || !TestNotNull(TEXT("BoarのDataAsset"), BoarData))
		return false;

	// C++が毎回設定するUser Parameterが、Niagara側に同じ名前・型で公開されている（名前の食い違いは黙って無視されるため）。
	const FNiagaraUserRedirectionParameterStore& Exposed = Dust->GetExposedParameters();
	TestTrue(TEXT("User.BrakeDirection"), Exposed.FindParameterOffset(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.BrakeDirection"))) != nullptr);
	TestTrue(TEXT("User.SurfaceNormal"), Exposed.FindParameterOffset(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.SurfaceNormal"))) != nullptr);
	TestTrue(TEXT("User.Strength"), Exposed.FindParameterOffset(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Strength"))) != nullptr);
	TestTrue(TEXT("User.SpawnCount"), Exposed.FindParameterOffset(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.SpawnCount"))) != nullptr);

	const FObjectPropertyBase* DustProperty = FindFProperty<FObjectPropertyBase>(UAnimNotify_BoarBrakeDust::StaticClass(), TEXT("DustSystem"));
	if (!TestNotNull(TEXT("DustSystemプロパティ"), DustProperty))
		return false;

	// 方向はNotify発火時の速度・正面から取るため、旋回が始まる前（減速中）に発火している必要がある。
	const float DecelerateDuration = BoarData->GetSettings(EBoarArchetype::Normal).EscapeTurn.DecelerateDuration;
	TSet<FString> Feet;
	for (const FAnimNotifyEvent& Event : Brace->Notifies)
	{
		const UAnimNotify_BoarBrakeDust* Notify = Cast<UAnimNotify_BoarBrakeDust>(Event.Notify);
		if (Notify == nullptr)
			continue;

		Feet.Add(Notify->GetNotifyName_Implementation());
		TestTrue(TEXT("NS_BoarBrakeDustを出す"), DustProperty->GetObjectPropertyValue_InContainer(Notify) == Dust);
		TestTrue(FString::Printf(TEXT("%sは減速中（%.3f秒未満）に発火"), *Notify->GetNotifyName_Implementation(), DecelerateDuration),
		         Event.GetTriggerTime() < DecelerateDuration);
	}
	TestEqual(TEXT("左右の前脚に1つずつ"), Feet.Num(), 2);
	return true;
}
#endif
