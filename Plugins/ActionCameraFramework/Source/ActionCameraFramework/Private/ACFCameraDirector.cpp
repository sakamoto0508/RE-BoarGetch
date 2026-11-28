#include "ACFCameraDirector.h"
#include "ACFCameraNode.h"
#include "ACFCameraPreset.h"
#include "ACFCameraSettings.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "Engine/World.h"

namespace ACFDirector
{
	/** プロセス全体で共有する。古いハンドルが新しい要求と重ならないように（Director をまたいでも）。 */
	static int32 GNextRequestId = 0;

	static int32 AllocateRequestId()
	{
		if (GNextRequestId == MAX_int32)
		{
			GNextRequestId = 0;
		}
		return ++GNextRequestId;
	}

	static void LogEvent(const FString& Message)
	{
		if (GetDefault<UACFCameraSettings>()->bLogRequests)
		{
			UE_LOG(LogActionCamera, Log, TEXT("%s"), *Message);
		}
		else
		{
			UE_LOG(LogActionCamera, Verbose, TEXT("%s"), *Message);
		}
	}

	static FString Describe(const FACFCameraRequestEntry& Entry)
	{
		return FString::Printf(TEXT("%s '%s' preset=%s priority=%d"),
			*Entry.Handle.ToString(), *Entry.Params.DebugName.ToString(),
			*GetNameSafe(Entry.Rig.GetPreset()), Entry.Params.Priority);
	}
}

// -------------------------------------------------------------------------------------------------
// Requests

FACFCameraRequestHandle UACFCameraDirector::AddRequest(const UACFCameraPreset* Preset, const FACFCameraRequestParams& Params)
{
	if (!Preset)
	{
		UE_LOG(LogActionCamera, Warning, TEXT("AddRequest '%s' rejected: preset is null."), *Params.DebugName.ToString());
		return FACFCameraRequestHandle();
	}

	FACFCameraRequestEntry& Entry = Requests.AddDefaulted_GetRef();
	Entry.Handle = FACFCameraRequestHandle(ACFDirector::AllocateRequestId());
	Entry.Params = Params;
	Entry.Params.MoveIgnoredActorsToWeak(); // Director は World の Actor への強参照を持たない
	Entry.Rig.Initialize(Preset);
	Entry.Sequence = NextSequence++;
	// 「明示的に null」は Instigator が渡されなかったことを意味する。既に死んでいる Instigator も追跡しているとみなすので、
	// そのような要求はずっと残らず、次の評価で整理される。
	Entry.bTracksInstigator = !Params.Instigator.IsExplicitlyNull();

	ACFDirector::LogEvent(FString::Printf(TEXT("AddRequest %s"), *ACFDirector::Describe(Entry)));
	return Entry.Handle;
}

bool UACFCameraDirector::RemoveRequest(FACFCameraRequestHandle Handle, const FACFCameraBlendSettings* BlendOutOverride, bool bOverrideAnyReturn)
{
	const int32 Index = FindRequestIndex(Handle);
	if (Index == INDEX_NONE)
	{
		return false;
	}

	ACFDirector::LogEvent(FString::Printf(TEXT("RemoveRequest %s"), *ACFDirector::Describe(Requests[Index])));
	if (bOverrideAnyReturn && BlendOutOverride && Handle == ActiveHandle)
	{
		PendingReturnBlend = *BlendOutOverride;
		bHasPendingReturnBlend = true;
	}
	if (Handle == ActiveHandle || Handle == Transition.LiveSource)
	{
		// まだ画面に出ている（有効か、ブレンドの生きている出ていく側）: それを置き換えるブレンドが終わるまで Rig を生かしておく。
		RetireActiveEntry(Index, Handle == ActiveHandle ? BlendOutOverride : nullptr);
	}
	else
	{
		Requests.RemoveAt(Index);
	}
	return true;
}

void UACFCameraDirector::RemoveAllRequests(bool bImmediate)
{
	if (bImmediate)
	{
		Requests.Reset();
		RetiredRequests.Reset();
		ActiveHandle.Invalidate();
		Transition = FTransition();
		LastResult.Weight = 0.f;
		LastResult.RequestWeight = 0.f;
		LastResult.ActiveRequest.Invalidate();
		LastResult.bIsBlending = false;
		LastResult.BlendAlpha = 1.f;
		LastResult.NumRequests = 0;
		LastEvaluatedFrame = MAX_uint64; // このフレームの次の評価がキャッシュを使ってはいけない
		OutputConstraint.bValid = false;
		bHasPendingReturnBlend = false;
		bHasPendingEntryBlend = false;
	}
	else
	{
		for (int32 Index = Requests.Num() - 1; Index >= 0; --Index)
		{
			const FACFCameraRequestHandle Handle = Requests[Index].Handle;
			if (Handle == ActiveHandle || Handle == Transition.LiveSource)
			{
				RetireActiveEntry(Index, nullptr);
			}
		}
		Requests.Reset();
	}
	ACFDirector::LogEvent(FString::Printf(TEXT("RemoveAllRequests immediate=%d"), bImmediate ? 1 : 0));
}

bool UACFCameraDirector::SetRequestTargets(FACFCameraRequestHandle Handle, const FACFCameraTarget& FollowTarget, const FACFCameraTarget& LookAtTarget)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry)
	{
		return false;
	}
	// ノードは識別情報の変化に気づき、Damping をリセットする（レベルをまたいで滑らない）。
	Entry->Params.FollowTarget = FollowTarget;
	Entry->Params.LookAtTarget = LookAtTarget;
	return true;
}

bool UACFCameraDirector::SetRequestLookAtTarget(FACFCameraRequestHandle Handle, const FACFCameraTarget& LookAtTarget)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry)
	{
		return false;
	}
	Entry->Params.LookAtTarget = LookAtTarget;
	ACFDirector::LogEvent(FString::Printf(TEXT("SetLookAtTarget %s -> %s"), *ACFDirector::Describe(*Entry),
		*GetNameSafe(LookAtTarget.Component.IsValid() ? static_cast<const UObject*>(LookAtTarget.Component.Get()) : LookAtTarget.Actor.Get())));
	return true;
}

bool UACFCameraDirector::AddGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTargetGroupMember& Member)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry || !Member.Target.IsSet())
	{
		return false;
	}
	Entry->Params.TargetGroup.AddOrUpdate(Member);
	return true;
}

bool UACFCameraDirector::RemoveGroupMember(FACFCameraRequestHandle Handle, const FACFCameraTarget& Target)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	return Entry && Entry->Params.TargetGroup.Remove(Target);
}

