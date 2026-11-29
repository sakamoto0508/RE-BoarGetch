#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "Nodes/ACFCameraNodeUtils.h"
#include "ACFCameraHealth.h"

float UACFCameraNode_OrbitalFollow::GetDistanceForPitch(float Pitch) const
{
	if (!bUseRings)
	{
		return Distance;
	}
	if (Pitch < 0.f && PitchMin < 0.f)
	{
		return FMath::Lerp(Distance, TopDistance, FMath::Clamp(Pitch / PitchMin, 0.f, 1.f));
	}
	if (Pitch > 0.f && PitchMax > 0.f)
	{
		return FMath::Lerp(Distance, BottomDistance, FMath::Clamp(Pitch / PitchMax, 0.f, 1.f));
	}
	return Distance;
}

void UACFCameraNode_OrbitalFollow::SetOrbitRotation(FInstancedStruct* RuntimeState, const FRotator& Rotation, bool bInstant) const
{
	if (FACFCameraOrbitState* State = ACFNodes::GetState<FACFCameraOrbitState>(RuntimeState))
	{
		State->bHasPendingRotation = true;
		State->bPendingInstant = bInstant;
		State->PendingRotation = Rotation;
	}
}

void UACFCameraNode_OrbitalFollow::OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const
{
	// 有効になり直しても軌道の角度は保つ（プレイヤーの視点を保つ）が、Damping は一気に合わせる。
	ResetInterpolation(RuntimeState);
	if (FACFCameraOrbitState* State = ACFNodes::GetState<FACFCameraOrbitState>(RuntimeState))
	{
		// Rig が隠れる前に測った入力は、このフレームの入力ではない。
		State->InputActivityAccum = 0.f;
		State->InputActivity = 0.f;
	}
}

void UACFCameraNode_OrbitalFollow::ResetInterpolation(FInstancedStruct* RuntimeState) const
{
	if (FACFCameraOrbitState* State = ACFNodes::GetState<FACFCameraOrbitState>(RuntimeState))
	{
		State->Tracking.ResetInterpolation();
		State->bSnapRotation = true;
		State->ResetAssistance(); // 有効化・テレポートで待ちをやり直す（古い移動もタイマーも残さない）
	}
}

bool UACFCameraNode_OrbitalFollow::UpdateInputActivity(const FACFCameraNodeContext& Context, FACFCameraOrbitState& State, bool bAnyInput) const
{
	const FACFCameraEvaluationContext& Eval = Context.Evaluation;
	// 入力が求める回転の速さ（Sensitivity を掛けた後の degree。「どれだけ」には反転は関係ない）。
	const FVector2D Scale(FMath::Abs(Sensitivity.X), FMath::Abs(Sensitivity.Y));
	const float MouseDegrees = static_cast<float>((Eval.CameraInputDelta * Scale).Size());
	const float StickDegreesPerSecond = static_cast<float>((Eval.CameraInputRate * Scale).Size());
	// スティック: 速さなので、そのまま比べる（すぐに、どのフレームレートでも）。マウス: フレームごとの移動量なので、フレームごとの速さに
	// すると、1回の揺れの重みが 30 fps より 120 fps で4倍になってしまう。そこで差分をため、InputActivityWindow で減衰させ、
	// ためた量 / 窓を速さとする（1回のカウントの重みはどのフレームレートでも カウント / 窓。一定の動きは、120〜30 fps で実際の速さの
	// 1.0〜1.2倍に読める）。マウスの差分は実時間のイベントなので、減衰は実時間で進め、スローモーションで引き伸ばさない。手動の入力に
	// なるのは入力を含むフレームだけ: 減衰の残りがそれだけで止めることはないので、待ちは最後の入力のフレームでちょうどやり直し、
	// 2回のマウスの報告の間の差分の無いフレーム（高いフレームレート）は止めないが、何もやり直さない。
	const float RealDt = Context.GetDeltaTime() / Context.Evaluation.TimeDilation;
	State.InputActivityAccum = State.InputActivityAccum * FMath::Exp(-RealDt / InputActivityWindow) + MouseDegrees;
	if (!FMath::IsFinite(State.InputActivityAccum))
	{
		State.InputActivityAccum = 0.f; // 無効なものは状態に残さない
	}
	const float MouseDegreesPerSecond = State.InputActivityAccum / InputActivityWindow;
	State.InputActivity = FMath::Max(MouseDegreesPerSecond, StickDegreesPerSecond);
	const float Threshold = FMath::IsFinite(InputActivityThreshold) ? InputActivityThreshold : 0.f;
	if (Threshold <= 0.f)
	{
		return bAnyInput; // 0 = どんな入力でも
	}
	return StickDegreesPerSecond >= Threshold || (MouseDegrees > 0.f && MouseDegreesPerSecond >= Threshold);
}

