#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Core/ACFCameraTestUtils.h"
#include "ACFCameraDirector.h"
#include "ACFCameraPreset.h"
#include "ACFCameraZoneComponent.h"
#include "ACFCameraZoneRequests.h"
#include "Components/SceneComponent.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

/**
 * ゾーンの上のカメラ（Lock-On、フィニッシャー、Sequencer のカメラ）からゾーンのカメラへ戻るテスト（README のカメラゾーンの章）。
 * 単独の Director で、毎フレーム、カメラの評価の前にゾーンを更新する（ゲームと同じ）。ゾーンに渡す視点は画面の姿勢（最後の評価。
 * Sequencer が画面を握っている間はそのカメラ）。回転の連続性は、続く2つの姿勢の間の角度としてフレームごとに測る。
 */
namespace ACFZoneReturnTests
{
	inline double Angle(const FRotator& A, const FRotator& B) { return FMath::RadiansToDegrees(A.Quaternion().AngularDistance(B.Quaternion())); }

	struct FRig
	{
		TStrongObjectPtr<UACFCameraDirector> Director;
		TStrongObjectPtr<USceneComponent> Target;
		TArray<TStrongObjectPtr<UObject>> Keep;
		FACFCameraZoneRequestState State;
		ACFTests::FFrameDriver Driver;
		FACFCameraEvaluationResult Last;
		float Dt = 1.f / 60.f;
		double Time = 100.0;
		int32 ControlRotationSets = 0;
		/** Driver が出力をバイパスして評価している間、画面に出ている Sequencer のカメラ。 */
		FRotator ExternalView = FRotator::ZeroRotator;
		/** ResetSteps からのフレームの間の回転の変化の最大（degree）と、それが起きたフレーム。 */
		double MaxStep = 0.0;
		int32 MaxStepFrame = 0;
		int32 Frames = 0;

		explicit FRig(float InDt = 1.f / 60.f) : Dt(InDt)
		{
			Director.Reset(NewObject<UACFCameraDirector>());
			Target.Reset(NewObject<USceneComponent>(GetTransientPackage(), NAME_None, RF_Transient));
			Target->SetMobility(EComponentMobility::Movable);
			Target->SetWorldLocation(FVector(0.0, 0.0, 100.0));
			Driver.Upstream.Location = FVector(0.0, 0.0, 500.0);
			Driver.Upstream.FieldOfView = 90.f;
			Driver.bHasControlRotation = true;
			Driver.ControlRotation = FRotator(-15.0, 0.0, 0.0);
		}

		UACFCameraPreset* Orbit(float InitialYaw, EACFCameraOrbitInputSource Source = EACFCameraOrbitInputSource::CameraInput)
		{
			UACFCameraPreset* Preset = NewObject<UACFCameraPreset>(GetTransientPackage(), NAME_None, RF_Transient);
			Preset->DefaultBlendIn = FACFCameraBlendSettings::MakeCut();
			Preset->DefaultBlendOut = FACFCameraBlendSettings::MakeCut();
			UACFCameraNode_OrbitalFollow* Node = NewObject<UACFCameraNode_OrbitalFollow>(Preset);
			Node->Distance = 400.f;
			Node->PivotOffset = FVector::ZeroVector;
			Node->InputSource = Source;
			Node->InitialRotation = EACFCameraOrbitInitialRotation::Fixed;
			Node->InitialYaw = InitialYaw;
			Node->InitialPitch = -15.f;
			Node->bEnableMovementAssistance = false;
			Node->bRecenterWhenIdle = false;
			Preset->Nodes.Add(Node);
			Keep.Emplace(Preset);
			return Preset;
		}

		UACFCameraZoneComponent* Zone(UACFCameraPreset* Preset, float BlendIn, EACFCameraZoneRotationHandoff Enter)
		{
			UACFCameraZoneComponent* Zone = NewObject<UACFCameraZoneComponent>(GetTransientPackage(), NAME_None, RF_Transient);
			Zone->Preset = Preset;
			Zone->bOverrideBlendIn = true;
			Zone->BlendIn = BlendIn > 0.f ? ACFTests::Linear(BlendIn) : FACFCameraBlendSettings::MakeCut();
			Zone->bOverrideBlendOut = true;
			Zone->BlendOut = ACFTests::Linear(0.4f);
			Zone->EnterRotation = Enter;
			Keep.Emplace(Zone);
			return Zone;
		}