bool UACFCameraDirector::SetGroupMembers(FACFCameraRequestHandle Handle, const TArray<FACFCameraTargetGroupMember>& Members)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry)
	{
		return false;
	}
	Entry->Params.TargetGroup.Members = Members;
	return true;
}

bool UACFCameraDirector::SetRequestDeoccluderEnabled(FACFCameraRequestHandle Handle, bool bEnabled)
{
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry)
	{
		return false;
	}
	Entry->Params.bEnableDeoccluder = bEnabled;
	return true;
}

const FACFCameraTargetGroup* UACFCameraDirector::GetGroup(FACFCameraRequestHandle Handle) const
{
	auto Matches = [Handle](const FACFCameraRequestEntry& Entry) { return Entry.Handle == Handle; };
	const FACFCameraRequestEntry* Entry = Handle.IsValid() ? Requests.FindByPredicate(Matches) : nullptr;
	if (!Entry && Handle.IsValid())
	{
		Entry = RetiredRequests.FindByPredicate(Matches);
	}
	return Entry ? &Entry->Params.TargetGroup : nullptr;
}

bool UACFCameraDirector::HasRequest(FACFCameraRequestHandle Handle) const
{
	return FindRequestIndex(Handle) != INDEX_NONE;
}

// -------------------------------------------------------------------------------------------------
// 出力の抑制

void UACFCameraDirector::SuppressOutput(const UObject* Source, float BlendTime)
{
	if (!Source)
	{
		UE_LOG(LogActionCamera, Warning, TEXT("SuppressOutput ignored: source is null."));
		return;
	}
	if (!SuppressionSources.Add(Source))
	{
		return; // 既に抑制している
	}
	if (SuppressionSources.Num() == 1)
	{
		bSuppressionDirty = true;
		PendingSuppressionBlendTime = BlendTime;
	}
	ACFDirector::LogEvent(FString::Printf(TEXT("SuppressOutput by %s (blend %.2fs)"), *GetNameSafe(Source), BlendTime));
}

bool UACFCameraDirector::ReleaseOutputSuppression(const UObject* Source, float BlendTime)
{
	if (!SuppressionSources.Remove(Source))
	{
		return false;
	}
	if (SuppressionSources.IsEmpty())
	{
		bSuppressionDirty = true;
		PendingSuppressionBlendTime = BlendTime;
	}
	ACFDirector::LogEvent(FString::Printf(TEXT("ReleaseOutputSuppression by %s (blend %.2fs)"), *GetNameSafe(Source), BlendTime));
	return true;
}

void UACFCameraDirector::PruneLostSuppressionSources()
{
	if (SuppressionSources.Prune() && SuppressionSources.IsEmpty())
	{
		// 持ち主（例: シーケンスの Actor）が解放せずに消えた: すぐに画面の握り方を戻す。
		bSuppressionDirty = true;
		PendingSuppressionBlendTime = 0.f;
		ACFDirector::LogEvent(TEXT("Output suppression released (source lost)"));
	}
}

// -------------------------------------------------------------------------------------------------
// カメラの補助の抑制

bool FACFCameraSourceSet::PruneWorld(const UWorld* World)
{
	return Sources.RemoveAll([World](const TWeakObjectPtr<const UObject>& Entry)
	{
		const UObject* Object = Entry.Get();
		if (!Object)
		{
			return true;
		}
		const UWorld* SourceWorld = Object->GetWorld();
		if (!SourceWorld)
		{
			return false; // World に属さない（サブシステム、GameInstance、Asset）: 自分が破棄されたときだけ解除する
		}
		return !SourceWorld->IsInitialized() || SourceWorld->bIsTearingDown || (World && SourceWorld != World);
	}) > 0;
}

void UACFCameraDirector::SuppressAssistance(const UObject* Source)
{
	if (!Source)
	{
		UE_LOG(LogActionCamera, Warning, TEXT("SuppressCameraAssistance ignored: source is null."));
		return;
	}
	if (AssistanceSuppressionSources.Add(Source))
	{
		ACFDirector::LogEvent(FString::Printf(TEXT("SuppressCameraAssistance by %s (%d source(s))"), *GetNameSafe(Source), AssistanceSuppressionSources.Num()));
	}
}

bool UACFCameraDirector::ReleaseAssistanceSuppression(const UObject* Source)
{
	if (!AssistanceSuppressionSources.Remove(Source))
	{
		return false;
	}
	ACFDirector::LogEvent(FString::Printf(TEXT("ReleaseCameraAssistanceSuppression by %s (%d source(s) left)"), *GetNameSafe(Source), AssistanceSuppressionSources.Num()));
	return true;
}

void UACFCameraDirector::StartSuppressionFade(float BlendTime)
{
	SuppressionFade.From = SuppressionFade.Value;
	SuppressionFade.To = SuppressionSources.IsEmpty() ? 1.f : 0.f;
	if (!FMath::IsFinite(BlendTime))
	{
		// 無限・NaN のフェードは終わらないため。
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, TEXT("output suppression blend time"), TEXT("cut"));
		BlendTime = 0.f;
	}
	SuppressionFade.Duration = FMath::Max(BlendTime, 0.f);
	SuppressionFade.Elapsed = 0.f;
	if (SuppressionFade.Duration <= 0.f)
	{
		SuppressionFade.Value = SuppressionFade.To;
	}
}

float UACFCameraDirector::AdvanceSuppressionFade(float DeltaTime)
{
	FFade& Fade = SuppressionFade;
	if (Fade.Value != Fade.To)
	{
		Fade.Elapsed += FMath::Max(DeltaTime, 0.f);
		const float T = Fade.Duration > 0.f ? Fade.Elapsed / Fade.Duration : 1.f;
		Fade.Value = T >= 1.f ? Fade.To : FMath::Lerp(Fade.From, Fade.To, FMath::InterpEaseInOut(0.f, 1.f, T, 2.f));
	}
	return Fade.Value;
}

// -------------------------------------------------------------------------------------------------
// Evaluation

