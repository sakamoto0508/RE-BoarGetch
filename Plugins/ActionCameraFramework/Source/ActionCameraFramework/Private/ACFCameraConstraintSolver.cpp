#include "ACFCameraConstraintSolver.h"
#include "Nodes/ACFCameraFraming.h"
#include "Nodes/ACFCameraNode_GroupFraming.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraProfiler.h"

namespace ACFSolver
{
	/** この評価で確かめる被写体: プレイヤーが先、次に重みの順（安定した並び）。最大 Max。 */
	struct FChecked
	{
		int32 Index[FACFCameraDeoccluderState::MaxSubjects];
		int32 Num = 0;
	};

	static void SelectSubjects(const FACFCameraFramingSubjects& Subjects, int32 Max, FChecked& Out)
	{
		Max = FMath::Clamp(Max, 1, FACFCameraDeoccluderState::MaxSubjects);
		// （プレイヤーか、重み）で挿入する: N は小さく、確保は無い。
		for (int32 I = 0; I < Subjects.Num(); ++I)
		{
			auto Before = [&Subjects](int32 A, int32 B)
			{
				if (Subjects[A].bIsPlayer != Subjects[B].bIsPlayer)
				{
					return Subjects[A].bIsPlayer;
				}
				return Subjects[A].Weight > Subjects[B].Weight;
			};
			int32 Pos = Out.Num;
			while (Pos > 0 && Before(I, Out.Index[Pos - 1]))
			{
				--Pos;
			}
			if (Pos >= Max)
			{
				continue;
			}
			const int32 Last = FMath::Min(Out.Num, Max - 1);
			for (int32 K = Last; K > Pos; --K)
			{
				Out.Index[K] = Out.Index[K - 1];
			}
			Out.Index[Pos] = I;
			Out.Num = FMath::Min(Out.Num + 1, Max);
		}
	}

	/** 被写体が持っていれば、そのオブジェクトキー（インデックス + シリアル番号）: GC の後のアドレスの再利用とは一致しない。 */
	static void SetKey(FACFCameraDeoccluderState::FSubjectVisibility& Visibility, const FACFCameraFramingSubject& Subject, int32 Slot)
	{
		const bool bHasKey = Subject.ActorKey != FObjectKey();
		Visibility.Object = Subject.ActorKey;
		Visibility.Address = bHasKey ? nullptr : static_cast<const void*>(Subject.Actor); // 識別だけに使い、参照外しはしない
		Visibility.Slot = (bHasKey || Subject.Actor) ? INDEX_NONE : Slot;
	}

	static float DampAxis(float Current, float Goal, float AwayTime, float ReturnTime, float DeltaTime)
	{
		const float Time = FMath::Abs(Goal) > FMath::Abs(Current) ? AwayTime : ReturnTime;
		return Current + (Goal - Current) * ACFCameraMath::ExpAlpha(Time, DeltaTime);
	}
}

FACFCameraPose FACFCameraConstraintSolver::ApplyOrbitCorrection(const FACFCameraPose& Pose, const FVector& Pivot, const FVector& Correction)
{
	if (Correction.IsNearlyZero(1e-4))
	{
		return Pose;
	}
	const FVector Arm = Pose.Location - Pivot;
	if (Arm.IsNearlyZero(1e-3))
	{
		return Pose;
	}
	FQuat Rotation = FQuat::Identity;
	const FVector PitchAxis = FVector::CrossProduct(Arm, FVector::UpVector); // 正の角度でカメラが上がる
	if (!FMath::IsNearlyZero(Correction.Y) && !PitchAxis.IsNearlyZero(1e-3))
	{
		Rotation = FQuat(PitchAxis.GetUnsafeNormal(), FMath::DegreesToRadians(Correction.Y));
	}
	if (!FMath::IsNearlyZero(Correction.X))
	{
		Rotation = FQuat(FVector::UpVector, FMath::DegreesToRadians(Correction.X)) * Rotation;
	}
	FACFCameraPose Out = Pose;
	Out.Location = Pivot + Rotation.RotateVector(Arm) * (1.0 - FMath::Clamp(static_cast<double>(Correction.Z), 0.0, 0.95));
	// 視点はアームと一緒に回る（固い軌道）ので、ピボットは画面の同じ場所に留まる。
	Out.Rotation = (Rotation * Pose.Rotation.Quaternion()).Rotator();
	Out.Rotation.Roll = Pose.Rotation.Roll;
	return Out;
}

