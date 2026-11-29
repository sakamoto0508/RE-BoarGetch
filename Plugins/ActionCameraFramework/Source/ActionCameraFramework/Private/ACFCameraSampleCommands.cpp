// README のサンプルの章の手動確認と、.Samples.* のテストのためのサンプルのコンソールコマンド（ACF.Sample.*）。/ActionCameraFramework/Samples
// のサンプルのコンテンツ（プリセット、エフェクトのプリセット、シーケンス、テスト用のマップ L_ACFCameraTest）を、パスでだけ参照する:
// そのコンテンツが無ければ警告を出して何もしない。
// ACFCameraDebugCommands.cpp から分けた（ACF.Debug.* / ACF.Profile.* はそちらに残る）。ACF_WITH_SAMPLE_COMMANDS が 1 のときだけ
// コンパイルする（既定: Shipping 以外の全ての構成）。README のサンプルの章。
#include "ACFCameraDirector.h"
#include "ACFCameraPreset.h"
#include "ACFCameraSubsystem.h"
#include "ACFCameraTuning.h"
#include "Nodes/ACFCameraNode_FixedPose.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "InputCoreTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UObject/Package.h"
#include "ACFCameraDebugShake.h"
#include "Effects/ACFCameraBuiltinEffects.h"
#include "UObject/StrongObjectPtr.h"
#include "ACFCameraSettings.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"
#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraProfiler.h"
#include "Engine/GameInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if ACF_WITH_SAMPLE_COMMANDS