const FACFCameraEvaluationResult& UACFCameraDirector::Evaluate(const FACFCameraEvaluationContext& InContext)
{
	const bool bSameFrame = InContext.FrameNumber == LastEvaluatedFrame;
	const bool bUpgradeZeroDelta = bSameFrame && LastEvaluatedDeltaTime <= 0.f && InContext.DeltaTime > 0.f;
	if (bSameFrame && !bUpgradeZeroDelta)
	{
		return LastResult;
	}
	// 評価している間は、この Director が健全性の報告先になる（対象・ノードの報告はここに届く）。
	FACFCameraHealth::FActiveScope HealthScope(&Health);
	if (Health.OwnerName.IsEmpty())
	{
		Health.OwnerName = FString::Printf(TEXT("%s.%s"), *GetNameSafe(GetOuter()), *GetName());
	}
	Health.CurrentFrame = InContext.FrameNumber;
	Health.CurrentRequest = ActiveHandle;
#if ACF_WITH_PROFILER
	// 計測だけ（結果は変えない）: 評価全体の間、このプレイヤーの Profiler を有効にする。
	SyncProfiler();
	FACFCameraProfiler::FActiveScope ProfileActive(&Profiler, InContext.FrameNumber, InContext.DeltaTime, /*bIsEvaluation*/ true, InContext.bOutputBypassed);
#endif
	ACF_PROFILE_SCOPE(Evaluate);
	LastRigEvaluationCount = 0;

	// 1段目（入力）: カメラの入力は時間の進む評価だけが使う。こうして、差分 0 の呼び出し（InitializeFor）の後に同じフレームで
	// 実際の呼び出しが来ても入力を失ったり2回使ったりせず、キャッシュした繰り返しの呼び出しはそれを二度と見ない。
	FACFCameraEvaluationContext Context = InContext;
	SanitizeContext(Context); // 経過時間、UE のカメラの姿勢、Control Rotation
	Context.Combat = CombatState;
	if (Context.DeltaTime > 0.f)
	{
		Context.CameraInput = PendingInputDelta + InputRate * Context.DeltaTime;
		Context.CameraInputDelta = PendingInputDelta; // 単位の種類ごと（マウスの移動量・スティックの速さ）
		Context.CameraInputRate = InputRate;
		PendingInputDelta = FVector2D::ZeroVector;
		InputRate = FVector2D::ZeroVector;
	}
	else
	{
		Context.CameraInput = FVector2D::ZeroVector;
		Context.CameraInputDelta = FVector2D::ZeroVector;
		Context.CameraInputRate = FVector2D::ZeroVector;
	}

	// 2a段目: カメラのシーケンス（フィニッシャー）は1フレームに1回進み、ショットの要求をここで切り替える。そのため下で選ぶ要求は、
	// 既にこのフレームのショットを反映している。
	{
		ACF_PROFILE_SCOPE(SequenceTick);
		Sequences.Tick(*this, Context);
	}

	// 2段目: どの要求が画面を握るか、誰が出力を持つかを決める。
	int32 BestIndex = INDEX_NONE;
	{
	ACF_PROFILE_SCOPE(ResolveRequests);
	PruneLostInstigators();
	PruneLostSuppressionSources();
	if (bSuppressionDirty)
	{
		StartSuppressionFade(PendingSuppressionBlendTime);
		bSuppressionDirty = false;
	}
	// 破棄された止め元・別の World の止め元による補助の抑制は、ここで終わる（フェードするものは無い）。
	if (!AssistanceSuppressionSources.IsEmpty() && AssistanceSuppressionSources.PruneWorld(Context.World))
	{
		ACFDirector::LogEvent(FString::Printf(TEXT("Camera assistance suppression: lost source(s) dropped (%d left)"), AssistanceSuppressionSources.Num()));
	}
	Context.bAssistanceSuppressed = !AssistanceSuppressionSources.IsEmpty();
	Context.bOutputSuppressed = IsOutputSuppressed();
	BestIndex = FindBestRequestIndex();
	const FACFCameraRequestHandle BestHandle = BestIndex != INDEX_NONE ? Requests[BestIndex].Handle : FACFCameraRequestHandle();
	if (BestHandle != ActiveHandle)
	{
		BeginTransition(BestIndex, Context);
	}

	// 外部カメラ（Sequencer など）からの復帰ブレンド。上の遷移より後に置くので、復帰と同じフレームに
	// 有効な要求が替わっていても「外部の最終姿勢 → 新しく有効になった要求」になる。
	if (bHasPendingEntryBlend)
	{
		bHasPendingEntryBlend = false;
		if (ActiveHandle.IsValid() && !PendingEntryBlend.IsCut())
		{
			Transition.FromPose = PendingEntryPose;
			Transition.FromWeight = 1.f; // 直前の画面は 100% 外部カメラ
			Transition.ToWeight = 1.f;
			Transition.Elapsed = 0.f;
			Transition.LiveSource.Invalidate();
			Transition.bBlendPose = true;
			Transition.bActive = true;
			TransitionBlend = PendingEntryBlend;
			RetiredRequests.Reset();
			ACFDirector::LogEvent(FString::Printf(TEXT("BlendFromPose -> %s (blend %.2fs)"), *ActiveHandle.ToString(), TransitionBlend.Duration));
		}
	}
	} // ResolveRequests

	// 4段目（時間）: このフレームのトランジションを1回進める。
	const float Alpha = AdvanceTransition(Context.DeltaTime);
	FACFCameraRequestEntry* LiveSource = Transition.bActive ? FindLiveEntry(Transition.LiveSource) : nullptr;

	// 3段目: 上流の UE の姿勢から始めて、Rig（Body + Aim）を評価する。
	FACFCameraRigScratch TargetScratch;
	FACFCameraRigScratch SourceScratch;
	FACFCameraRequestEntry* TargetEntry = nullptr;
	FACFCameraPose TargetPose;
	if (BestIndex != INDEX_NONE)
	{
		TargetEntry = &Requests[BestIndex];
		TargetPose = EvaluateEntry(*TargetEntry, Context, TargetScratch, /*bInControl*/ true);
	}
	else if (LiveSource)
	{
		// 生きている元から UE へブレンドで戻る: 解放されたカメラは、フェードする間も動き続ける。
		TargetEntry = LiveSource;
		TargetPose = EvaluateEntry(*LiveSource, Context, TargetScratch, /*bInControl*/ false); // 解放されたものなので、補助は掛けない
	}
	else
	{
		TargetPose = LastBlendedPose; // スナップショットから UE へブレンドで戻る: 最後の姿勢（エフェクトなし）を保つ
	}

	// 4段目（合成）: 要求の間のブレンド。
	FACFCameraEvaluationResult Result;
	const bool bBlendingPose = Transition.bActive && Transition.bBlendPose;
	if (bBlendingPose)
	{
		const bool bLiveBlend = LiveSource && LiveSource != TargetEntry;
		const FACFCameraPose SourcePose = bLiveBlend ? EvaluateEntry(*LiveSource, Context, SourceScratch, /*bInControl*/ false) : Transition.FromPose;
		Result.Pose = FACFCameraPose::Blend(SourcePose, TargetPose, Alpha);
		if (bLiveBlend && SourceScratch.bHasPivot && TargetScratch.bHasPivot)
		{
			// ブレンドしたカメラの Collision は、ブレンドしたピボットから Sweep する。
			TargetScratch.Pivot = FMath::Lerp(SourceScratch.Pivot, TargetScratch.Pivot, static_cast<double>(Alpha));
		}
	}
	else
	{
		Result.Pose = TargetPose;
	}
	Health.CurrentRequest = ActiveHandle;

	// ブレンドした姿勢は次のトランジションの元になる（LastBlendedPose）: 無効なものは保存しない。
	bool bHasValidOutput = !bUpstreamUnusable;
	if (bHasValidOutput && !ACFCameraValidation::IsValidPose(Result.Pose))
	{
		bHasValidOutput = RepairPose(Result.Pose, Context, TEXT("request blend"));
	}

	// 5a段目: エフェクト。1フレームに1回（フレームのガードの中で）評価する。位置は Collision の前。
	if (bHasValidOutput)
	{
		LastBlendedPose = Result.Pose;
	}
	const FACFCameraPose EffectCamera = Result.Pose;
	{
		ACF_PROFILE_SCOPE(Effects);
		Effects.Evaluate(Context, EffectCamera);
		Effects.ApplyPreCollision(Result.Pose, EffectCamera);
	}
	if (bHasValidOutput && !ACFCameraValidation::IsValidPose(Result.Pose))
	{
		Result.Pose = EffectCamera; // このフレームの位置のエフェクトを捨てる
		Health.Report(EACFCameraHealthIssue::InvalidEffectOutput, NAME_None, TEXT("location effects (pre-collision)"), TEXT("effects dropped for this frame"));
	}

	// 5段目（最終の姿勢の補正）: 画面を握っているカメラの PostBlend のノード（Collision）。位置のエフェクトはすぐ上で適用したので、
	// Collision はそれも壁の外に保つ。回転・FOV のエフェクトはその後（5c）。
	// ブレンド中は、入ってくるカメラの PostBlend のノードを最初のフレームから使う。
	if (TargetEntry && TargetEntry->Rig.HasPostBlendNodes())
	{
		ACF_PROFILE_SCOPE(PostBlend);
		const FACFCameraNodeContext PostContext(Context, TargetEntry->Params);
		PostContext.Scratch = TargetScratch;
		Health.CurrentRequest = TargetEntry->Handle;
		TargetEntry->Rig.EvaluatePostBlend(PostContext, Result.Pose);
		Health.CurrentRequest = ActiveHandle;
		TargetScratch = PostContext.Scratch;
	}
	// 出力のガードは毎フレームこのピボットから Sweep するので、無効なものだとカメラが NaN へ動いてしまう。
	OutputConstraint.bValid = TargetScratch.Constraint.bValid && ACFCameraValidation::IsFinite(TargetScratch.Constraint.Pivot)
		&& FMath::IsFinite(TargetScratch.Constraint.ProbeRadius);
	if (OutputConstraint.bValid)
	{
		OutputConstraint.Pivot = TargetScratch.Constraint.Pivot;
		OutputConstraint.ProbeRadius = TargetScratch.Constraint.ProbeRadius;
		OutputConstraint.Channel = TargetScratch.Constraint.Channel;
		OutputConstraint.IgnoredActors.Reset();
		for (const AActor* Actor : TargetScratch.Constraint.IgnoredActors)
		{
			OutputConstraint.IgnoredActors.Add(Actor);
		}
	}
	// 5c段目: Collision の後の回転・FOV のエフェクト（カメラは動かさない）。照準用の姿勢はそれを含まない。
	const FACFCameraPose AimSource = Result.Pose;
	const UACFCameraSettings* Settings = GetDefault<UACFCameraSettings>();
	{
		ACF_PROFILE_SCOPE(Effects);
		Effects.ApplyPostCollision(Result.Pose, Settings->EffectFovMin, Settings->EffectFovMax);
	}
	if (bHasValidOutput && !ACFCameraValidation::IsValidPose(Result.Pose))
	{
		Result.Pose = AimSource; // このフレームの回転・FOV のエフェクトを捨てる
		Health.Report(EACFCameraHealthIssue::InvalidEffectOutput, NAME_None, TEXT("rotation / FOV effects (post-collision)"), TEXT("effects dropped for this frame"));
	}
#if !UE_BUILD_SHIPPING
	LastDebug = TargetScratch.Debug;
#endif

	// 6段目: 最終の結果。
	// PCM の前の最後の関門。まだ無効なものは代わりの値（この状況の最後の正常な姿勢、無ければ UE のカメラ）に戻す。
	// 代わりが無ければ、ACF はこのフレームを出力しない（Weight 0）。
	if (bHasValidOutput && !ACFCameraValidation::IsValidPose(Result.Pose))
	{
		bHasValidOutput = RepairPose(Result.Pose, Context, TEXT("final pose"));
	}
	Result.Pose.FieldOfView = FMath::Max(Result.Pose.FieldOfView, ACFCameraValidation::MinFieldOfView); // UE 自身の下限
	Result.RequestWeight = Transition.bActive ? FMath::Lerp(Transition.FromWeight, Transition.ToWeight, Alpha) : Transition.ToWeight;
	const float OutputFactor = AdvanceSuppressionFade(Context.DeltaTime);
	Result.Weight = Result.RequestWeight * OutputFactor;
	if (!bHasValidOutput || !FMath::IsFinite(Result.Weight))
	{
		if (bHasValidOutput)
		{
			Health.Report(EACFCameraHealthIssue::InvalidFinalPose, NAME_None, TEXT("output weight"), TEXT("ACF output skipped (weight 0)"));
		}
		Result.Weight = 0.f;
		Result.RequestWeight = FMath::IsFinite(Result.RequestWeight) ? Result.RequestWeight : 0.f;
	}
	else
	{
		LastGoodPose = Result.Pose;
		bHasLastGoodPose = true;
	}
	Result.bOutputSuppressed = IsOutputSuppressed();
	Result.bOutputBypassed = Context.bOutputBypassed;
	Result.UpstreamPose = Context.UpstreamPose;
	Result.AimPose = FACFCameraPose::Blend(Context.UpstreamPose, AimSource, Result.Weight);
	if (!ACFCameraValidation::IsValidPose(Result.AimPose))
	{
		Result.AimPose = Result.Pose; // 無効な元からの照準用の姿勢（まれ: 代わりが無い・UE のカメラが無効）
	}
	Result.ActiveRequest = ActiveHandle;
	Result.bIsBlending = Transition.bActive;
	Result.BlendAlpha = Transition.bActive ? Alpha : 1.f;
	Result.NumRequests = Requests.Num();
	LastSolverReport = TargetScratch.bHasSolverReport ? TargetScratch.SolverReport : FACFCameraSolverReport();
	if (TargetScratch.bHasSolverReport)
	{
		Result.NumOccludedTargets = TargetScratch.SolverReport.NumOccluded;
		Result.bPlayerOccluded = TargetScratch.SolverReport.bPlayerOccluded;
		Result.bFramingLimited = TargetScratch.SolverReport.bFramingLimited;
	}
	Result.FrameNumber = Context.FrameNumber;
	Result.AspectRatio = Context.AspectRatio;
	Result.HorizontalFovScale = Context.HorizontalFovScale;

	LastResult = Result;
	LastEvaluatedFrame = Context.FrameNumber;
	LastEvaluatedDeltaTime = Context.DeltaTime;
	return LastResult;
}