void FACFCameraConstraintSolver::Deocclude(const FACFCameraDeoccluderSettings& Settings, const FVector& Pivot, const FACFCameraFramingSubjects& Subjects,
	float DeltaTime, FACFCameraDeoccluderState& State, const FACFCameraSolverQueries& Queries, FACFCameraPose& InOutPose, FACFCameraSolverReport& Report)
{
	using namespace ACFSolver;
	ACF_PROFILE_SCOPE(Deocclude);
	ACF_PROFILE_PURPOSE(DeoccluderCheck);
	FChecked Checked;
	SelectSubjects(Subjects, Settings.MaxCheckedSubjects, Checked);
	Report.NumCheckedSubjects = Checked.Num;
	const FACFCameraPose Input = InOutPose;

	// 補正の Collision 後のカメラからの見え方。ビット k = 確かめた被写体 k が遮られている。
	auto Evaluate = [&](const FVector& Correction) -> uint32
	{
		const FACFCameraPose Candidate = ApplyOrbitCorrection(Input, Pivot, Correction);
		const FVector Camera = Queries.Collide(Pivot, Candidate.Location);
		++Report.NumTraces;
		uint32 Mask = 0;
		for (int32 K = 0; K < Checked.Num; ++K)
		{
			const FACFCameraFramingSubject& Subject = Subjects[Checked.Index[K]];
			const bool bBlocked = Queries.IsBlocked(Camera, Subject);
			++Report.NumTraces;
			Mask |= bBlocked ? (1u << K) : 0u;
#if !UE_BUILD_SHIPPING
			if (Report.NumDebugLines < FACFCameraSolverReport::MaxDebugLines && Correction.Equals(State.Goal))
			{
				Report.DebugFrom[Report.NumDebugLines] = Camera;
				Report.DebugTo[Report.NumDebugLines] = Subject.Location;
				Report.DebugBlocked[Report.NumDebugLines] = bBlocked;
				++Report.NumDebugLines;
			}
#endif
		}
		return Mask;
	};
	auto Score = [&](uint32 Mask, bool& bOutPlayerVisible) -> double
	{
		double Value = 0.0;
		bOutPlayerVisible = true;
		for (int32 K = 0; K < Checked.Num; ++K)
		{
			const FACFCameraFramingSubject& Subject = Subjects[Checked.Index[K]];
			const bool bVisible = (Mask & (1u << K)) == 0;
			if (Subject.bIsPlayer)
			{
				bOutPlayerVisible &= bVisible;
				Value += bVisible ? 1000.0 : 0.0;
			}
			else
			{
				Value += bVisible ? FMath::Max(Subject.Weight, 0.01f) : 0.0;
			}
		}
		return Value;
	};

	// 目標の補正での見え方（判断は目標を使い、そこへ移っていく途中のカメラは使わない）。
	const uint32 GoalMask = Checked.Num > 0 ? Evaluate(State.Goal) : 0u;

	// 被写体ごとのヒステリシス（状態は識別情報で照合する。破棄された被写体はそのまま消える）。
	FACFCameraDeoccluderState::FSubjectVisibility Next[FACFCameraDeoccluderState::MaxSubjects];
	bool bConfirmed = false;
	for (int32 K = 0; K < Checked.Num; ++K)
	{
		const FACFCameraFramingSubject& Subject = Subjects[Checked.Index[K]];
		FACFCameraDeoccluderState::FSubjectVisibility Visibility;
		SetKey(Visibility, Subject, Checked.Index[K]);
		for (int32 P = 0; P < State.NumSubjects; ++P)
		{
			if (State.Subjects[P].SameSubject(Visibility))
			{
				Visibility = State.Subjects[P];
				break;
			}
		}
		if (GoalMask & (1u << K))
		{
			if (DeltaTime > 0.f)
			{
				Visibility.BlockedTime += DeltaTime;
			}
			Visibility.bOccluded |= Visibility.BlockedTime >= Settings.OccludedDelay;
		}
		else
		{
			Visibility.BlockedTime = 0.f;
			Visibility.bOccluded = false;
		}
		bConfirmed |= Visibility.bOccluded;
		Next[K] = Visibility;
	}
	for (int32 K = 0; K < Checked.Num; ++K)
	{
		State.Subjects[K] = Next[K];
	}
	State.NumSubjects = Checked.Num;
	if (DeltaTime > 0.f)
	{
		State.TimeSinceSearch += DeltaTime;
	}

	// 探索（遮られていると確かめたときだけ。解決できない間は頻度を抑える）。カメラの動きの順。
	if (bConfirmed && DeltaTime > 0.f && State.TimeSinceSearch >= Settings.RetryInterval)
	{
		Report.bSearched = true;
		State.TimeSinceSearch = 0.f;
		ACF_PROFILE_PURPOSE(DeoccluderSearch);
		const float H = Settings.MaxYawOffset;
		const float P = Settings.MaxPitchOffset;
		const float L = Settings.MaxPullIn;
		const float Side = State.Goal.X < 0.f ? -1.f : 1.f; // 既に回した方へ回し続ける（安定のため）
		const FVector Candidates[] = {
			FVector(Side * H * 0.5f, 0, 0), FVector(-Side * H * 0.5f, 0, 0), FVector(0, P * 0.5f, 0), FVector(0, 0, L * 0.5f),
			FVector(Side * H * 0.5f, P * 0.5f, 0), FVector(-Side * H * 0.5f, P * 0.5f, 0),
			FVector(Side * H, 0, 0), FVector(-Side * H, 0, 0), FVector(0, P, 0), FVector(0, 0, L),
		};
		bool bGoalPlayerVisible = true;
		double BestScore = Score(GoalMask, bGoalPlayerVisible);
		FVector Best = State.Goal;
		uint32 BestMask = GoalMask;
		for (const FVector& Candidate : Candidates)
		{
			if (Candidate.IsNearlyZero() || Candidate.Equals(State.Goal))
			{
				continue; // その軸の上限が 0、または既に評価した
			}
			const uint32 Mask = Evaluate(Candidate);
			bool bPlayerVisible = true;
			const double Value = Score(Mask, bPlayerVisible);
			if (Value > BestScore + 1e-6)
			{
				BestScore = Value;
				Best = Candidate;
				BestMask = Mask;
			}
			if (Mask == 0)
			{
				break; // 全員見える: 一番安く全てを解く答え
			}
		}
		State.Goal = Best;
		State.Unresolved = 0;
		State.bPlayerUnresolved = false;
		for (int32 K = 0; K < Checked.Num; ++K)
		{
			if (BestMask & (1u << K))
			{
				++State.Unresolved;
				State.bPlayerUnresolved |= Subjects[Checked.Index[K]].bIsPlayer;
			}
		}
	}
	else if (!bConfirmed)
	{
		State.Unresolved = 0;
		State.bPlayerUnresolved = false;
	}

	// 戻す: 補正していないカメラが ClearDelay の間見通せ続けたら、ゆっくりそこへ戻る。
	if (!bConfirmed && !State.Goal.IsNearlyZero())
	{
		const uint32 BaseMask = Evaluate(FVector::ZeroVector);
		State.BaseClearTime = BaseMask == 0 ? State.BaseClearTime + FMath::Max(DeltaTime, 0.f) : 0.f;
		if (State.BaseClearTime >= Settings.ClearDelay)
		{
			State.Goal = FVector::ZeroVector;
			State.BaseClearTime = 0.f;
		}
	}
	else
	{
		State.BaseClearTime = 0.f;
	}

	// Damping した補正（補正へは CorrectionDampingTime、無しへ戻るのは ReturnDampingTime）。
	if (DeltaTime > 0.f)
	{
		State.Current.X = DampAxis(State.Current.X, State.Goal.X, Settings.CorrectionDampingTime, Settings.ReturnDampingTime, DeltaTime);
		State.Current.Y = DampAxis(State.Current.Y, State.Goal.Y, Settings.CorrectionDampingTime, Settings.ReturnDampingTime, DeltaTime);
		State.Current.Z = DampAxis(State.Current.Z, State.Goal.Z, Settings.CorrectionDampingTime, Settings.ReturnDampingTime, DeltaTime);
	}
	InOutPose = ApplyOrbitCorrection(Input, Pivot, State.Current);
	Report.Correction = State.Current;
	Report.NumOccluded = State.Unresolved;
	Report.bPlayerOccluded = State.bPlayerUnresolved;
}

