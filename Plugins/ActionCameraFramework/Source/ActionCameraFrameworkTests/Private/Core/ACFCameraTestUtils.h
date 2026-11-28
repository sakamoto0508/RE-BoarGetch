#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ACFCameraDirector.h"
#include "ACFCameraPreset.h"
#include "Nodes/ACFCameraNode_FixedPose.h"
#include "UObject/Package.h"

/** ACF の自動テストが共有する補助関数（ヘッダだけなので、Unity ビルドで重複を見ることはない）。 */
namespace ACFTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	inline UACFCameraPreset* MakeFixedPreset(const FVector& Location, float FOV, const FACFCameraBlendSettings& Blend = FACFCameraBlendSettings::MakeCut())
	{
		UACFCameraPreset* Preset = NewObject<UACFCameraPreset>(GetTransientPackage(), NAME_None, RF_Transient);
		UACFCameraNode_FixedPose* Node = NewObject<UACFCameraNode_FixedPose>(Preset);
		Node->Location = Location;
		Node->Rotation = FRotator(-10.f, 45.f, 0.f);
		Node->FieldOfView = FOV;
		Preset->Nodes.Add(Node);
		Preset->DefaultBlendIn = Blend;
		Preset->DefaultBlendOut = Blend;
		return Preset;
	}

	inline FACFCameraBlendSettings Linear(float Seconds)
	{
		FACFCameraBlendSettings Blend;
		Blend.Curve = EACFCameraBlendCurve::Linear;
		Blend.Duration = Seconds;
		return Blend;
	}

	/** 出力の処理を真似る: 固定の上流のカメラで、フレームごとに評価1回。 */
	struct FFrameDriver
	{
		/** 次の評価の Engine のフレーム番号。 */
		uint64 Frame = 1000;
		/** 上流（UE のカメラ）の姿勢。 */
		FACFCameraPose Upstream;
		/** Control Rotation。 */
		FRotator ControlRotation = FRotator::ZeroRotator;
		/** ControlRotation が有効か。 */
		bool bHasControlRotation = false;
		/** 視点の縦横比。 */
		float AspectRatio = 16.f / 9.f;
		/** 出力バイパス（ViewTarget が Modifier を通さない間の裏評価）として評価する。 */
		bool bOutputBypassed = false;
		/** サブシステムが報告するはずの World の Time Dilation（DeltaTime は Step に渡したゲーム時間のまま）。 */
		float TimeDilation = 1.f;

		void Fill(FACFCameraEvaluationContext& Context) const
		{
			Context.TimeDilation = TimeDilation;
			Context.UpstreamPose = Upstream;
			Context.ControlRotation = ControlRotation;
			Context.bHasControlRotation = bHasControlRotation;
			Context.AspectRatio = AspectRatio;
			Context.bOutputBypassed = bOutputBypassed;
		}

		const FACFCameraEvaluationResult& Step(UACFCameraDirector* Director, float DeltaTime)
		{
			FACFCameraEvaluationContext Context;
			Context.DeltaTime = DeltaTime;
			Context.FrameNumber = ++Frame;
			Fill(Context);
			return Director->Evaluate(Context);
		}

		const FACFCameraEvaluationResult& Repeat(UACFCameraDirector* Director, float DeltaTime)
		{
			FACFCameraEvaluationContext Context;
			Context.DeltaTime = DeltaTime;
			Context.FrameNumber = Frame;
			Fill(Context);
			return Director->Evaluate(Context);
		}
	};
}

#endif // WITH_DEV_AUTOMATION_TESTS