FACFCameraPose UACFCameraDirector::EvaluateEntry(FACFCameraRequestEntry& Entry, const FACFCameraEvaluationContext& Context, FACFCameraRigScratch& OutScratch, bool bInControl)
{
	ACF_PROFILE_SCOPE(RigEvaluate);
	FACFCameraPose Pose = Context.UpstreamPose;
	FACFCameraNodeContext NodeContext(Context, Entry.Params);
	NodeContext.bInControl = bInControl; // 補助するのは画面を握っている要求だけ
	Health.CurrentRequest = Entry.Handle; // ノードの報告はこの要求の名前を出す
	Entry.Rig.Evaluate(NodeContext, Pose);
	OutScratch = NodeContext.Scratch;
	++LastRigEvaluationCount;
	return Pose;
}

// -------------------------------------------------------------------------------------------------
// 入力・実行時の命令

void UACFCameraDirector::AddCameraInput(const FVector2D& Delta)
{
	if (!ACFCameraValidation::IsFinite(Delta))
	{
		// NaN の差分が1つでもあると、軌道の状態にずっと残ってしまうため。
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, TEXT("camera input delta"), TEXT("input ignored"));
		return;
	}
	PendingInputDelta += Delta;
}

void UACFCameraDirector::SetCameraInputRate(const FVector2D& Rate)
{
	if (!ACFCameraValidation::IsFinite(Rate))
	{
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, TEXT("camera input rate"), TEXT("input ignored (previous rate kept)"));
		return;
	}
	InputRate = Rate;
}