void UACFCameraNode_OrbitalFollow::UpdateMovementAssistance(const FACFCameraNodeContext& Context, FACFCameraOrbitState& State, float TargetYaw, bool bManualInput, bool bExplicitRotation) const
{
	const FACFCameraEvaluationContext& Eval = Context.Evaluation;
	const float Dt = Context.GetDeltaTime();

	// 移動: 追跡している対象のなめらかにした速度（このノード自身の追跡の状態の位置の差なので、ルートモーション・動く足場・テレポートは
	// 先読みと同じように扱い、別のノードや要求と共有しない）。ワールドの上方向に垂直な成分だけを数える: ジャンプや坂は向きを変えない。
	FVector Velocity = State.Tracking.SmoothedVelocity;
	if (!ACFCameraValidation::IsFinite(Velocity))
	{
		Velocity = FVector::ZeroVector; // 無効なものは状態に入れない
		State.bMoving = false;
		State.MovementTime = 0.f;
	}
	const FVector Horizontal = FVector::VectorPlaneProject(Velocity, FVector::UpVector);
	const float Speed = static_cast<float>(Horizontal.Size());
	State.MovementSpeed = Speed;
	const float Start = FMath::IsFinite(StartSpeedThreshold) ? FMath::Max(StartSpeedThreshold, 0.f) : 0.f;
	const float Stop = FMath::IsFinite(StopSpeedThreshold) ? FMath::Clamp(StopSpeedThreshold, 0.f, Start) : Start;
	const bool bAboveZero = Speed > UE_KINDA_SMALL_NUMBER;
	State.bMoving = bAboveZero && Speed >= (State.bMoving ? Stop : Start);
	State.MovementTime = State.bMoving ? State.MovementTime + Dt : 0.f;
	State.bHasHeading = bAboveZero;
	if (bAboveZero)
	{
		State.HeadingYaw = FMath::RadiansToDegrees(FMath::Atan2(Horizontal.Y, Horizontal.X));
	}

	// 止めるもの（優先度の高い順）。止めるものがあると待ちをやり直す（Recenter Delay はその終わりから数える）。
	EACFCameraAssistanceState NewState = EACFCameraAssistanceState::Suppressed;
	EACFCameraAssistanceReason Reason = EACFCameraAssistanceReason::None;
	const bool bValid = FMath::IsFinite(RecenterDelay) && FMath::IsFinite(RecenterTime) && FMath::IsFinite(RequiredMovementDuration)
		&& FMath::IsFinite(BackwardExclusionAngle) && FMath::IsFinite(AngularDeadZone) && FMath::IsFinite(MaxAssistanceYawSpeed)
		&& FMath::IsFinite(StartSpeedThreshold) && FMath::IsFinite(StopSpeedThreshold) && MaxAssistanceYawSpeed > 0.f;
	if (InputSource == EACFCameraOrbitInputSource::ControlRotation)
	{
		NewState = EACFCameraAssistanceState::Disabled;
		Reason = EACFCameraAssistanceReason::ControlRotationInput;
	}
	else if (RecenterHeading == EACFCameraRecenterHeading::MovementDirection && bFollowTargetYaw)
	{
		NewState = EACFCameraAssistanceState::Disabled;
		Reason = EACFCameraAssistanceReason::FollowTargetYaw;
	}
	else if (!bValid)
	{
		NewState = EACFCameraAssistanceState::Disabled;
		Reason = EACFCameraAssistanceReason::InvalidSettings;
	}
	else if (bExplicitRotation)
	{
		Reason = EACFCameraAssistanceReason::ExplicitRotation;
	}
	else if (bManualInput) // Input Activity Threshold より上（それより下のノイズは止めない）
	{
		Reason = EACFCameraAssistanceReason::ManualInput;
	}
	else if (Eval.bAssistanceSuppressed)
	{
		Reason = EACFCameraAssistanceReason::SuppressedBySource;
	}
	else if (Eval.bOutputBypassed || Eval.bOutputSuppressed)
	{
		Reason = EACFCameraAssistanceReason::ViewNotShown;
	}
	else if (!Context.bInControl)
	{
		Reason = EACFCameraAssistanceReason::NotInControl;
	}
	if (Reason != EACFCameraAssistanceReason::None)
	{
		State.AssistIdleTime = 0.f;
		State.AssistanceState = NewState;
		State.AssistanceReason = Reason;
		return;
	}

	// 待ち: Recenter Delay と Required Movement Duration は同時に進む（長いほうが決める）。
	State.AssistIdleTime += Dt;
	State.AssistanceState = EACFCameraAssistanceState::Waiting;
	if (State.AssistIdleTime < RecenterDelay)
	{
		State.AssistanceReason = EACFCameraAssistanceReason::RecenterDelay;
		return;
	}
	if (!State.bMoving)
	{
		State.AssistanceReason = EACFCameraAssistanceReason::BelowSpeed;
		return;
	}
	if (State.MovementTime < RequiredMovementDuration)
	{
		State.AssistanceReason = EACFCameraAssistanceReason::MovementDuration;
		return;
	}

	// 向き（絶対的な Yaw）と、画面に出ているカメラ（前回の評価の Damping 後の Yaw）。
	const float HeadingYaw = (RecenterHeading == EACFCameraRecenterHeading::MovementDirection ? State.HeadingYaw : TargetYaw) + InitialYaw;
	const float CameraYaw = State.bSnapRotation ? (bFollowTargetYaw ? TargetYaw + State.GoalYaw : State.GoalYaw) : State.Yaw;
	const float ToCamera = FMath::Abs(FRotator::NormalizeAxis(HeadingYaw - CameraYaw));
	if (ToCamera > 180.f - FMath::Clamp(BackwardExclusionAngle, 0.f, 180.f))
	{
		State.AssistanceReason = EACFCameraAssistanceReason::MovingTowardCamera;
		return;
	}

	// 従来の Recenter の1歩（指数的、Recenter Time）を、Dead Zone を超えた最短の角度に掛け、Max Assistance Yaw Speed で制限する。
	// 1歩は残りの差を超えないので、引っかかりで行き過ぎたり逆に回ったりしない。
	State.AssistanceState = EACFCameraAssistanceState::Assisting;
	const float HomeYaw = bFollowTargetYaw ? FRotator::NormalizeAxis(HeadingYaw - TargetYaw) : HeadingYaw;
	const float Difference = FRotator::NormalizeAxis(HomeYaw - State.GoalYaw);
	const float Beyond = FMath::Max(FMath::Abs(Difference) - FMath::Clamp(AngularDeadZone, 0.f, 180.f), 0.f);
	const float Alpha = ACFCameraMath::ExpAlpha(RecenterTime, Dt);
	if (Beyond <= 0.f)
	{
		State.AssistanceReason = EACFCameraAssistanceReason::Aligned;
	}
	else
	{
		State.AssistanceReason = EACFCameraAssistanceReason::None;
		const float Step = FMath::Min(Beyond * Alpha, MaxAssistanceYawSpeed * Dt);
		State.GoalYaw += FMath::Sign(Difference) * Step;
	}
	if (bRecenterPitch)
	{
		State.GoalPitch += (InitialPitch - State.GoalPitch) * Alpha;
	}
}