		FACFCameraRequestHandle Game(UACFCameraPreset* Preset, int32 Priority, const FACFCameraBlendSettings* BlendIn = nullptr)
		{
			FACFCameraRequestParams Params;
			Params.Priority = Priority;
			Params.FollowTarget.Component = Target.Get();
			if (BlendIn)
			{
				Params.bOverrideBlendIn = true;
				Params.BlendIn = *BlendIn;
			}
			return Director->AddRequest(Preset, Params);
		}

		/** 画面の視点: バイパス中は Sequencer のカメラ、それ以外は最後の ACF の姿勢。 */
		FRotator View() const { return Driver.bOutputBypassed ? ExternalView : Last.Pose.Rotation; }

		EACFCameraZoneRequestEvent Update(UACFCameraZoneComponent* Selected, bool bCut = false)
		{
			FACFCameraZoneRequestContext C;
			C.Director = Director.Get();
			C.FollowTarget.Component = Target.Get();
			C.bHasViewRotation = Last.FrameNumber != 0;
			C.ViewRotation = View();
			C.SetControlRotation = [this](const FRotator& Rotation) { Driver.ControlRotation = Rotation; ++ControlRotationSets; };
			C.Time = Time;
			C.bCut = bCut;
			return State.Update(C, Selected);
		}

		void Step()
		{
			const FRotator Before = View();
			const bool bHadFrame = Last.FrameNumber != 0;
			Time += Dt;
			Last = Driver.Step(Director.Get(), Dt);
			++Frames;
			const double Change = bHadFrame ? Angle(Before, View()) : 0.0;
			if (Change > MaxStep)
			{
				MaxStep = Change;
				MaxStepFrame = Frames;
			}
		}

		void Run(UACFCameraZoneComponent* Selected, float Seconds)
		{
			const int32 N = FMath::RoundToInt(Seconds / Dt);
			for (int32 I = 0; I < N; ++I)
			{
				Update(Selected);
				Step();
			}
		}

		void ResetSteps() { MaxStep = 0.0; MaxStepFrame = 0; }
	};

	/** TotalDegrees を Seconds で線形にブレンドするとき、Dt の1フレームに進んでよい最大の歩幅（5% + 0.05 度の余裕）。 */
	inline double StepBound(double TotalDegrees, float Seconds, float Dt) { return TotalDegrees * Dt / Seconds * 1.05 + 0.05; }
}