void UACFCameraDirector::NotifyTeleport(bool bCutBlend)
{
	++NumTeleportNotifications;
	for (FACFCameraRequestEntry& Entry : Requests)
	{
		Entry.Rig.ResetInterpolation();
	}
	for (FACFCameraRequestEntry& Entry : RetiredRequests)
	{
		Entry.Rig.ResetInterpolation();
	}
	if (bCutBlend && Transition.bActive)
	{
		EndTransition(); // テレポート前の姿勢から、レベルをまたいでブレンドしない
	}
	ACFDirector::LogEvent(FString::Printf(TEXT("NotifyTeleport cutBlend=%d"), bCutBlend ? 1 : 0));
}

bool UACFCameraDirector::SetOrbitRotation(FACFCameraRequestHandle Handle, const FRotator& Rotation, bool bInstant)
{
	if (!ACFCameraValidation::IsFinite(Rotation))
	{
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, TEXT("orbit rotation"), TEXT("rotation ignored"));
		return false;
	}
	FACFCameraRequestEntry* Entry = FindLiveEntry(Handle);
	if (!Entry)
	{
		return false;
	}
	bool bFound = false;
	Entry->Rig.ForEachNode([&](const UACFCameraNode& Node, FInstancedStruct* State)
	{
		if (const UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(&Node))
		{
			Orbit->SetOrbitRotation(State, Rotation, bInstant);
			bFound = true;
		}
	});
	return bFound;
}

bool UACFCameraDirector::BlendFromPose(const FACFCameraPose& FromPose, const FACFCameraBlendSettings& Blend)
{
	if (!ACFCameraValidation::IsValidPose(FromPose) || (Blend.Curve != EACFCameraBlendCurve::Cut && !FMath::IsFinite(Blend.Duration)))
	{
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, !ACFCameraValidation::IsValidPose(FromPose) ? TEXT("Blend From Pose: pose") : TEXT("Blend From Pose: duration"),
			TEXT("blend rejected (cut)"));
		return false;
	}
	if (Requests.IsEmpty() || Blend.IsCut())
	{
		return false;
	}
	PendingEntryPose = FromPose;
	PendingEntryBlend = Blend;
	bHasPendingEntryBlend = true;
	return true;
}

int32 UACFCameraDirector::SetAllOrbitRotations(const FRotator& Rotation, bool bInstant)
{
	if (!ACFCameraValidation::IsFinite(Rotation))
	{
		Health.Report(EACFCameraHealthIssue::RejectedInput, NAME_None, TEXT("orbit rotation (all)"), TEXT("rotation ignored"));
		return 0;
	}
	int32 Count = 0;
	auto Apply = [&](FACFCameraRequestEntry& Entry)
	{
		Entry.Rig.ForEachNode([&](const UACFCameraNode& Node, FInstancedStruct* State)
		{
			if (const UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(&Node))
			{
				Orbit->SetOrbitRotation(State, Rotation, bInstant);
				++Count;
			}
		});
	};
	for (FACFCameraRequestEntry& Entry : Requests)
	{
		Apply(Entry);
	}
	return Count;
}