void UACFCameraNode_OrbitalFollow::Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const
{
	FACFCameraOrbitState* State = ACFNodes::GetState<FACFCameraOrbitState>(RuntimeState);
	FACFCameraTrackedTarget Target;
	const float Dt = Context.GetDeltaTime();
	if (!State || !State->Tracking.Track(Context.Request.FollowTarget, TargetMotion, Dt, Target))
	{
		return;
	}
	if (Target.bTeleported)
	{
		State->bSnapRotation = true;
		State->ResetAssistance(); // 飛んだのは移動ではない（その速度は追跡の履歴と一緒に捨てた）
	}

	const FACFCameraEvaluationContext& Eval = Context.Evaluation;
	const float TargetYaw = Target.Transform.Rotator().Yaw;
	State->LastTargetYaw = TargetYaw;
	auto ToGoalYaw = [this, TargetYaw](float AbsoluteYaw) { return bFollowTargetYaw ? FRotator::NormalizeAxis(AbsoluteYaw - TargetYaw) : AbsoluteYaw; };

	// 最初の回転（この要求の最初の評価）。
	if (!State->bInitialized)
	{
		FRotator Initial;
		switch (InitialRotation)
		{
		case EACFCameraOrbitInitialRotation::ControlRotation:
			Initial = Eval.bHasControlRotation ? Eval.ControlRotation : InOutPose.Rotation;
			break;
		case EACFCameraOrbitInitialRotation::UpstreamCamera:
			Initial = InOutPose.Rotation;
			break;
		case EACFCameraOrbitInitialRotation::Fixed:
			Initial = FRotator(InitialPitch, InitialYaw, 0.f);
			break;
		default:
			Initial = FRotator(InitialPitch, TargetYaw + InitialYaw, 0.f);
			break;
		}
		State->GoalYaw = ToGoalYaw(Initial.Yaw);
		State->GoalPitch = FRotator::NormalizeAxis(Initial.Pitch);
		State->TimeSinceInput = 0.f;
		State->bInitialized = true;
		State->bSnapRotation = true;
	}
	bool bHadInput = false;
	const bool bExplicitRotation = State->bHasPendingRotation;
	if (State->bHasPendingRotation)
	{
		bHadInput = true; // 明示的な回転は入力として数える（すぐに入力の無いときの Recenter をしない）
		State->GoalYaw = ToGoalYaw(State->PendingRotation.Yaw);
		State->GoalPitch = FRotator::NormalizeAxis(State->PendingRotation.Pitch);
		State->bSnapRotation |= State->bPendingInstant;
		State->bHasPendingRotation = false;
	}

	// 入力。CameraInput は、このフレームのために Director が1回だけ使った（2回は使わない）。
	bool bManualInput = false; // Input Activity Threshold より上の入力（Movement Assistance を止めるもの）
	switch (InputSource)
	{
	case EACFCameraOrbitInputSource::CameraInput:
	{
		// 求められれば、スティックの速さを実時間で使う（スローモーションでもプレイヤーの操作が遅くならない）。オフなら Director の合計のまま。
		const bool bRealTimeRate = bInputRateIgnoresTimeDilation && Eval.TimeDilation != 1.f && !Eval.CameraInputRate.IsZero();
		const FVector2D Input = bRealTimeRate ? Eval.CameraInputDelta + Eval.CameraInputRate * (Dt / Eval.TimeDilation) : Eval.CameraInput;
		const bool bAnyInput = !Input.IsNearlyZero();
		if (bAnyInput)
		{
			State->GoalYaw += Input.X * Sensitivity.X * (bInvertYaw ? -1.f : 1.f);
			State->GoalPitch += Input.Y * Sensitivity.Y * (bInvertPitch ? -1.f : 1.f);
			bHadInput = true;
		}
		if (bEnableMovementAssistance && Dt > 0.f)
		{
			bManualInput = UpdateInputActivity(Context, *State, bAnyInput);
		}
		break;
	}
	case EACFCameraOrbitInputSource::ControlRotation:
		if (Eval.bHasControlRotation)
		{
			const float NewYaw = ToGoalYaw(Eval.ControlRotation.Yaw);
			const float NewPitch = FRotator::NormalizeAxis(Eval.ControlRotation.Pitch);
			bHadInput = !FMath::IsNearlyEqual(FRotator::NormalizeAxis(NewYaw - State->GoalYaw), 0.f, 0.01f)
				|| !FMath::IsNearlyEqual(NewPitch, State->GoalPitch, 0.01f);
			State->GoalYaw = NewYaw;
			State->GoalPitch = NewPitch;
		}
		break;
	default:
		break;
	}
	if (Dt > 0.f)
	{
		State->TimeSinceInput = bHadInput ? 0.f : State->TimeSinceInput + Dt;
	}

	// 入力の無いときの Recenter（対象の後ろへ）。入力が無い間だけ。Movement Assistance があるときは、同じ Recenter を補助の規則で
	// 代わりに動かす（UpdateMovementAssistance）。無ければこのブロックは従来のまま。
	if (bEnableMovementAssistance)
	{
		if (Dt > 0.f) // 時間 0 の評価（Pause、InitializeFor）では待ちを進めない
		{
			UpdateMovementAssistance(Context, *State, TargetYaw, bManualInput, bExplicitRotation);
		}
	}
	else if (bRecenterWhenIdle && InputSource != EACFCameraOrbitInputSource::ControlRotation && State->TimeSinceInput >= RecenterDelay && Dt > 0.f)
	{
		const float Alpha = ACFCameraMath::ExpAlpha(RecenterTime, Dt);
		const float HomeYaw = ToGoalYaw(TargetYaw + InitialYaw);
		State->GoalYaw += FRotator::NormalizeAxis(HomeYaw - State->GoalYaw) * Alpha;
		if (bRecenterPitch)
		{
			State->GoalPitch += (InitialPitch - State->GoalPitch) * Alpha;
		}
	}

	const float MinPitch = FMath::Min(PitchMin, PitchMax);
	const float MaxPitch = FMath::Max(PitchMin, PitchMax);
	State->GoalPitch = FMath::Clamp(State->GoalPitch, MinPitch, MaxPitch);
	State->GoalYaw = FRotator::NormalizeAxis(State->GoalYaw);
	const float AbsoluteGoalYaw = bFollowTargetYaw ? TargetYaw + State->GoalYaw : State->GoalYaw;

	// 回転の Damping。軸ごとに、最短の道で。
	if (State->bSnapRotation)
	{
		State->Yaw = AbsoluteGoalYaw;
		State->Pitch = State->GoalPitch;
		State->bSnapRotation = false;
	}
	else
	{
		State->Yaw += FRotator::NormalizeAxis(AbsoluteGoalYaw - State->Yaw) * ACFCameraMath::ExpAlpha(RotationDamping.X, Dt);
		State->Pitch += (State->GoalPitch - State->Pitch) * ACFCameraMath::ExpAlpha(RotationDamping.Y, Dt);
		if (RotationDamping.X <= UE_KINDA_SMALL_NUMBER) { State->Yaw = AbsoluteGoalYaw; }
		if (RotationDamping.Y <= UE_KINDA_SMALL_NUMBER) { State->Pitch = State->GoalPitch; }
	}
	State->Yaw = FRotator::NormalizeAxis(State->Yaw);
	const FRotator OrbitRotation(FMath::Clamp(State->Pitch, MinPitch, MaxPitch), State->Yaw, 0.f);

	// ピボット（先読み + 軸ごとの Damping）とアーム。
	const FQuat TargetRotation = Target.Transform.GetRotation();
	const FVector PivotGoal = ACFNodes::ApplyOffset(Target.Predicted, TargetRotation, PivotOffset, PivotOffsetSpace);
	const FQuat Frame = FACFCameraTargetTrackingState::DampingFrame(PivotDamping, TargetRotation, OrbitRotation);
	const FVector Pivot = State->Tracking.UpdateDamped(PivotGoal, PivotDamping.Time, Frame, Dt);
	const float ArmLength = GetDistanceForPitch(OrbitRotation.Pitch);

	InOutPose.Location = Pivot - OrbitRotation.Vector() * ArmLength + OrbitRotation.RotateVector(ShoulderOffset);
	if (bControlRotation)
	{
		InOutPose.Rotation = OrbitRotation;
	}

	// Collision は、USpringArmComponent と同じく、実際の（Damping も予測もしない）ピボットから Sweep する。
	Context.Scratch.bHasPivot = true;
	Context.Scratch.Pivot = ACFNodes::ApplyOffset(Target.Location, TargetRotation, PivotOffset, PivotOffsetSpace);
	Context.Scratch.PivotActor = Target.Actor;
#if !UE_BUILD_SHIPPING
	FACFCameraRigDebug& Debug = Context.Scratch.Debug;
	Debug.bHasFollowTarget = true;
	Debug.FollowTarget = Target.Location;
	Debug.bHasPrediction |= TargetMotion.Lookahead.Time > 0.f;
	Debug.PredictedTarget = Target.Predicted;
	Debug.bHasOrbit = true;
	Debug.OrbitYaw = OrbitRotation.Yaw;
	Debug.OrbitPitch = OrbitRotation.Pitch;
	Debug.OrbitDistance = ArmLength;
	if (bEnableMovementAssistance || bRecenterWhenIdle)
	{
		Debug.bHasAssistance = true;
		Debug.bAssistanceEnabled = bEnableMovementAssistance;
		Debug.bAssistanceSuppressedBySource = Context.Evaluation.bAssistanceSuppressed;
		Debug.AssistanceHeading = bEnableMovementAssistance ? RecenterHeading : EACFCameraRecenterHeading::TargetFacing;
		Debug.AssistanceState = bEnableMovementAssistance ? State->AssistanceState : EACFCameraAssistanceState::Disabled;
		Debug.AssistanceReason = bEnableMovementAssistance ? State->AssistanceReason : EACFCameraAssistanceReason::NotEnabled;
		Debug.bHasAssistanceTargetYaw = Debug.AssistanceHeading == EACFCameraRecenterHeading::TargetFacing || State->bHasHeading;
		Debug.AssistanceTargetYaw = FRotator::NormalizeAxis((Debug.AssistanceHeading == EACFCameraRecenterHeading::MovementDirection ? State->HeadingYaw : TargetYaw) + InitialYaw);
		Debug.AssistanceMovementSpeed = State->MovementSpeed;
		Debug.AssistanceWaitTime = bEnableMovementAssistance ? State->AssistIdleTime : State->TimeSinceInput;
		Debug.AssistanceRecenterDelay = RecenterDelay;
		Debug.AssistanceMovementTime = State->MovementTime;
		Debug.AssistanceRequiredMovementTime = RequiredMovementDuration;
		Debug.bHasAssistanceInput = bEnableMovementAssistance && InputSource == EACFCameraOrbitInputSource::CameraInput;
		Debug.AssistanceInputActivity = State->InputActivity;
		Debug.AssistanceInputThreshold = InputActivityThreshold;
	}
#endif
}