// ゾーン A、Lock-On、Lock-On の下でプレイヤーがゾーン B へ動き、Lock-On が終わる: Keep View のゾーン B（一度も表示されていない）は
// Lock-On が見ていたところに、回転なしで現れる。Use Camera Setting の B は、1回のなめらかなブレンドで自分の回転へ回る。
// 30 / 60 / 120 fps で同じ結果。Lock-On 自身の回転は変わらない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnLockOnTest, "ActionCameraFramework.Zone.Return.LockOnToAnotherZone", ACFTests::Flags)
bool FACFZoneReturnLockOnTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	for (const int32 Fps : { 30, 60, 120 })
	{
		for (const EACFCameraZoneRotationHandoff Enter : { EACFCameraZoneRotationHandoff::KeepView, EACFCameraZoneRotationHandoff::UseCameraSetting })
		{
			const bool bKeep = Enter == EACFCameraZoneRotationHandoff::KeepView;
			const FString Case = FString::Printf(TEXT("%d fps, %s"), Fps, bKeep ? TEXT("Keep View") : TEXT("Use Camera Setting"));
			FRig R(1.f / Fps);
			R.Game(R.Orbit(0.f), 0);
			UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::UseCameraSetting);
			UACFCameraZoneComponent* B = R.Zone(R.Orbit(90.f), 0.3f, Enter);
			R.Run(A, 0.5f);
			const FACFCameraRequestHandle LockOn = R.Game(R.Orbit(150.f), 10);
			R.Run(A, 0.3f);
			const FRotator LockOnView = R.Last.Pose.Rotation;
			TestTrue(FString::Printf(TEXT("%s: Lock-On at yaw 150"), *Case), FMath::Abs(FRotator::NormalizeAxis(LockOnView.Yaw - 150.0)) < 0.5);
			R.Run(B, 0.3f); // Lock-On の下で B へ動いた
			TestTrue(FString::Printf(TEXT("%s: the Lock-On untouched"), *Case), Angle(R.Last.Pose.Rotation, LockOnView) < 0.01);
			TestEqual(FString::Printf(TEXT("%s: B follows the view while hidden only with Keep View"), *Case), R.State.IsTrackingView(), bKeep);
			// ゲームが 0.4 秒の戻りブレンドで Lock-On を終える。
			const FACFCameraBlendSettings Return = ACFTests::Linear(0.4f);
			R.Director->RemoveRequest(LockOn, &Return, /*bOverrideAnyReturn*/ true);
			R.ResetSteps();
			R.Run(B, 0.6f);
			const FRotator Final = R.Last.Pose.Rotation;
			TestTrue(FString::Printf(TEXT("%s: B in control"), *Case), R.Last.ActiveRequest == R.State.GetHandle());
			TestFalse(FString::Printf(TEXT("%s: tracking ended once shown"), *Case), R.State.IsTrackingView());
			const double Expected = bKeep ? 150.0 : 90.0;
			TestTrue(FString::Printf(TEXT("%s: B's yaw %.2f == %.0f"), *Case, Final.Yaw, Expected), FMath::Abs(FRotator::NormalizeAxis(Final.Yaw - Expected)) < 0.5);
			const double Bound = StepBound(Angle(LockOnView, Final), 0.4f, R.Dt);
			TestTrue(FString::Printf(TEXT("%s: largest frame step %.3f deg (frame %d) <= %.3f (one linear blend, no jump at its start or end)"), *Case, R.MaxStep, R.MaxStepFrame, Bound), R.MaxStep <= Bound);
			R.ResetSteps();
			R.Run(B, 0.2f);
			TestTrue(FString::Printf(TEXT("%s: still after the blend (%.4f deg)"), *Case, R.MaxStep), R.MaxStep < 0.01);
			TestEqual(FString::Printf(TEXT("%s: no control rotation change"), *Case), R.ControlRotationSets, 0);
		}
	}
	return true;
}