void UACFCameraDirector::PruneLostInstigators()
{
	// 破棄されたグループのメンバーは外す（RemoveAll は確保を保つので、フレームごとのヒープの出し入れは無い）。
	for (FACFCameraRequestEntry& Entry : Requests)
	{
		Entry.Params.TargetGroup.RemoveLostMembers();
	}
	for (FACFCameraRequestEntry& Entry : RetiredRequests)
	{
		Entry.Params.TargetGroup.RemoveLostMembers();
	}

	for (int32 Index = Requests.Num() - 1; Index >= 0; --Index)
	{
		const FACFCameraRequestEntry& Entry = Requests[Index];
		bool bLookAtLost = false;
		if (Entry.Params.bReleaseWhenLookAtTargetLost && Entry.Params.LookAtTarget.IsSet())
		{
			bLookAtLost = !Entry.Params.LookAtTarget.IsAlive(); // 1フレーム Transform が無効なだけでは「失った」としない
		}
		if ((Entry.bTracksInstigator && !Entry.Params.Instigator.IsValid()) || bLookAtLost)
		{
			ACFDirector::LogEvent(FString::Printf(TEXT("Auto-release (%s lost) %s"), bLookAtLost ? TEXT("look-at target") : TEXT("instigator"), *ACFDirector::Describe(Entry)));
			if (Entry.Handle == ActiveHandle || Entry.Handle == Transition.LiveSource)
			{
				RetireActiveEntry(Index, nullptr);
			}
			else
			{
				Requests.RemoveAt(Index);
			}
		}
	}
}

int32 UACFCameraDirector::FindBestRequestIndex() const
{
	int32 BestIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Requests.Num(); ++Index)
	{
		const FACFCameraRequestEntry& Candidate = Requests[Index];
		if (BestIndex == INDEX_NONE)
		{
			BestIndex = Index;
			continue;
		}
		const FACFCameraRequestEntry& Best = Requests[BestIndex];
		if (Candidate.Params.Priority > Best.Params.Priority
			|| (Candidate.Params.Priority == Best.Params.Priority && Candidate.Sequence > Best.Sequence))
		{
			BestIndex = Index;
		}
	}
	return BestIndex;
}

int32 UACFCameraDirector::FindRequestIndex(FACFCameraRequestHandle Handle) const
{
	if (!Handle.IsValid())
	{
		return INDEX_NONE;
	}
	return Requests.IndexOfByPredicate([Handle](const FACFCameraRequestEntry& Entry) { return Entry.Handle == Handle; });
}

FACFCameraRequestEntry* UACFCameraDirector::FindLiveEntry(FACFCameraRequestHandle Handle)
{
	if (!Handle.IsValid())
	{
		return nullptr;
	}
	auto Matches = [Handle](const FACFCameraRequestEntry& Entry) { return Entry.Handle == Handle; };
	if (FACFCameraRequestEntry* Found = Requests.FindByPredicate(Matches))
	{
		return Found;
	}
	return RetiredRequests.FindByPredicate(Matches);
}

void UACFCameraDirector::RetireActiveEntry(int32 Index, const FACFCameraBlendSettings* BlendOutOverride)
{
	FACFCameraRequestEntry& Entry = Requests[Index];
	if (Entry.Handle == ActiveHandle)
	{
		if (BlendOutOverride)
		{
			PendingBlendOut = *BlendOutOverride;
		}
		else if (const UACFCameraPreset* Preset = Entry.Rig.GetPreset())
		{
			PendingBlendOut = Preset->DefaultBlendOut;
		}
		else
		{
			PendingBlendOut = FACFCameraBlendSettings();
		}
	}
	RetiredRequests.Add(MoveTemp(Entry));
	Requests.RemoveAt(Index);
}

void UACFCameraDirector::BeginTransition(int32 NewActiveIndex, const FACFCameraEvaluationContext& Context)
{
	const bool bInterrupting = Transition.bActive;
	const bool bHadAcfInfluence = LastResult.RequestWeight > 0.f;
	const FACFCameraRequestHandle PreviousActive = ActiveHandle;

	// 今 ACF が作っているもの（ブレンドの途中かもしれない）から始めるので、中断で画面が飛ばない。
	Transition.FromPose = LastBlendedPose; // エフェクトなし。エフェクトは毎フレームその上に掛け直す
	Transition.FromWeight = LastResult.RequestWeight;
	Transition.Elapsed = 0.f;
	Transition.LiveSource.Invalidate();

	if (NewActiveIndex != INDEX_NONE)
	{
		FACFCameraRequestEntry& Entry = Requests[NewActiveIndex];
		const UACFCameraPreset* Preset = Entry.Rig.GetPreset();
		TransitionBlend = Entry.Params.bOverrideBlendIn ? Entry.Params.BlendIn : (Preset ? Preset->DefaultBlendIn : FACFCameraBlendSettings());
		Transition.ToWeight = 1.f;
		// それまで ACF の影響が無ければ「元」の側は生きている上流のカメラで、それは RequestWeight だけで扱う。
		// 姿勢もブレンドすると、古いデータとブレンドしてしまう。
		Transition.bBlendPose = bHadAcfInfluence;

		const FACFCameraNodeContext NodeContext(Context, Entry.Params);
		Entry.Rig.Activate(NodeContext);
		ActiveHandle = Entry.Handle;
		ACFDirector::LogEvent(FString::Printf(TEXT("Activate %s (blend %.2fs)"), *ACFDirector::Describe(Entry), TransitionBlend.IsCut() ? 0.f : TransitionBlend.Duration));
	}
	else
	{
		TransitionBlend = PendingBlendOut;
		Transition.ToWeight = 0.f;
		Transition.bBlendPose = false;
		ActiveHandle.Invalidate();
		ACFDirector::LogEvent(FString::Printf(TEXT("Return to UE camera (blend %.2fs)"), TransitionBlend.IsCut() ? 0.f : TransitionBlend.Duration));
	}

	// 生きている元: 完全に画面を握っていたカメラは、ブレンドの間も評価され続ける。
	// ブレンドを中断するときは、代わりに必ずスナップショット（画面の姿勢）を使う。
	if (bHasPendingReturnBlend)
	{
		// 出ていったばかりのカメラが、誰が引き継いでも自分の戻りブレンドを使うよう求めた（シーケンスの終了）。
		TransitionBlend = PendingReturnBlend;
		bHasPendingReturnBlend = false;
	}

	if (TransitionBlend.Source == EACFCameraBlendSource::Live && !TransitionBlend.IsCut()
		&& !bInterrupting && bHadAcfInfluence && FindLiveEntry(PreviousActive))
	{
		Transition.LiveSource = PreviousActive;
	}

	// このブレンドの生きている元ではない、解放された Rig はもう要らない。
	const FACFCameraRequestHandle Keep = Transition.LiveSource;
	RetiredRequests.RemoveAll([Keep](const FACFCameraRequestEntry& Entry) { return Entry.Handle != Keep; });

	PendingBlendOut = FACFCameraBlendSettings();
	if (TransitionBlend.Curve != EACFCameraBlendCurve::Cut && !FMath::IsFinite(TransitionBlend.Duration))
	{
		// IsCut() は NaN / Inf の時間をカットとして扱う（終わらないため）。そのことを伝える。
		Health.Report(EACFCameraHealthIssue::InvalidBlend, NAME_None, TEXT("blend duration"), TEXT("cut"));
	}
	Transition.bActive = !TransitionBlend.IsCut();
	if (!Transition.bActive)
	{
		EndTransition();
	}
}