namespace ACFSamples
{
	static UACFCameraSubsystem* FindSubsystem(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		UACFCameraSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UACFCameraSubsystem>() : nullptr;
		if (!Subsystem)
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample: no local player in world %s."), *GetNameSafe(World));
		}
		return Subsystem;
	}

	static float ArgOr(const TArray<FString>& Args, int32 Index, float Default)
	{
		return Args.IsValidIndex(Index) ? FCString::Atof(*Args[Index]) : Default;
	}

	static FACFCameraBlendSettings MakeLinear(float Seconds)
	{
		FACFCameraBlendSettings Blend;
		Blend.Curve = Seconds > 0.f ? EACFCameraBlendCurve::Linear : EACFCameraBlendCurve::Cut;
		Blend.Duration = FMath::Max(Seconds, 0.f);
		return Blend;
	}

	// ---------------------------------------------------------------------------------------------
	// 手動確認の補助（README の「手動確認」を参照）。プリセットは /ActionCameraFramework/Samples にある。
	//   ACF.Sample.Use <Follow|ThirdPerson|FreeLook|Composer> [BlendSeconds=0.6] [Live=1]
	//   ACF.Sample.Release [BlendSeconds=0.6]
	//   ACF.Sample.Shake [Scale=1]
	//   ACF.Sample.Teleport [Distance=3000]     （Pawn を前へ動かす。テレポートの自動検出）
	//   ACF.Sample.Guard <0|1>                   （出力の Collision のガードを切り替える）

	static FACFCameraRequestHandle GSampleHandle;

	static FACFCameraBlendSettings SampleBlend(float Seconds, bool bLive)
	{
		FACFCameraBlendSettings Blend;
		Blend.Curve = Seconds > 0.f ? EACFCameraBlendCurve::EaseInOut : EACFCameraBlendCurve::Cut;
		Blend.Duration = FMath::Max(Seconds, 0.f);
		Blend.Source = bLive ? EACFCameraBlendSource::Live : EACFCameraBlendSource::Snapshot;
		return Blend;
	}

	static void SampleUse(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!Subsystem || !PC || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Use <Follow|ThirdPerson|FreeLook|Composer> [BlendSeconds] [Live 0/1]"));
			return;
		}
		const FString Name = Args[0];
		const FString Path = FString::Printf(TEXT("/ActionCameraFramework/Samples/DA_ACFSample_%s.DA_ACFSample_%s"), *Name, *Name);
		UACFCameraPreset* Preset = LoadObject<UACFCameraPreset>(nullptr, *Path);
		if (!Preset)
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Use: %s not found (run Scripts/CreateManualTestAssets.py)."), *Path);
			return;
		}
		FACFCameraRequestParams Params;
		Params.FollowTarget.Actor = PC->GetPawn();
		TArray<AActor*> Tagged;
		UGameplayStatics::GetAllActorsWithTag(World, TEXT("ACFLookTarget"), Tagged);
		Params.LookAtTarget.Actor = Tagged.IsEmpty() ? nullptr : Tagged[0];
		Params.bOverrideBlendIn = true;
		Params.BlendIn = SampleBlend(ArgOr(Args, 1, 0.6f), ArgOr(Args, 2, 1.f) != 0.f);
		Params.DebugName = *FString::Printf(TEXT("Sample_%s"), *Name);
		// カメラからカメラへのブレンドで切り替えるため、古い要求を解放する前に新しい要求を出す。
		const FACFCameraRequestHandle Previous = GSampleHandle;
		GSampleHandle = Subsystem->RequestCamera(Preset, Params);
		FACFCameraRequestHandle ToRelease = Previous;
		Subsystem->ReleaseCamera(ToRelease);
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Use %s -> %s (blend %.2fs %s)"), *Name, *GSampleHandle.ToString(),
			Params.BlendIn.Duration, Params.BlendIn.Source == EACFCameraBlendSource::Live ? TEXT("Live") : TEXT("Snapshot"));
	}

	static void SampleRelease(const TArray<FString>& Args, UWorld* World)
	{
		if (UACFCameraSubsystem* Subsystem = FindSubsystem(World))
		{
			Subsystem->ReleaseCameraWithBlend(GSampleHandle, SampleBlend(ArgOr(Args, 0, 0.6f), true));
		}
	}

	static void SampleShake(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraShake(UACFDebugCameraShake::StaticClass(), ArgOr(Args, 0, 1.f));
		}
	}

	static void SampleTeleport(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			const FVector Delta = Pawn->GetActorForwardVector() * ArgOr(Args, 0, 3000.f);
			Pawn->TeleportTo(Pawn->GetActorLocation() + Delta, Pawn->GetActorRotation());
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Teleport moved %s by %s"), *Pawn->GetName(), *Delta.ToString());
		}
	}

	static void SampleGuard(const TArray<FString>& Args, UWorld* World)
	{
		GetMutableDefault<UACFCameraSettings>()->bEnableOutputCollisionGuard = ArgOr(Args, 0, 1.f) != 0.f;
		UE_LOG(LogActionCamera, Display, TEXT("ACF output collision guard: %d"), GetDefault<UACFCameraSettings>()->bEnableOutputCollisionGuard ? 1 : 0);
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleUseCmd(TEXT("ACF.Sample.Use"),
		TEXT("Request a sample preset for the player pawn: <Follow|ThirdPerson|FreeLook|Composer> [BlendSeconds=0.6] [Live=1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleUse));
	static FAutoConsoleCommandWithWorldAndArgs GSampleReleaseCmd(TEXT("ACF.Sample.Release"),
		TEXT("Release the sample camera: [BlendSeconds=0.6]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleRelease));
	static FAutoConsoleCommandWithWorldAndArgs GSampleShakeCmd(TEXT("ACF.Sample.Shake"),
		TEXT("Start the debug camera shake (location + roll, 2s): [Scale=1]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleShake));
	static FAutoConsoleCommandWithWorldAndArgs GSampleTeleportCmd(TEXT("ACF.Sample.Teleport"),
		TEXT("Teleport the pawn forward: [Distance=3000]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleTeleport));
	static FAutoConsoleCommandWithWorldAndArgs GSampleGuardCmd(TEXT("ACF.Sample.Guard"),
		TEXT("Enable / disable the output collision guard: <0|1>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleGuard));

	// ---------------------------------------------------------------------------------------------
	// カメラ補助の手触りの確認（README のカメラ補助の章）。Movement Assistance には Input Source = Camera Input が必要だが、サンプルのマップには
	// Add Camera Input / Set Camera Input Rate に入力を渡すものが無い。このコマンドは常設のプリセット DA_ACFSample_Assist そのもの
	// （ThirdPerson のノードで、Orbital Follow が Camera Input + Movement Assistance。CVar ACF.Sample.AssistPreset でパスを上書きできる）を
	// 要求し、プレイヤーの素の右スティック（速さ）とマウス（差分）を毎フレーム ACF へ渡す。移動がカメラ基準のままになるよう、
	// Control Rotation は ACF のカメラに合わせ続ける。要求が Asset そのもので動くので、Camera Tuning パネルで調整した値は、いつもの流れ
	// （Changes > Check > Apply to Asset > Save Asset）でその Asset に入る。切り替え（Off、Heading、RealTime）は Asset に書かない:
	// 要求の調整用のコピーを変える（そのために調整を始める）ので、保存されることはなく、Stop Tuning（捨てる）で他と一緒に消える。
	// サンプルのコードでしかない: ACF の入力の機能ではない（ゲームは自分の入力を渡す。README の入力の章）。
	//   ACF.Sample.Assist On [Facing|Movement] | Off | Heading <Facing|Movement> | RealTime <0|1>
	//   ACF.Sample.Assist Drift <stick units> | Stick <deg/s> | Mouse <deg/count> | Nudge <yaw deg> | Release

	static TAutoConsoleVariable<FString> CVarAssistPreset(TEXT("ACF.Sample.AssistPreset"),
		TEXT("/ActionCameraFramework/Samples/DA_ACFSample_Assist.DA_ACFSample_Assist"),
		TEXT("Preset asset requested by ACF.Sample.Assist (values tuned on it are applied / saved to this asset)."));

	struct FAssistBridge
	{
		TWeakObjectPtr<UACFCameraSubsystem> Subsystem;
		TWeakObjectPtr<const UACFCameraPreset> Asset;
		FDelegateHandle Hook;
		uint64 LastFrame = 0;
		float Drift = 0.f;
		float StickDegreesPerSecond = 180.f;
		float MouseDegreesPerCount = 0.1f;
	};
	static FAssistBridge GAssist;

	static bool AssistAlive()
	{
		const UACFCameraSubsystem* Subsystem = GAssist.Subsystem.Get();
		return GAssist.Hook.IsValid() && Subsystem && Subsystem->IsCameraRequestAlive(GSampleHandle);
	}

	/** 補助の要求が今動いているプリセット（Asset か、その調整用のコピー）の Orbital Follow。 */
	static const UACFCameraNode_OrbitalFollow* AssistCurrentOrbit()
	{
		UACFCameraSubsystem* Subsystem = GAssist.Subsystem.Get();
		const UACFCameraPreset* Used = Subsystem && Subsystem->GetDirector() ? Subsystem->GetDirector()->GetRequestPreset(GSampleHandle) : nullptr;
		for (const UACFCameraNode* Node : Used ? Used->Nodes : TArray<TObjectPtr<UACFCameraNode>>())
		{
			if (const UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(Node))
			{
				return Orbit;
			}
		}
		return nullptr;
	}

	/**
	 * 切り替えを、補助の要求の調整用のコピーにだけ適用する（Asset には適用しない）: 要求がまだ調整中でなければ調整を始め
	 * （実行時の上書き）、コピーを変える。変更の記録を通るのは数値だけなので、切り替えが Asset に適用されることはなく、
	 * Stop Tuning（捨てる）で消える。
	 */
	template <typename TFunc>
	static bool AssistOverride(const TCHAR* What, TFunc&& Func)
	{
#if ACF_WITH_RUNTIME_TUNING
		UACFCameraSubsystem* Subsystem = GAssist.Subsystem.Get();
		UACFCameraDirector* Director = Subsystem ? Subsystem->GetDirector() : nullptr;
		if (!Director || !AssistAlive())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist %s: no assist camera (run ACF.Sample.Assist On)."), What);
			return false;
		}
		const EACFCameraTuningResult Result = Director->StartTuning(GSampleHandle);
		const UACFCameraPreset* Copy = Director->GetRequestPreset(GSampleHandle);
		if (Result != EACFCameraTuningResult::Ok || !Copy || Copy == GAssist.Asset.Get())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist %s: no tuning copy (%s); the asset is not changed."), What, ACFCameraTuning::LexToString(Result));
			return false;
		}
		for (UACFCameraNode* Node : const_cast<UACFCameraPreset*>(Copy)->Nodes)
		{
			if (UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(Node))
			{
				Func(*Orbit);
			}
		}
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist %s (on the tuning copy: not saved, Stop Tuning discards it)"), What);
		return true;
#else
		return false;
#endif
	}

	static void AssistForwardInput(UACFCameraSubsystem& Subsystem, float DeltaTime)
	{
		if (&Subsystem != GAssist.Subsystem.Get() || GAssist.LastFrame == GFrameCounter)
		{
			return;
		}
		GAssist.LastFrame = GFrameCounter;
		APlayerController* PC = Subsystem.GetLocalPlayer() ? Subsystem.GetLocalPlayer()->PlayerController.Get() : nullptr;
		if (!PC)
		{
			return;
		}
		// 右スティック: 1秒あたりの速さ（Engine の軸の Dead Zone が掛かる。Drift はドリフトの確認のために一定のオフセットを足す）。キーは
		// 名前で指定する: サンプルのコードのために InputCore へのリンクの依存を作らない。
		const FVector2D Stick(PC->GetInputAnalogKeyState(FKey(FName(TEXT("Gamepad_RightX")))) + GAssist.Drift, PC->GetInputAnalogKeyState(FKey(FName(TEXT("Gamepad_RightY")))));
		if (!Stick.IsZero())
		{
			Subsystem.SetCameraInputRate(Stick * GAssist.StickDegreesPerSecond);
		}
		// マウス: このフレームのカウント。移動量。
		float MouseX = 0.f;
		float MouseY = 0.f;
		PC->GetInputMouseDelta(MouseX, MouseY);
		if (MouseX != 0.f || MouseY != 0.f)
		{
			Subsystem.AddCameraInput(FVector2D(MouseX, MouseY) * GAssist.MouseDegreesPerCount);
		}
		// Pawn の移動の入力は Control Rotation 基準なので、ACF が見せているカメラに合わせ続ける。
		if (Subsystem.IsActiveCamera(GSampleHandle))
		{
			const FRotator Camera = Subsystem.GetLastEvaluationResult().Pose.Rotation;
			PC->SetControlRotation(FRotator(Camera.Pitch, Camera.Yaw, 0.f));
		}
	}

	static void AssistStop()
	{
		if (GAssist.Hook.IsValid())
		{
			UACFCameraSubsystem::OnPreEvaluate.Remove(GAssist.Hook);
			GAssist.Hook.Reset();
		}
		GAssist.Subsystem.Reset();
		GAssist.Asset.Reset();
	}

	/** 補助のプリセットの Asset そのもの（コピーではない）を要求し、入力を渡し始める。 */
	static bool AssistRequest(UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const FString Path = CVarAssistPreset.GetValueOnGameThread();
		UACFCameraPreset* Asset = LoadObject<UACFCameraPreset>(nullptr, *Path);
		if (!Subsystem || !PC || !Asset)
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist: needs a player and %s (run Scripts/CreateManualTestAssets.py)."), *Path);
			return false;
		}
		AssistStop();
		GAssist.Subsystem = Subsystem;
		GAssist.Asset = Asset;
		GAssist.LastFrame = 0;
		GAssist.Hook = UACFCameraSubsystem::OnPreEvaluate.AddStatic(&AssistForwardInput);

		FACFCameraRequestParams Params;
		Params.FollowTarget.Actor = PC->GetPawn();
		Params.bOverrideBlendIn = true;
		Params.BlendIn = SampleBlend(0.f, true);
		Params.DebugName = TEXT("Sample_Assist");
		const FACFCameraRequestHandle Previous = GSampleHandle;
		GSampleHandle = Subsystem->RequestCamera(Asset, Params);
		FACFCameraRequestHandle ToRelease = Previous;
		Subsystem->ReleaseCamera(ToRelease);
		const UACFCameraNode_OrbitalFollow* Orbit = AssistCurrentOrbit();
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist: %s (save target of the tuned values) -> %s; assistance %d, heading %s, input %s, stick %.0f deg/s, mouse %.3f deg/count, drift %.3f"),
			*Asset->GetPathName(), *GSampleHandle.ToString(), Orbit && Orbit->bEnableMovementAssistance ? 1 : 0,
			Orbit ? *UEnum::GetValueAsString(Orbit->RecenterHeading) : TEXT("-"), Orbit ? *UEnum::GetValueAsString(Orbit->InputSource) : TEXT("no Orbital Follow"),
			GAssist.StickDegreesPerSecond, GAssist.MouseDegreesPerCount, GAssist.Drift);
		if (Orbit && (Orbit->InputSource != EACFCameraOrbitInputSource::CameraInput || !Orbit->bEnableMovementAssistance))
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist: %s's Orbital Follow should use Camera Input with Movement Assistance."), *Asset->GetName());
		}
		return true;
	}

	static void AssistSetHeading(const FString& Heading)
	{
		const EACFCameraRecenterHeading Value = Heading.Equals(TEXT("Movement"), ESearchCase::IgnoreCase) ? EACFCameraRecenterHeading::MovementDirection : EACFCameraRecenterHeading::TargetFacing;
		const UACFCameraNode_OrbitalFollow* Current = AssistCurrentOrbit();
		if (Current && Current->RecenterHeading == Value)
		{
			return; // 既にそうなっている: 上書きするものは無い
		}
		AssistOverride(*FString::Printf(TEXT("Heading %s"), *UEnum::GetValueAsString(Value)), [Value](UACFCameraNode_OrbitalFollow& Orbit) { Orbit.RecenterHeading = Value; });
	}

	static void AssistSetEnabled(bool bEnable)
	{
		const UACFCameraNode_OrbitalFollow* Current = AssistCurrentOrbit();
		if (Current && Current->bEnableMovementAssistance == bEnable)
		{
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist: assistance already %s"), bEnable ? TEXT("ON") : TEXT("OFF"));
			return;
		}
		AssistOverride(bEnable ? TEXT("ON") : TEXT("OFF"), [bEnable](UACFCameraNode_OrbitalFollow& Orbit) { Orbit.bEnableMovementAssistance = bEnable; });
	}

	static void SampleAssist(const TArray<FString>& Args, UWorld* World)
	{
		const FString Kind = Args.IsValidIndex(0) ? Args[0] : FString(TEXT("On"));
		auto Arg = [&Args](int32 Index, const TCHAR* Default) { return Args.IsValidIndex(Index) ? Args[Index] : FString(Default); };
		if (Kind.Equals(TEXT("On"), ESearchCase::IgnoreCase) || Kind.Equals(TEXT("Off"), ESearchCase::IgnoreCase))
		{
			// Off / On をまたいで同じ要求を使う（調整した値は残る）。最初の On / Off で Asset を要求する。
			if (!AssistAlive() && !AssistRequest(World))
			{
				return;
			}
			const bool bOn = Kind.Equals(TEXT("On"), ESearchCase::IgnoreCase);
			AssistSetEnabled(bOn);
			if (bOn && Args.IsValidIndex(1))
			{
				AssistSetHeading(Args[1]);
			}
		}
		else if (Kind.Equals(TEXT("Release"), ESearchCase::IgnoreCase))
		{
			AssistStop();
			if (UACFCameraSubsystem* Subsystem = FindSubsystem(World))
			{
				Subsystem->ReleaseCameraWithBlend(GSampleHandle, SampleBlend(0.6f, true));
			}
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist released"));
		}
		else if (!AssistAlive())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist %s: run ACF.Sample.Assist On first."), *Kind);
		}
		else if (Kind.Equals(TEXT("Heading"), ESearchCase::IgnoreCase))
		{
			AssistSetHeading(Arg(1, TEXT("Facing")));
		}
		else if (Kind.Equals(TEXT("RealTime"), ESearchCase::IgnoreCase))
		{
			const bool bReal = ArgOr(Args, 1, 1.f) != 0.f;
			AssistOverride(bReal ? TEXT("RealTime 1") : TEXT("RealTime 0"), [bReal](UACFCameraNode_OrbitalFollow& Orbit) { Orbit.bInputRateIgnoresTimeDilation = bReal; });
		}
		else if (Kind.Equals(TEXT("Drift"), ESearchCase::IgnoreCase))
		{
			GAssist.Drift = ArgOr(Args, 1, 0.f);
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist Drift %.3f (= %.2f deg/s)"), GAssist.Drift, GAssist.Drift * GAssist.StickDegreesPerSecond);
		}
		else if (Kind.Equals(TEXT("Stick"), ESearchCase::IgnoreCase))
		{
			GAssist.StickDegreesPerSecond = ArgOr(Args, 1, 180.f);
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist Stick %.1f deg/s at full tilt"), GAssist.StickDegreesPerSecond);
		}
		else if (Kind.Equals(TEXT("Mouse"), ESearchCase::IgnoreCase))
		{
			GAssist.MouseDegreesPerCount = ArgOr(Args, 1, 0.1f);
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist Mouse %.3f deg/count"), GAssist.MouseDegreesPerCount);
		}
		else if (Kind.Equals(TEXT("Nudge"), ESearchCase::IgnoreCase))
		{
			if (UACFCameraSubsystem* Subsystem = GAssist.Subsystem.Get())
			{
				Subsystem->AddCameraInput(FVector2D(ArgOr(Args, 1, 30.f), 0.f)); // 差分1回。Pause 中も
				UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Assist Nudge %.1f deg"), ArgOr(Args, 1, 30.f));
			}
		}
		else
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Assist: unknown command %s"), *Kind);
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleAssistCmd(TEXT("ACF.Sample.Assist"),
		TEXT("Movement Assistance feel check on DA_ACFSample_Assist (README 31): <On [Facing|Movement]|Off|Heading <Facing|Movement>|RealTime <0|1>|Drift <x>|Stick <deg/s>|Mouse <deg/count>|Nudge <deg>|Release>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleAssist));

	// ACF.Sample.Effect <Recoil|Impulse|Shake|Punch|Motion|Stop>
	static FACFCameraEffectHandle GMotionHandle;

	static void SampleEffect(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Subsystem || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Effect <Recoil|Impulse|Shake|Punch|Motion|Stop>"));
			return;
		}
		const FString Kind = Args[0];
		if (Kind == TEXT("Recoil"))
		{
			Subsystem->PlayCameraRecoil(ArgOr(Args, 1, 1.f));
		}
		else if (Kind == TEXT("Impulse"))
		{
			const FVector Source = Pawn ? Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 300.f : FVector::ZeroVector;
			Subsystem->PlayCameraImpulse(Source, ArgOr(Args, 1, 1.f));
		}
		else if (Kind == TEXT("Shake"))
		{
			Subsystem->PlayCameraShake(UACFDebugCameraShake::StaticClass(), ArgOr(Args, 1, 1.f));
		}
		else if (Kind == TEXT("Punch"))
		{
			UACFCameraEffectPreset* Punch = Subsystem->GetOrCreateTransientEffectPreset(TEXT("ACFSamplePunch"), [](UACFCameraEffectPreset* P)
			{
				UACFCameraEffect_Punch* Layer = NewObject<UACFCameraEffect_Punch>(P);
				Layer->Location = FVector(-60.f, 0.f, 0.f);
				Layer->FOV = 8.f;
				P->Layers.Add(Layer);
			});
			Subsystem->PlayCameraEffect(Punch, FACFCameraEffectParams());
		}
		else if (Kind == TEXT("Motion"))
		{
			// Pawn に動かされる Speed FOV + Roll を切り替える。
			if (Subsystem->IsCameraEffectActive(GMotionHandle))
			{
				Subsystem->StopCameraEffect(GMotionHandle, false);
				UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Effect Motion: off"));
				return;
			}
			UACFCameraEffectPreset* Motion = Subsystem->GetOrCreateTransientEffectPreset(TEXT("ACFSampleMotion"), [](UACFCameraEffectPreset* P)
			{
				P->Layers.Add(NewObject<UACFCameraEffect_SpeedFOV>(P));
				P->Layers.Add(NewObject<UACFCameraEffect_Roll>(P));
			});
			GMotionHandle = Subsystem->PlayCameraEffect(Motion, FACFCameraEffectParams());
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Effect Motion: on (%s)"), *GMotionHandle.ToString());
		}
		else if (Kind == TEXT("Stop"))
		{
			Subsystem->StopAllCameraEffects(false);
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleEffectCmd(TEXT("ACF.Sample.Effect"),
		TEXT("Play a sample camera effect: <Recoil|Impulse|Shake|Punch|Motion(toggle Speed FOV + Roll)|Stop> [Scale]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleEffect));
}


namespace ACFSamples
{
	// ---------------------------------------------------------------------------------------------
	// Lock-On の手動確認（README の「手動確認」）。敵は L_ACFCameraTest の ACFEnemy の Tag が付いた Actor。
	//   ACF.Sample.LockOn [Index]                 敵 Index に Lock-On する（または切り替える。既定: 次の敵）
	//   ACF.Sample.LockOff [BlendSeconds=0.5]     解放する（先に Control Rotation をカメラに合わせる）
	//   ACF.Sample.Enemy <Circle|Teleport|Kill> [Value]   ロックしている敵に何かをする
	//   ACF.Sample.Group <Use|Add|Remove|Weight|Radius|Release> [Index] [Value]

	static FACFCameraRequestHandle GLockOnHandle;
	static FACFCameraRequestHandle GGroupHandle;
	static int32 GLockIndex = INDEX_NONE;
	static TWeakObjectPtr<AActor> GLockedEnemy;
	static FTSTicker::FDelegateHandle GCircleTicker;

	static void GetEnemies(UWorld* World, TArray<AActor*>& Out)
	{
		UGameplayStatics::GetAllActorsWithTag(World, TEXT("ACFEnemy"), Out);
		Out.Sort([](const AActor& A, const AActor& B) { return A.GetActorNameOrLabel() < B.GetActorNameOrLabel(); });
	}

	static UACFCameraPreset* LoadSamplePreset(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/ActionCameraFramework/Samples/DA_ACFSample_%s.DA_ACFSample_%s"), Name, Name);
		UACFCameraPreset* Preset = LoadObject<UACFCameraPreset>(nullptr, *Path);
		if (!Preset)
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample: %s not found (run Scripts/CreateManualTestAssets.py)."), *Path);
		}
		return Preset;
	}

	static void SampleLockOn(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		TArray<AActor*> Enemies;
		GetEnemies(World, Enemies);
		if (!Subsystem || !PC || !PC->GetPawn() || Enemies.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.LockOn: needs a pawn and actors tagged ACFEnemy (L_ACFCameraTest)."));
			return;
		}
		GLockIndex = Args.IsValidIndex(0) ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, Enemies.Num() - 1) : (GLockIndex + 1) % Enemies.Num();
		AActor* Enemy = Enemies[GLockIndex];
		GLockedEnemy = Enemy;
		if (Subsystem->IsCameraRequestAlive(GLockOnHandle))
		{
			// ゲームプレイが対象を切り替える。カメラはそこへなめらかに移るだけ。
			Subsystem->SetCameraLockOnActor(GLockOnHandle, Enemy);
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.LockOn switch -> %s"), *Enemy->GetActorNameOrLabel());
			return;
		}
		UACFCameraPreset* Preset = LoadSamplePreset(TEXT("LockOn"));
		if (!Preset)
		{
			return;
		}
		FACFCameraRequestParams Params;
		Params.Priority = 10; // 探索用のカメラ（ACF.Sample.Use、優先度 0）より上
		Params.FollowTarget.Actor = PC->GetPawn();
		Params.LookAtTarget.Actor = Enemy;
		Params.bReleaseWhenLookAtTargetLost = true;
		Params.DebugName = TEXT("Sample_LockOn");
		GLockOnHandle = Subsystem->RequestCamera(Preset, Params);
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.LockOn -> %s (%s)"), *Enemy->GetActorNameOrLabel(), *GLockOnHandle.ToString());
	}

	static void AlignControlRotationToCamera(UACFCameraSubsystem* Subsystem, APlayerController* PC)
	{
		// サンプル側のゲームプレイの選択: ACF のカメラが見ていた方を向き続け、探索用のカメラ（Input Source = Control Rotation）が
		// 古い Control Rotation へ振り戻らないようにする。
		const FRotator Aim = Subsystem->GetAimCameraPose().Rotation;
		PC->SetControlRotation(FRotator(Aim.Pitch, Aim.Yaw, 0.f));
	}

	static void SampleLockOff(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!Subsystem || !PC)
		{
			return;
		}
		if (Subsystem->IsCameraRequestAlive(GLockOnHandle))
		{
			AlignControlRotationToCamera(Subsystem, PC);
		}
		Subsystem->ReleaseCameraWithBlend(GLockOnHandle, SampleBlend(ArgOr(Args, 0, 0.5f), true));
		GLockedEnemy.Reset();
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.LockOff"));
	}

	static void StopCircle()
	{
		if (GCircleTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(GCircleTicker);
			GCircleTicker.Reset();
		}
	}

	static void SampleEnemy(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AActor* Enemy = GLockedEnemy.Get();
		if (!PC || !PC->GetPawn() || !Enemy || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage (while locked on): ACF.Sample.Enemy <Circle [DegPerSec=60]|Teleport [Distance=1500]|Kill>"));
			return;
		}
		const FString Kind = Args[0];
		if (Kind == TEXT("Circle"))
		{
			if (GCircleTicker.IsValid())
			{
				StopCircle();
				UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Circle: off"));
				return;
			}
			const float Speed = ArgOr(Args, 1, 60.f);
			TWeakObjectPtr<AActor> WeakEnemy = Enemy;
			TWeakObjectPtr<APawn> WeakPawn = PC->GetPawn();
			const FVector Offset = Enemy->GetActorLocation() - WeakPawn->GetActorLocation();
			const float Radius = static_cast<float>(FMath::Max(FVector2D(Offset.X, Offset.Y).Size(), 300.0));
			float Angle = static_cast<float>(FMath::Atan2(Offset.Y, Offset.X));
			GCircleTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakEnemy, WeakPawn, Radius, Speed, Angle](float DeltaTime) mutable
			{
				if (!WeakEnemy.IsValid() || !WeakPawn.IsValid())
				{
					GCircleTicker.Reset();
					return false;
				}
				Angle += FMath::DegreesToRadians(Speed) * DeltaTime;
				const FVector Center = WeakPawn->GetActorLocation();
				WeakEnemy->SetActorLocation(FVector(Center.X + FMath::Cos(Angle) * Radius, Center.Y + FMath::Sin(Angle) * Radius, WeakEnemy->GetActorLocation().Z));
				return true;
			}));
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Circle: on (%.0f deg/s, radius %.0f)"), Speed, Radius);
		}
		else if (Kind == TEXT("Teleport"))
		{
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (Enemy->GetActorLocation() - PC->GetPawn()->GetActorLocation()).GetSafeNormal2D());
			Enemy->SetActorLocation(Enemy->GetActorLocation() + Side * ArgOr(Args, 1, 1500.f));
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Teleport -> %s"), *Enemy->GetActorLocation().ToCompactString());
		}
		else if (Kind == TEXT("Kill"))
		{
			StopCircle();
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Kill %s"), *Enemy->GetActorNameOrLabel());
			Enemy->Destroy();
		}
	}

	static void SampleEnemyEx(const TArray<FString>& Args, UWorld* World);

	static void SampleGroup(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		TArray<AActor*> Enemies;
		GetEnemies(World, Enemies);
		if (!Subsystem || !PC || !PC->GetPawn() || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Group <Use|Add|Remove|Weight|Radius|Release> [EnemyIndex] [Value]"));
			return;
		}
		const FString Kind = Args[0];
		const int32 Index = Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : INDEX_NONE;
		AActor* Enemy = Enemies.IsValidIndex(Index) ? Enemies[Index] : nullptr;
		if (Kind == TEXT("Use"))
		{
			UACFCameraPreset* Preset = LoadSamplePreset(TEXT("Group"));
			if (!Preset || Subsystem->IsCameraRequestAlive(GGroupHandle))
			{
				return;
			}
			FACFCameraRequestParams Params;
			Params.Priority = 5;
			Params.FollowTarget.Actor = PC->GetPawn();
			Params.TargetGroup.Members.Add(UACFCameraBlueprintLibrary::MakeTargetGroupMember(PC->GetPawn(), 1.f, 60.f));
			Params.DebugName = TEXT("Sample_Group");
			GGroupHandle = Subsystem->RequestCamera(Preset, Params);
		}
		else if (Kind == TEXT("Release"))
		{
			if (Subsystem->IsActiveCamera(GGroupHandle))
			{
				AlignControlRotationToCamera(Subsystem, PC);
			}
			Subsystem->ReleaseCameraWithBlend(GGroupHandle, SampleBlend(ArgOr(Args, 1, 0.6f), true));
		}
		else if (Kind == TEXT("Add") && Enemy)
		{
			Subsystem->AddCameraGroupActor(GGroupHandle, Enemy, 1.f, 80.f);
		}
		else if (Kind == TEXT("Remove") && Enemy)
		{
			Subsystem->RemoveCameraGroupActor(GGroupHandle, Enemy);
		}
		else if ((Kind == TEXT("Weight") || Kind == TEXT("Radius")) && Enemy)
		{
			for (FACFCameraTargetGroupMember Member : Subsystem->GetCameraGroupMembers(GGroupHandle))
			{
				if (Member.Target.Actor.Get() == Enemy)
				{
					(Kind == TEXT("Weight") ? Member.Weight : Member.Radius) = ArgOr(Args, 2, 1.f);
					Subsystem->AddCameraGroupMember(GGroupHandle, Member);
				}
			}
		}
		else
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Group %s: unknown command or enemy index %d (0..%d)"), *Kind, Index, Enemies.Num() - 1);
		}
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Group %s -> %d members"), *Kind, Subsystem->GetCameraGroupMembers(GGroupHandle).Num());
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleLockOnCmd(TEXT("ACF.Sample.LockOn"),
		TEXT("Lock on to (or switch to) an ACFEnemy actor: [Index] (default: next)"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleLockOn));
	static FAutoConsoleCommandWithWorldAndArgs GSampleLockOffCmd(TEXT("ACF.Sample.LockOff"),
		TEXT("Release the lock-on camera: [BlendSeconds=0.5]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleLockOff));
	static FAutoConsoleCommandWithWorldAndArgs GSampleEnemyCmd(TEXT("ACF.Sample.Enemy"),
		TEXT("Act on the locked enemy: <Circle [DegPerSec] (toggle)|Patrol (toggle)|Teleport [Distance]|Kill>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleEnemyEx));
	static FAutoConsoleCommandWithWorldAndArgs GSampleGroupCmd(TEXT("ACF.Sample.Group"),
		TEXT("Target group sample: <Use|Add i|Remove i|Weight i w|Radius i r|Release>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleGroup));
}

namespace ACFSamples
{
	// ---------------------------------------------------------------------------------------------
	// 戦闘・制約の手動確認（README の「手動確認」）。
	//   ACF.Sample.Combat <On [Intensity=1]|Off>      ゲームプレイ側の戦闘の状態（注視はロックしている敵。いれば）
	//   ACF.Sample.Goto <Start|Wall|Pillars|Corridor>  Pawn をテスト用の場所へ動かす
	//   ACF.Sample.Enemy Patrol                       （切り替え）ロックしている敵が柱の列の周りを歩く
	//   ACF.Debug.Solver <0|1>                        （CVar）比較のため Constraint Solver を迂回する

	static void SampleCombat(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		if (!Subsystem || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Combat <On [Intensity]|Off>"));
			return;
		}
		if (Args[0] == TEXT("Off"))
		{
			Subsystem->ExitCombat();
		}
		else
		{
			Subsystem->EnterCombat(ArgOr(Args, 1, 1.f), GLockedEnemy.Get());
		}
		const FACFCameraCombatState State = Subsystem->GetCombatState();
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Combat in combat=%d intensity=%.2f focus=%s"), State.bInCombat ? 1 : 0, State.Intensity,
			*GetNameSafe(State.FocusTarget.Actor.Get()));
	}

	static void SampleGoto(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Goto <Start|Wall|Pillars|Corridor|Finisher|CorridorFinisher>"));
			return;
		}
		struct FSpot { const TCHAR* Name; FVector Location; float Yaw; };
		static const FSpot Spots[] = {
			{ TEXT("Start"), FVector(0, 0, 120), 0.f },
			{ TEXT("Wall"), FVector(590, -150, 120), 180.f },     // 壁を背に、Enemy_0 が前
			{ TEXT("Pillars"), FVector(-200, -1200, 120), 180.f }, // 柱の列を向く（Enemy_4 はその後ろ）
			{ TEXT("Corridor"), FVector(-600, 1500, 120), 0.f },  // 通路の中、Enemy_5 がその奥
			{ TEXT("Finisher"), FVector(1150, -1500, 120), 0.f }, // 開けた地面、Enemy_6 が 3.5 m 前
			{ TEXT("CorridorFinisher"), FVector(350, 1500, 120), 0.f }, // 通路の中、Enemy_5 が 3 m 前（代わりのショット）
		};
		for (const FSpot& Spot : Spots)
		{
			if (Args[0] == Spot.Name)
			{
				Pawn->TeleportTo(Spot.Location, FRotator(0.f, Spot.Yaw, 0.f));
				PC->SetControlRotation(FRotator(-15.f, Spot.Yaw, 0.f));
				if (UACFCameraSubsystem* Subsystem = FindSubsystem(World))
				{
					Subsystem->NotifyTeleport(true);
				}
				UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Goto %s"), Spot.Name);
				return;
			}
		}
	}

	static void SamplePatrol(UWorld* World)
	{
		if (GCircleTicker.IsValid())
		{
			StopCircle();
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Patrol: off"));
			return;
		}
		TWeakObjectPtr<AActor> WeakEnemy = GLockedEnemy;
		if (!WeakEnemy.IsValid())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Enemy Patrol: lock on to an enemy first."));
			return;
		}
		// 柱の列の周りの楕円（柱は X = -600、Y = -1600 / -1200 / -800）。
		float Angle = 0.f;
		GCircleTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakEnemy, Angle](float DeltaTime) mutable
		{
			if (!WeakEnemy.IsValid())
			{
				GCircleTicker.Reset();
				return false;
			}
			Angle += FMath::DegreesToRadians(35.f) * DeltaTime;
			WeakEnemy->SetActorLocation(FVector(-600.f + FMath::Cos(Angle) * 350.f, -1200.f + FMath::Sin(Angle) * 750.f, WeakEnemy->GetActorLocation().Z));
			return true;
		}));
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Enemy Patrol: on"));
	}

	static void SampleEnemyEx(const TArray<FString>& Args, UWorld* World)
	{
		if (!Args.IsEmpty() && Args[0] == TEXT("Patrol"))
		{
			SamplePatrol(World);
			return;
		}
		SampleEnemy(Args, World);
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleCombatCmd(TEXT("ACF.Sample.Combat"),
		TEXT("Gameplay-side combat state for the sample: <On [Intensity]|Off>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleCombat));
	static FAutoConsoleCommandWithWorldAndArgs GSampleGotoCmd(TEXT("ACF.Sample.Goto"),
		TEXT("Move the pawn to a test spot: <Start|Wall|Pillars|Corridor|Finisher|CorridorFinisher>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleGoto));
}

namespace ACFSamples
{
	// ---------------------------------------------------------------------------------------------
	// フィニッシャーの手動確認（README の「手動確認」）。ゲーム側（攻撃・モンタージュ）はコマンドで真似る。
	//   ACF.Sample.Finisher Play [EnemyIndex] [PlayRate]   ロックしている・指定した・一番近い敵で DA_ACFSample_FinisherSequence を再生する
	//   ACF.Sample.Finisher Preset [Seconds=0]             プリセット1つのフィニッシャー（Shot_Approach）。0 = Finish まで
	//   ACF.Sample.Finisher <Advance|Hold|Release|Finish|Cancel|Status>
	//   ACF.Sample.Finisher Jump <ShotName>                 Approach / Strike / Overhead
	//   ACF.Sample.Finisher Rate <PlayRate>                 モンタージュの再生速度の変更と同じ
	//   ACF.Sample.Finisher Notify <Advance|Hold|Release|Finish|Cancel>   Anim Notify と同じ経路（Actor で指定）

	static FACFCameraSequenceHandle GFinisherHandle;

	static AActor* PickFinisherTarget(UWorld* World, const APawn* Pawn, const TArray<FString>& Args)
	{
		TArray<AActor*> Enemies;
		GetEnemies(World, Enemies);
		if (Args.IsValidIndex(1) && Enemies.IsValidIndex(FCString::Atoi(*Args[1])))
		{
			return Enemies[FCString::Atoi(*Args[1])];
		}
		if (GLockedEnemy.IsValid())
		{
			return GLockedEnemy.Get();
		}
		AActor* Best = nullptr;
		for (AActor* Enemy : Enemies)
		{
			if (!Best || FVector::DistSquared(Enemy->GetActorLocation(), Pawn->GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), Pawn->GetActorLocation()))
			{
				Best = Enemy;
			}
		}
		return Best;
	}

	static void SampleFinisher(const TArray<FString>& Args, UWorld* World)
	{
		UACFCameraSubsystem* Subsystem = FindSubsystem(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Subsystem || !Pawn || Args.IsEmpty())
		{
			UE_LOG(LogActionCamera, Warning, TEXT("Usage: ACF.Sample.Finisher <Play [Enemy] [Rate]|Preset [Seconds]|Advance|Jump <Shot>|Hold|Release|Rate <x>|Finish|Cancel|Notify <Cmd>|Status>"));
			return;
		}
		const FString& Kind = Args[0];
		if (Kind == TEXT("Play") || Kind == TEXT("Preset"))
		{
			AActor* Target = PickFinisherTarget(World, Pawn, Args);
			if (!Target)
			{
				UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Finisher: no actor tagged ACFEnemy (L_ACFCameraTest)."));
				return;
			}
			if (Kind == TEXT("Play"))
			{
				UACFCameraSequence* Sequence = LoadObject<UACFCameraSequence>(nullptr, TEXT("/ActionCameraFramework/Samples/DA_ACFSample_FinisherSequence.DA_ACFSample_FinisherSequence"));
				if (!Sequence)
				{
					UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Finisher: DA_ACFSample_FinisherSequence not found (run Scripts/CreateManualTestAssets.py)."));
					return;
				}
				GFinisherHandle = Subsystem->StartFinisherCamera(Sequence, Pawn, Target, ArgOr(Args, 2, 1.f));
			}
			else
			{
				FACFCameraBlendSettings In = MakeLinear(0.3f);
				GFinisherHandle = Subsystem->StartFinisherCameraWithPreset(LoadSamplePreset(TEXT("Shot_Approach")), Pawn, Target, ArgOr(Args, 1, 0.f), In, MakeLinear(0.5f), 1000);
			}
			UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Finisher %s -> %s on %s"), *Kind, *GFinisherHandle.ToString(), *Target->GetActorNameOrLabel());
			return;
		}
		bool bOk = false;
		if (Kind == TEXT("Advance")) { bOk = Subsystem->AdvanceCameraShot(GFinisherHandle); }
		else if (Kind == TEXT("Jump")) { bOk = Args.IsValidIndex(1) && Subsystem->JumpToCameraShot(GFinisherHandle, FName(*Args[1])); }
		else if (Kind == TEXT("Hold")) { bOk = Subsystem->HoldCameraShot(GFinisherHandle); }
		else if (Kind == TEXT("Release")) { bOk = Subsystem->ReleaseCameraShot(GFinisherHandle); }
		else if (Kind == TEXT("Rate")) { bOk = Subsystem->SetCameraSequencePlayRate(GFinisherHandle, ArgOr(Args, 1, 1.f)); }
		else if (Kind == TEXT("Finish")) { bOk = Subsystem->FinishCameraSequence(GFinisherHandle); }
		else if (Kind == TEXT("Cancel")) { bOk = Subsystem->CancelCameraSequence(GFinisherHandle); }
		else if (Kind == TEXT("Notify") && Args.IsValidIndex(1))
		{
			const int64 Value = StaticEnum<EACFCameraSequenceCommand>()->GetValueByNameString(Args[1] == TEXT("Advance") ? TEXT("AdvanceShot")
				: Args[1] == TEXT("Hold") ? TEXT("HoldShot") : Args[1] == TEXT("Release") ? TEXT("ReleaseShot") : Args[1]);
			if (Value != INDEX_NONE)
			{
				const int32 Count = UACFCameraBlueprintLibrary::SendCameraSequenceCommandForActor(Pawn, static_cast<EACFCameraSequenceCommand>(Value), Args.IsValidIndex(2) ? FName(*Args[2]) : NAME_None);
				UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Finisher Notify %s -> %d playback(s)"), *Args[1], Count);
				return;
			}
		}
		else if (Kind != TEXT("Status"))
		{
			UE_LOG(LogActionCamera, Warning, TEXT("ACF.Sample.Finisher: unknown command %s"), *Kind);
			return;
		}
		const FACFCameraSequenceState S = Subsystem->GetCameraSequenceState(GFinisherHandle);
		UE_LOG(LogActionCamera, Display, TEXT("ACF.Sample.Finisher %s (%s): playing=%d shot=%d '%s' t=%.2f/%.2f held=%d fallback=%d in control=%d effects=%d"),
			*Kind, bOk || Kind == TEXT("Status") ? TEXT("ok") : TEXT("no playback"), S.bIsPlaying ? 1 : 0, S.ShotIndex, *S.ShotName.ToString(), S.ShotTime, S.ShotDuration,
			S.bHeld ? 1 : 0, S.bUsingFallback ? 1 : 0, S.bInControl ? 1 : 0, S.NumOwnedEffects);
	}

	static FAutoConsoleCommandWithWorldAndArgs GSampleFinisherCmd(TEXT("ACF.Sample.Finisher"),
		TEXT("Finisher camera sample: <Play [Enemy] [Rate]|Preset [Seconds]|Advance|Jump <Shot>|Hold|Release|Rate <x>|Finish|Cancel|Notify <Cmd>|Status>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SampleFinisher));
}

#endif // ACF_WITH_SAMPLE_COMMANDS