void FACFCameraConstraintSolver::RecoverFraming(const FACFCameraFramingRecoverySettings& Settings, const FACFCameraFramingSubjects& Subjects, const FVector2D& FramingSize,
	float AspectRatio, float DeltaTime, FACFCameraFramingRecoveryState& State, FACFCameraPose& InOutPose, FACFCameraSolverReport& Report, float HorizontalFovScale)
{
	ACF_PROFILE_SCOPE(FramingRecovery);
	const float InFov = InOutPose.FieldOfView;
	double GoalFov = InFov;
	FVector2D GoalRotation = FVector2D::ZeroVector;
	if (Settings.bEnabled && !Subjects.IsEmpty())
	{
		const double Cap = FMath::Max(static_cast<double>(InFov), FMath::Min(static_cast<double>(Settings.MaxFieldOfView), static_cast<double>(InFov + Settings.MaxFieldOfViewIncrease)));
		const double Required = UACFCameraNode_GroupFraming::ComputeRequiredFov(Subjects, InOutPose.Location, InOutPose.Rotation, AspectRatio, FramingSize, 0.f, 170.f, HorizontalFovScale);
		if (Required > InFov + 0.05)
		{
			GoalFov = FMath::Min(Required, Cap);
			Report.bFramingLimited = Required > Cap + 0.05;
		}

		// プレイヤーのための最後の手段（優先度 2）: 目標の FOV でも構図の範囲から外れているなら、プレイヤーの方へ回す。
		if (Settings.bKeepPlayerOnScreen)
		{
			const ACFFraming::FLens Lens = ACFFraming::MakeLens(static_cast<float>(GoalFov), AspectRatio, HorizontalFovScale);
			const FVector2D Half(FMath::Clamp(FramingSize.X, 0.05, 1.0) * 0.5, FMath::Clamp(FramingSize.Y, 0.05, 1.0) * 0.5);
			for (const FACFCameraFramingSubject& Subject : Subjects)
			{
				if (!Subject.bIsPlayer || FVector::Dist(Subject.Location, InOutPose.Location) <= Subject.Radius)
				{
					continue; // プレイヤーではない、またはカメラがプレイヤーの球の中にある（視界を埋めている）
				}
				FVector2D Screen;
				double Depth = 0.0;
				const bool bInFront = ACFFraming::Project(InOutPose.Location, InOutPose.Rotation, Lens, Subject.Location, Screen, Depth);
				if (bInFront && FMath::Abs(Screen.X) <= Half.X && FMath::Abs(Screen.Y) <= Half.Y)
				{
					break;
				}
				const FVector2D Desired = bInFront
					? FVector2D(FMath::Clamp(Screen.X, -Half.X * 0.9, Half.X * 0.9), FMath::Clamp(Screen.Y, -Half.Y * 0.9, Half.Y * 0.9))
					: FVector2D(0.0, -Half.Y * 0.9);
				const FRotator Aimed = ACFFraming::AimAt(InOutPose.Rotation, InOutPose.Location, Lens, Subject.Location, Desired);
				const float Max = Settings.MaxPlayerRotation;
				GoalRotation.X = FMath::Clamp(FRotator::NormalizeAxis(Aimed.Yaw - InOutPose.Rotation.Yaw), -Max, Max);
				GoalRotation.Y = FMath::Clamp(Aimed.Pitch - InOutPose.Rotation.Pitch, -Max, Max);
				Report.bPlayerRotationCorrected = true;
				break;
			}
		}
	}

	const float GoalDelta = static_cast<float>(GoalFov - InFov);
	if (!State.bInitialized)
	{
		State.FovDelta = GoalDelta;
		State.Rotation = GoalRotation;
		State.bInitialized = true;
	}
	else if (DeltaTime > 0.f)
	{
		State.FovDelta = ACFSolver::DampAxis(State.FovDelta, GoalDelta, Settings.WidenDampingTime, Settings.NarrowDampingTime, DeltaTime);
		State.Rotation.X = ACFSolver::DampAxis(State.Rotation.X, GoalRotation.X, Settings.WidenDampingTime, Settings.NarrowDampingTime, DeltaTime);
		State.Rotation.Y = ACFSolver::DampAxis(State.Rotation.Y, GoalRotation.Y, Settings.WidenDampingTime, Settings.NarrowDampingTime, DeltaTime);
	}
	InOutPose.FieldOfView = FMath::Clamp(InFov + State.FovDelta, 1.f, 170.f);
	InOutPose.Rotation.Yaw += State.Rotation.X;
	InOutPose.Rotation.Pitch = FMath::Clamp(InOutPose.Rotation.Pitch + State.Rotation.Y, -89.f, 89.f);
	Report.FovRecovery = State.FovDelta;
}