float UACFCameraDirector::AdvanceTransition(float DeltaTime)
{
	if (!Transition.bActive)
	{
		return 1.f;
	}

	Transition.Elapsed += FMath::Max(DeltaTime, 0.f);
	const float Duration = TransitionBlend.Duration;
	if (Transition.Elapsed >= Duration)
	{
		EndTransition();
		return 1.f;
	}
	return TransitionBlend.EvaluateAlpha(Transition.Elapsed / Duration);
}

void UACFCameraDirector::EndTransition()
{
	Transition.bActive = false;
	Transition.LiveSource.Invalidate();
	RetiredRequests.Reset();
}

// -------------------------------------------------------------------------------------------------
// シーケンス・試し

FACFCameraRequestHandle UACFCameraDirector::GetBestRequest() const
{
	const int32 Index = FindBestRequestIndex();
	return Index != INDEX_NONE ? Requests[Index].Handle : FACFCameraRequestHandle();
}

bool UACFCameraDirector::ProbeCamera(const UACFCameraPreset* Preset, const FACFCameraRequestParams& Params, const FACFCameraEvaluationContext& Context, FACFCameraProbeResult& OutResult) const
{
	OutResult = FACFCameraProbeResult();
	if (!Preset)
	{
		return false;
	}
	ACF_PROFILE_SCOPE(ShotProbe);
	ACF_PROFILE_PURPOSE(ShotProbe);
	// 使い捨ての Rig: Damping の履歴も時間も無い（ノードは一気に合わせ、差分 0 では進まない）。
	FACFCameraEvaluationContext ProbeContext = Context;
	ProbeContext.DeltaTime = 0.f;
	ProbeContext.CameraInput = FVector2D::ZeroVector;
	FACFCameraRigInstance Rig;
	Rig.Initialize(Preset);
	const FACFCameraNodeContext NodeContext(ProbeContext, Params);
	Rig.Activate(NodeContext);
	FACFCameraPose Pose = ProbeContext.UpstreamPose;
	Rig.Evaluate(NodeContext, Pose);
	OutResult.DesiredPose = Pose;
	if (Rig.HasPostBlendNodes())
	{
		const FACFCameraNodeContext PostContext(ProbeContext, Params);
		PostContext.Scratch = NodeContext.Scratch;
		Rig.EvaluatePostBlend(PostContext, Pose);
		const FACFCameraCollisionConstraint& Constraint = PostContext.Scratch.Constraint;
		OutResult.bHasConstraint = Constraint.bValid;
		OutResult.Pivot = Constraint.Pivot;
		OutResult.Channel = Constraint.Channel;
		OutResult.IgnoredActors = Constraint.IgnoredActors;
	}
	OutResult.Pose = Pose;
	return true;
}

FACFCameraSequenceHandle UACFCameraDirector::PlayFinisherPreset(const UACFCameraPreset* Preset, AActor* Attacker, AActor* Target, float Duration,
	const FACFCameraBlendSettings& BlendIn, const FACFCameraBlendSettings& ReturnBlend, int32 Priority)
{
	if (!Preset)
	{
		UE_LOG(LogActionCamera, Warning, TEXT("PlayFinisherPreset rejected: preset is null."));
		return FACFCameraSequenceHandle();
	}
	// 再生ごとに作り（フレームごとではなくイベントで）、再生だけが生かし続ける。
	UACFCameraSequence* Sequence = NewObject<UACFCameraSequence>(this, NAME_None, RF_Transient);
	FACFCameraShot& Shot = Sequence->Shots.AddDefaulted_GetRef();
	Shot.Name = TEXT("Finisher");
	Shot.Preset = const_cast<UACFCameraPreset*>(Preset);
	Shot.AdvanceMode = Duration > 0.f ? EACFCameraShotAdvanceMode::Duration : EACFCameraShotAdvanceMode::WaitForEvent;
	Shot.Duration = FMath::Max(Duration, 0.f);
	Shot.BlendIn = BlendIn;
	Sequence->Priority = Priority;
	Sequence->ReturnBlend = ReturnBlend;

	FACFCameraSequenceParams Params;
	Params.Attacker = Attacker;
	Params.Target = Target;
	return Sequences.Play(*this, Sequence, Params);
}

#if ACF_WITH_PROFILER
void UACFCameraDirector::SyncProfiler()
{
	const bool bWant = bProfilerForced || ACFCameraProfiling::IsRequestedByConsole();
	if (bWant && !Profiler.IsRecording())
	{
		Profiler.Start(ACFCameraProfiling::GetRequestedCapacity()); // 記録の仕組みの唯一の確保。計るスコープの外で行う
	}
	else if (!bWant && Profiler.IsRecording() && FACFCameraProfiler::GetActive() != &Profiler)
	{
		Profiler.Stop();
	}
}
#endif

// -------------------------------------------------------------------------------------------------
// 健全性

bool UACFCameraDirector::IsSameCameraContext(const FACFCameraEvaluationContext& Context) const
{
	// 代わりの姿勢は、同じ World と PlayerController でだけ意味を持つ（マップの移動、シームレスな移動、作り直された Controller では
	// やり直す）。ViewTarget の変化はサブシステムが伝える（InvalidateLastGoodPose）。
	return LastGoodWorld.Get() == Context.World && LastGoodController.Get() == Context.PlayerController;
}