// 同じフレームに Lock-On が終わりゾーンが変わる（両方の順で）: Lock-On から B への1回のブレンド（A は画面に戻らない）、B は Lock-On の
// 視点（Keep View）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnSameFrameTest, "ActionCameraFramework.Zone.Return.SameFrameReleaseAndZoneChange", ACFTests::Flags)
bool FACFZoneReturnSameFrameTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	for (const bool bReleaseFirst : { true, false })
	{
		const TCHAR* Case = bReleaseFirst ? TEXT("Lock-On released before the zone update") : TEXT("Lock-On released after the zone update");
		FRig R;
		R.Game(R.Orbit(0.f), 0);
		UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		UACFCameraZoneComponent* B = R.Zone(R.Orbit(90.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		R.Run(A, 0.5f);
		const FACFCameraRequestHandle LockOn = R.Game(R.Orbit(150.f), 10);
		R.Run(A, 0.3f);
		const FRotator LockOnView = R.Last.Pose.Rotation;
		const FACFCameraBlendSettings Return = ACFTests::Linear(0.4f);
		if (bReleaseFirst)
		{
			R.Director->RemoveRequest(LockOn, &Return, true);
			R.Update(B);
		}
		else
		{
			R.Update(B);
			R.Director->RemoveRequest(LockOn, &Return, true);
		}
		R.ResetSteps();
		R.Step();
		TestTrue(FString::Printf(TEXT("%s: B active at once (A never back)"), Case), R.Last.ActiveRequest == R.State.GetHandle());
		R.Run(B, 0.6f);
		TestTrue(FString::Printf(TEXT("%s: B at the Lock-On's yaw (%.2f)"), Case, R.Last.Pose.Rotation.Yaw), Angle(R.Last.Pose.Rotation, LockOnView) < 0.5);
		TestTrue(FString::Printf(TEXT("%s: no rotation step (%.4f deg)"), Case, R.MaxStep), R.MaxStep < 0.05);
	}
	return true;
}

// ゾーンが変わる間の（自分の Return Blend を持つ）フィニッシャー: フィニッシャーがカメラ更新の中で（そのフレームのゾーンの更新の後で）
// 終わっても、新しい Keep View のゾーンはフィニッシャーの視点に現れる。30 / 60 / 120 fps。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnFinisherTest, "ActionCameraFramework.Zone.Return.FinisherToAnotherZone", ACFTests::Flags)
bool FACFZoneReturnFinisherTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	for (const int32 Fps : { 30, 60, 120 })
	{
		FRig R(1.f / Fps);
		R.Game(R.Orbit(0.f), 0);
		UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		UACFCameraZoneComponent* B = R.Zone(R.Orbit(90.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		UACFCameraPreset* FinisherPreset = ACFTests::MakeFixedPreset(FVector(0.0, -1000.0, 300.0), 60.f); // 回転 (-10, 45)
		R.Keep.Emplace(FinisherPreset);
		R.Run(A, 0.5f);
		const FACFCameraSequenceHandle Finisher = R.Director->PlayFinisherPreset(FinisherPreset, nullptr, nullptr, 0.5f, FACFCameraBlendSettings::MakeCut(), ACFTests::Linear(0.3f), 1000);
		R.Run(A, 0.2f);
		const FRotator FinisherView = R.Last.Pose.Rotation;
		R.Run(B, 0.1f);
		TestTrue(FString::Printf(TEXT("%d fps: finisher still playing"), Fps), R.Director->IsSequencePlaying(Finisher));
		R.ResetSteps();
		int32 Guard = 0;
		while (R.Director->IsSequencePlaying(Finisher) && Guard++ < 4 * Fps)
		{
			R.Run(B, R.Dt);
		}
		R.Run(B, 0.5f);
		const FRotator Final = R.Last.Pose.Rotation;
		TestTrue(FString::Printf(TEXT("%d fps: B in control"), Fps), R.Last.ActiveRequest == R.State.GetHandle());
		TestTrue(FString::Printf(TEXT("%d fps: B at the finisher's view (%s == %s)"), Fps, *Final.ToCompactString(), *FinisherView.ToCompactString()), Angle(Final, FinisherView) < 0.5);
		TestTrue(FString::Printf(TEXT("%d fps: no rotation step (%.4f deg)"), Fps, R.MaxStep), R.MaxStep < 0.05);
	}
	return true;
}

// Sequencer のカメラが画面を握り（出力をバイパス）、ACF がその最後の姿勢からブレンドで戻る（Blend From Pose。Sequencer との連携が
// すること）: シーケンスの前に表示されたゾーンは自分の回転で戻る（Sequencer の「Keep」の方針。変わらない）。シーケンスの間に入った
// Keep View のゾーンは、Sequencer のカメラの回転に現れる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnSequencerTest, "ActionCameraFramework.Zone.Return.SequencerToZone", ACFTests::Flags)
bool FACFZoneReturnSequencerTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	for (const bool bNewZone : { false, true })
	{
		const TCHAR* Case = bNewZone ? TEXT("zone entered during the sequence") : TEXT("same zone as before the sequence");
		FRig R;
		R.Game(R.Orbit(0.f), 0);
		UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		UACFCameraZoneComponent* B = R.Zone(R.Orbit(90.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		R.Run(A, 0.5f);
		const FRotator BeforeSequence = R.Last.Pose.Rotation;
		// シーケンス: そのカメラは Yaw -60、Pitch -20 を見る。
		FACFCameraPose SequencerPose;
		SequencerPose.Location = FVector(800.0, 800.0, 400.0);
		SequencerPose.Rotation = FRotator(-20.0, -60.0, 0.0);
		SequencerPose.FieldOfView = 60.f;
		R.ExternalView = SequencerPose.Rotation;
		R.Driver.bOutputBypassed = true;
		R.Run(A, 0.2f); // シーケンスはしばらく画面に出ていた
		UACFCameraZoneComponent* Zone = bNewZone ? B : A;
		R.Run(Zone, 0.5f);
		if (bNewZone)
		{
			TestTrue(FString::Printf(TEXT("%s: B follows the Sequencer view while the Sequencer owns the screen"), Case), R.State.IsTrackingView());
		}
		// シーケンスが終わる: ACF は Sequencer の最後の姿勢から 0.4 秒で戻る。
		R.Driver.bOutputBypassed = false;
		R.Last.Pose = SequencerPose; // 今まで画面は Sequencer のカメラを見せていた
		TestTrue(TEXT("Blend From Pose"), R.Director->BlendFromPose(SequencerPose, ACFTests::Linear(0.4f)));
		R.ResetSteps();
		R.Run(Zone, 0.6f);
		const FRotator Final = R.Last.Pose.Rotation;
		const FRotator Expected = bNewZone ? SequencerPose.Rotation : BeforeSequence;
		TestTrue(FString::Printf(TEXT("%s: final %s == %s"), Case, *Final.ToCompactString(), *Expected.ToCompactString()), Angle(Final, Expected) < 0.5);
		const double Bound = StepBound(Angle(SequencerPose.Rotation, Final), 0.4f, R.Dt);
		TestTrue(FString::Printf(TEXT("%s: largest step %.3f deg <= %.3f"), Case, R.MaxStep, Bound), R.MaxStep <= Bound);
		TestEqual(FString::Printf(TEXT("%s: no control rotation change"), Case), R.ControlRotationSets, 0);
	}
	return true;
}

// Lock-On が A → B のブレンドを中断する。その後、B（既に表示された）は自分の回転を保ち、なめらかにブレンドで戻る。Lock-On の下での
// C へのテレポート: C はカットされず（Lock-On が画面を持つ）、Lock-On の視点にブレンドで現れる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnInterruptTest, "ActionCameraFramework.Zone.Return.InterruptAndTeleport", ACFTests::Flags)
bool FACFZoneReturnInterruptTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	FRig R;
	R.Game(R.Orbit(0.f), 0);
	UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.4f, EACFCameraZoneRotationHandoff::UseCameraSetting);
	UACFCameraZoneComponent* B = R.Zone(R.Orbit(90.f), 0.4f, EACFCameraZoneRotationHandoff::UseCameraSetting);
	UACFCameraZoneComponent* C = R.Zone(R.Orbit(-90.f), 0.4f, EACFCameraZoneRotationHandoff::KeepView);
	R.Run(A, 0.5f);
	R.Run(B, 0.2f); // A → B の途中
	TestTrue(TEXT("A -> B blending"), R.Last.bIsBlending);
	const FACFCameraBlendSettings In = ACFTests::Linear(0.3f);
	FACFCameraRequestHandle LockOn = R.Game(R.Orbit(150.f), 10, &In);
	R.ResetSteps();
	const FRotator Before = R.Last.Pose.Rotation;
	R.Run(B, 0.5f);
	TestTrue(TEXT("Lock-On in control"), R.Last.ActiveRequest == LockOn);
	TestTrue(FString::Printf(TEXT("Into the Lock-On from the pose on screen: largest step %.3f"), R.MaxStep), R.MaxStep <= StepBound(Angle(Before, R.Last.Pose.Rotation), 0.3f, R.Dt) + 1.0);
	const FRotator LockOnView = R.Last.Pose.Rotation;
	const FACFCameraBlendSettings Return = ACFTests::Linear(0.4f);
	R.Director->RemoveRequest(LockOn, &Return, true);
	R.ResetSteps();
	R.Run(B, 0.6f);
	TestTrue(FString::Printf(TEXT("Back to B at its own yaw 90 (%.2f)"), R.Last.Pose.Rotation.Yaw), FMath::Abs(FRotator::NormalizeAxis(R.Last.Pose.Rotation.Yaw - 90.0)) < 0.5);
	TestTrue(FString::Printf(TEXT("One smooth return: largest step %.3f"), R.MaxStep), R.MaxStep <= StepBound(Angle(LockOnView, R.Last.Pose.Rotation), 0.4f, R.Dt));

	// 新しい Lock-On の下で C へテレポートする。
	LockOn = R.Game(R.Orbit(150.f), 10);
	R.Run(B, 0.3f);
	const FRotator LockOnView2 = R.Last.Pose.Rotation;
	R.Update(C, /*bCut*/ true);
	R.Step();
	TestTrue(TEXT("Teleport under the Lock-On: the Lock-On keeps the screen"), R.Last.ActiveRequest == LockOn && !R.Last.bIsBlending);
	R.Run(C, 0.2f);
	R.Director->RemoveRequest(LockOn, &Return, true);
	R.ResetSteps();
	R.Update(C);
	R.Step();
	TestTrue(TEXT("After the Lock-On: C, blending (no teleport cut kept)"), R.Last.ActiveRequest == R.State.GetHandle() && R.Last.bIsBlending);
	R.Run(C, 0.6f);
	TestTrue(FString::Printf(TEXT("C (Keep View, never shown) at the Lock-On's view (%.2f)"), R.Last.Pose.Rotation.Yaw), Angle(R.Last.Pose.Rotation, LockOnView2) < 0.5);
	TestTrue(FString::Printf(TEXT("No rotation step (%.4f)"), R.MaxStep), R.MaxStep < 0.05);
	return true;
}

// Control Rotation のゲーム: Lock-On の下で要求した、Control Rotation で動く Keep View のゾーンのカメラは、Control Rotation を変えない
// （Lock-On の下でも、現れるときも）。Lock-On の下でゾーンを離れた後の Control Rotation の探索用のカメラも変わらない。自分の
// Lock-On を持つ2人のプレイヤーは、それぞれの結果になる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFZoneReturnControlRotationTest, "ActionCameraFramework.Zone.Return.ControlRotationAndPlayers", ACFTests::Flags)
bool FACFZoneReturnControlRotationTest::RunTest(const FString& Parameters)
{
	using namespace ACFZoneReturnTests;
	{
		FRig R;
		R.Game(R.Orbit(0.f, EACFCameraOrbitInputSource::ControlRotation), 0);
		UACFCameraZoneComponent* A = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		UACFCameraZoneComponent* B = R.Zone(R.Orbit(0.f, EACFCameraOrbitInputSource::ControlRotation), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		R.Run(A, 0.5f);
		const int32 SetsBefore = R.ControlRotationSets;
		FACFCameraRequestHandle LockOn = R.Game(R.Orbit(150.f), 10);
		R.Run(A, 0.2f);
		R.Run(B, 0.5f);
		TestEqual(TEXT("Control Rotation zone camera under the Lock-On: the control rotation is not changed"), R.ControlRotationSets, SetsBefore);
		R.Director->RemoveRequest(LockOn);
		R.Run(B, 0.6f);
		TestEqual(TEXT("... nor when it appears"), R.ControlRotationSets, SetsBefore);
		TestTrue(TEXT("It shows the control rotation (yaw 0)"), FMath::Abs(FRotator::NormalizeAxis(R.Last.Pose.Rotation.Yaw)) < 0.5);
		// 別の Lock-On の下でゾーンを離れる: Control Rotation の探索用のカメラは何も変わらずに戻る。
		LockOn = R.Game(R.Orbit(150.f), 10);
		R.Run(B, 0.2f);
		R.Run(nullptr, 0.2f);
		R.Director->RemoveRequest(LockOn);
		R.Run(nullptr, 0.5f);
		TestEqual(TEXT("Zone left under the Lock-On: no control rotation change"), R.ControlRotationSets, SetsBefore);
	}
	{
		// 同時に違う Lock-On の視点を持つ2人のプレイヤー（2つの Director、2つのゾーンの状態）。
		FRig P1;
		FRig P2;
		FRig* Players[] = { &P1, &P2 };
		const float LockYaw[] = { 150.f, -120.f };
		UACFCameraZoneComponent* Zones[2][2];
		FACFCameraRequestHandle LockOns[2];
		for (int32 I = 0; I < 2; ++I)
		{
			FRig& R = *Players[I];
			R.Game(R.Orbit(0.f), 0);
			Zones[I][0] = R.Zone(R.Orbit(30.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
			Zones[I][1] = R.Zone(R.Orbit(90.f), 0.3f, EACFCameraZoneRotationHandoff::KeepView);
		}
		auto RunBoth = [&](int32 ZoneIndex, float Seconds) { for (int32 I = 0; I < 2; ++I) { Players[I]->Run(Zones[I][ZoneIndex], Seconds); } };
		RunBoth(0, 0.5f);
		for (int32 I = 0; I < 2; ++I)
		{
			LockOns[I] = Players[I]->Game(Players[I]->Orbit(LockYaw[I]), 10);
		}
		RunBoth(0, 0.2f);
		RunBoth(1, 0.3f);
		for (int32 I = 0; I < 2; ++I)
		{
			Players[I]->Director->RemoveRequest(LockOns[I]);
		}
		RunBoth(1, 0.5f);
		for (int32 I = 0; I < 2; ++I)
		{
			TestTrue(FString::Printf(TEXT("Player %d: B at its own Lock-On's yaw %.0f (%.2f)"), I + 1, LockYaw[I], Players[I]->Last.Pose.Rotation.Yaw),
				FMath::Abs(FRotator::NormalizeAxis(Players[I]->Last.Pose.Rotation.Yaw - LockYaw[I])) < 0.5);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