void UACFCameraDirector::SanitizeContext(FACFCameraEvaluationContext& Context)
{
	// サブシステム（または呼び出し元）からの投影の入力。範囲外なら従来の投影（姿勢の FOV、16:9）。
	if (!FMath::IsFinite(Context.HorizontalFovScale) || Context.HorizontalFovScale <= 0.f)
	{
		Context.HorizontalFovScale = 1.f;
	}
	if (!FMath::IsFinite(Context.AspectRatio) || Context.AspectRatio <= 0.f)
	{
		Context.AspectRatio = 16.f / 9.f;
	}
	if (!FMath::IsFinite(Context.DeltaTime) || Context.DeltaTime < 0.f)
	{
		// 時間は逆にも NaN でも進まない: 時間 0 の更新として評価する（状態は報告し、進めない）。
		Health.Report(EACFCameraHealthIssue::InvalidDeltaTime, NAME_None, TEXT("delta time"), TEXT("evaluated as zero time"));
		Context.DeltaTime = 0.f;
	}
	if (!FMath::IsFinite(Context.TimeDilation) || Context.TimeDilation <= 0.f)
	{
		Context.TimeDilation = 1.f; // ゲーム時間を実時間に変えるのにだけ使う（0 で割ることはない）
	}

	// エフェクトは再生した World に属する。Director（とそのエフェクトのスタック）はマップの移動より長く生きるので、カメラが別の World
	// へ移ったときにまだ動いているエフェクトは、そこで何かを映す前にここで終える。
	if (bHasEffectsWorld && EffectsWorld.Get() != Context.World && Effects.Num() > 0)
	{
		ACFDirector::LogEvent(FString::Printf(TEXT("World changed: %d effect(s) of the previous world stopped"), Effects.Num()));
		Effects.StopAll(true);
	}
	EffectsWorld = Context.World;
	bHasEffectsWorld = true;
	if (TuningSessions.Num() > 0) // 調整中の要求が無ければ何もしない（分岐1つ）
	{
		UpdateTuningSessions(Context.World);
	}

	if (!IsSameCameraContext(Context))
	{
		InvalidateLastGoodPose();
		bHasLastGoodControlRotation = false;
		LastGoodWorld = Context.World;
		LastGoodController = Context.PlayerController;
	}

	// UE のカメラ（上流）: Rig はそこから始まり、Weight のブレンドはそれと混ぜる。
	FACFCameraPose& Upstream = Context.UpstreamPose;
	bUpstreamUnusable = false;
	if (ACFCameraValidation::IsValidPose(Upstream))
	{
		LastGoodUpstream = Upstream;
		bHasLastGoodUpstream = true;
	}
	else
	{
		const FACFCameraPose* Fallback = bHasLastGoodUpstream ? &LastGoodUpstream : (bHasLastGoodPose ? &LastGoodPose : nullptr);
		const bool bLocation = !ACFCameraValidation::IsFinite(Upstream.Location);
		const bool bRotation = !ACFCameraValidation::IsFinite(Upstream.Rotation);
		if (Fallback)
		{
			Upstream.Location = bLocation ? Fallback->Location : Upstream.Location;
			Upstream.Rotation = bRotation ? Fallback->Rotation : Upstream.Rotation;
		}
		else if (bLocation || bRotation)
		{
			// この状況ではまだ有効な UE のカメラが無い: どのノードも NaN で計算しないよう、Rig は中立の初期値から動き続ける（状態は追い付く）。
			// ただし、このフレームのものは何も出力も記憶もしない（Weight 0。Evaluate を参照）。
			Upstream.Location = bLocation ? FVector::ZeroVector : Upstream.Location;
			Upstream.Rotation = bRotation ? FRotator::ZeroRotator : Upstream.Rotation;
			bUpstreamUnusable = true;
		}
		if (!ACFCameraValidation::IsValidFov(Upstream.FieldOfView))
		{
			Upstream.FieldOfView = Fallback ? Fallback->FieldOfView : 90.f; // 90 = APlayerCameraManager::DefaultFOV の既定値
		}
		Health.Report(EACFCameraHealthIssue::InvalidUpstream, NAME_None, TEXT("UE camera pose (upstream)"),
			Fallback ? (bHasLastGoodUpstream ? TEXT("last valid UE camera pose") : TEXT("last known good ACF pose"))
			: (bUpstreamUnusable ? TEXT("none: evaluated from a neutral pose, ACF output skipped (weight 0)") : TEXT("FOV 90")));
	}

	if (Context.bHasControlRotation)
	{
		if (ACFCameraValidation::IsFinite(Context.ControlRotation))
		{
			LastGoodControlRotation = Context.ControlRotation;
			bHasLastGoodControlRotation = true;
		}
		else
		{
			Health.Report(EACFCameraHealthIssue::InvalidControlRotation, NAME_None, TEXT("control rotation"),
				bHasLastGoodControlRotation ? TEXT("last valid control rotation") : TEXT("treated as no control rotation"));
			Context.ControlRotation = LastGoodControlRotation;
			Context.bHasControlRotation = bHasLastGoodControlRotation;
		}
	}
}

bool UACFCameraDirector::RepairPose(FACFCameraPose& Pose, const FACFCameraEvaluationContext& Context, const TCHAR* Stage)
{
	const bool bLocation = !ACFCameraValidation::IsFinite(Pose.Location);
	const bool bRotation = !ACFCameraValidation::IsFinite(Pose.Rotation);
	const bool bFov = !ACFCameraValidation::IsValidFov(Pose.FieldOfView);
	const FACFCameraPose* Fallback = nullptr;
	const TCHAR* FallbackName = TEXT("none: ACF output skipped (weight 0)");
	if (bHasLastGoodPose && IsSameCameraContext(Context))
	{
		Fallback = &LastGoodPose;
		FallbackName = TEXT("last known good pose");
	}
	else if (ACFCameraValidation::IsValidPose(Context.UpstreamPose))
	{
		Fallback = &Context.UpstreamPose;
		FallbackName = TEXT("UE camera pose");
	}
	const FString Parameter = FString::Printf(TEXT("%s:%s%s%s"), Stage, bLocation ? TEXT(" location") : TEXT(""), bRotation ? TEXT(" rotation") : TEXT(""), bFov ? TEXT(" FOV") : TEXT(""));
	Health.Report(EACFCameraHealthIssue::InvalidFinalPose, NAME_None, *Parameter, FallbackName);
	if (!Fallback)
	{
		return false;
	}
	if (bLocation)
	{
		Pose.Location = Fallback->Location;
	}
	if (bRotation)
	{
		Pose.Rotation = Fallback->Rotation;
	}
	if (bFov)
	{
		Pose.FieldOfView = Fallback->FieldOfView;
	}
	if (bLocation || bRotation)
	{
		// 無効な値は1つのノードから来たものではない（それは RigInstance で捕まえる）: Rig に無効なものが残らないよう、全ての補間の
		// 履歴を捨てる。副作用: Damping するカメラは次のフレームで目標に一気に合う。
		for (FACFCameraRequestEntry& Entry : Requests)
		{
			Entry.Rig.ResetInterpolation();
		}
		for (FACFCameraRequestEntry& Entry : RetiredRequests)
		{
			Entry.Rig.ResetInterpolation();
		}
	}
	return true;
}
