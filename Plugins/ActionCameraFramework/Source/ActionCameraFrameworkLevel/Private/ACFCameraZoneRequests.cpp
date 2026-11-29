#include "ACFCameraZoneRequests.h"
#include "ACFCameraDirector.h"
#include "ACFCameraPreset.h"
#include "ACFCameraSubsystem.h"
#include "ACFCameraTuning.h"
#include "ACFCameraZoneComponent.h"
#include "GameFramework/Actor.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"

namespace ACFCameraZoneRequestImpl
{
	/** プリセットのカメラが Control Rotation から回転を取るか（その入力元の Orbital Follow か）。 */
	static bool UsesControlRotation(const UACFCameraPreset* Preset)
	{
		if (!Preset)
		{
			return false;
		}
		for (const UACFCameraNode* Node : Preset->Nodes)
		{
			const UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(Node);
			if (Orbit && Orbit->bEnabled && Orbit->InputSource == EACFCameraOrbitInputSource::ControlRotation)
			{
				return true;
			}
		}
		return false;
	}

	/** Priority で新しく要求したら、それが画面を握るか（それより上の要求が無いか）。 */
	static bool WouldBeBest(UACFCameraDirector& Director, int32 Priority)
	{
		const FACFCameraRequestHandle Best = Director.GetBestRequest();
		if (!Best.IsValid())
		{
			return true;
		}
		TArray<FACFCameraRequestInfo> Infos;
		Director.GetRequestInfos(Infos);
		const FACFCameraRequestInfo* Info = Infos.FindByPredicate([Best](const FACFCameraRequestInfo& Entry) { return Entry.Handle == Best; });
		return !Info || Info->Priority <= Priority; // 同じ優先度なら一番新しいもの（この要求）が勝つ
	}

	static FACFCameraTarget MakeTarget(AActor* Actor)
	{
		FACFCameraTarget Target;
		if (IsValid(Actor))
		{
			Target.Actor = Actor;
		}
		return Target;
	}
}

const double FACFCameraZoneRequestState::MinRetryDelay = 0.1;

EACFCameraZoneRequestEvent FACFCameraZoneRequestState::Update(const FACFCameraZoneRequestContext& Context, UACFCameraZoneComponent* Selected)
{
	UACFCameraDirector* Director = Context.Director;
	if (!Director)
	{
		return EACFCameraZoneRequestEvent::None;
	}
	EACFCameraZoneRequestEvent Event = EACFCameraZoneRequestEvent::None;

	// 1. 持っている要求の寿命: ゲームが解放した（Release All Cameras）か、Instigator が消えたかもしれない。
	if (Handle.IsValid() && !Director->HasRequest(Handle))
	{
		Handle.Invalidate();
		++NumLost;
		// MinRetryDelay より短くはしない。ゲームが毎フレーム解放する要求を、毎フレーム作り直さないため。
		const double First = FMath::Max(static_cast<double>(Context.RetryDelay), MinRetryDelay);
		const double Delay = FMath::Min(First * FMath::Pow(2.0, static_cast<double>(FMath::Min(NumLost - 1, 16))), FMath::Max(static_cast<double>(Context.RetryMaxDelay), First));
		NextRetryTime = Context.Time + Delay;
		bWaitingForRetry = true;
		Event = EACFCameraZoneRequestEvent::Lost;
		UE_LOG(LogActionCamera, Log, TEXT("ACF Camera Zone %s: its camera request disappeared (loss %d); requested again in %.2f s if the zone stays selected."),
			*GetNameSafe(ActiveZone.IsValid() ? ActiveZone->GetOwner() : nullptr), NumLost, Delay);
	}

	const bool bSameZone = Selected && bHasActiveZone && ActiveZone.Get() == Selected;
	if (bSameZone)
	{
		if (Handle.IsValid())
		{
			if (NumLost > 0 && Context.Time - RequestTime >= Context.RetryMaxDelay)
			{
				NumLost = 0; // 要求が十分長く生きたので、次に失ったときは最初の待ち時間からやり直す
			}
			if (FollowTarget.Actor != Context.FollowTarget.Actor || FollowTarget.Component != Context.FollowTarget.Component)
			{
				// 別の Pawn（Possess、リスポーン）: 要求は残し、対象だけ変える。
				FollowTarget = Context.FollowTarget;
				Director->SetRequestTargets(Handle, Context.FollowTarget, ACFCameraZoneRequestImpl::MakeTarget(Selected->LookAtTarget));
			}
			TrackViewWhileHidden(Context);
		}
		else if (bWaitingForRetry && Context.Time >= NextRetryTime)
		{
			bWaitingForRetry = false;
			const bool bRequested = Request(Context, *Selected);
			if (bRequested)
			{
				WarnSamePriority(Context);
			}
			Event = bRequested ? EACFCameraZoneRequestEvent::Retried : EACFCameraZoneRequestEvent::Failed;
		}
		return Event;
	}

	// 2. 選んでいるゾーンが変わった: 先に新しいゾーンを要求し（ゾーン間の切り替えが新しいゾーンの Blend In でブレンドするように）、
	// その後で古い要求を解放する。
	const FACFCameraRequestHandle Old = Handle;
	const UACFCameraZoneComponent* OldZone = ActiveZone.Get();
	const bool bHadZone = bHasActiveZone;
	ActiveZone = Selected;
	bHasActiveZone = Selected != nullptr;
	Handle.Invalidate();
	NumLost = 0;
	bWaitingForRetry = false;
	bFailed = false;
	bTrackViewUntilShown = false;
	const bool bRequested = Selected && Request(Context, *Selected);
	if (Old.IsValid() && Director->HasRequest(Old))
	{
		if (bRequested)
		{
			if (Context.Camera)
			{
				FACFCameraRequestHandle Release = Old;
				Context.Camera->ReleaseCamera(Release);
			}
			else
			{
				Director->RemoveRequest(Old);
			}
		}
		else
		{
			Leave(Context, Old, OldZone);
		}
	}
	if (bRequested)
	{
		WarnSamePriority(Context); // 古いゾーンの要求が消えた後なので、比べる相手はゲームの要求だけ
	}
	if (Selected)
	{
		return bRequested ? (bHadZone ? EACFCameraZoneRequestEvent::Switched : EACFCameraZoneRequestEvent::Requested) : EACFCameraZoneRequestEvent::Failed;
	}
	return bHadZone ? EACFCameraZoneRequestEvent::Released : Event;
}

bool FACFCameraZoneRequestState::Request(const FACFCameraZoneRequestContext& Context, UACFCameraZoneComponent& Zone)
{
	UACFCameraDirector* Director = Context.Director;
	UACFCameraPreset* Preset = Zone.GetPresetOrWarn();
	if (!Preset)
	{
		bFailed = true;
		return false;
	}
	FACFCameraRequestParams Params;
	Params.Priority = Context.Priority;
	Params.Instigator = &Zone; // EndPlay なしで消えたゾーンも、自分の要求を道連れにする
	Params.bOverrideBlendIn = Zone.bOverrideBlendIn;
	Params.BlendIn = Zone.BlendIn;
	if (Context.bCut && ACFCameraZoneRequestImpl::WouldBeBest(*Director, Context.Priority))
	{
		// テレポート: レベルをまたいでブレンドしない。この要求が今画面を握るときだけ。Lock-On / Finisher の下にあるときは、
		// 見えるようになったときのために、ゾーンは自分の Blend In を残す。
		Params.bOverrideBlendIn = true;
		Params.BlendIn = FACFCameraBlendSettings::MakeCut();
	}
	Params.FollowTarget = Context.FollowTarget;
	Params.LookAtTarget = ACFCameraZoneRequestImpl::MakeTarget(Zone.LookAtTarget); // 未設定・破棄済みなら空
	Params.DebugName = FName(*FString::Printf(TEXT("Zone %s"), *GetNameSafe(Zone.GetOwner())));
	Handle = Context.Camera ? Context.Camera->RequestCamera(Preset, Params) : Director->AddRequest(Preset, Params);
	if (!Handle.IsValid())
	{
		bFailed = true;
		return false;
	}
	FollowTarget = Context.FollowTarget;
	RequestTime = Context.Time;

	// 回転の引き継ぎはゾーン自身の要求にだけ行う。今画面を握るなら、画面の視点から。隠れているとき（上に Lock-On / Finisher が
	// ある、または Sequencer のカメラが画面を握っている）は、最初に表示されるまで画面の視点に追従する。
	// そうすれば、上のカメラがいつ終わっても、画面が見ていた方向に現れる。
	bTrackViewUntilShown = false;
	if (Zone.EnterRotation == EACFCameraZoneRotationHandoff::KeepView)
	{
		if (Director->GetBestRequest() == Handle && !Director->IsViewOwnedExternally())
		{
			HandOffRotation(Context, Handle);
		}
		else
		{
			bTrackViewUntilShown = true;
			TrackViewWhileHidden(Context);
		}
	}
	return true;
}

void FACFCameraZoneRequestState::TrackViewWhileHidden(const FACFCameraZoneRequestContext& Context)
{
	if (!bTrackViewUntilShown || !Handle.IsValid())
	{
		return;
	}
	UACFCameraDirector* Director = Context.Director;
	if (Director->GetActiveRequest() == Handle && !Director->IsViewOwnedExternally())
	{
		bTrackViewUntilShown = false; // 前回のカメラ更新で画面に出ていたので、ここからは自分の軌道を保つ
		return;
	}
	if (!Context.bHasViewRotation || Context.ViewRotation.ContainsNaN())
	{
		return;
	}
	if (ACFCameraZoneRequestImpl::UsesControlRotation(Director->GetRequestPreset(Handle)))
	{
		// 別のカメラが画面を握っている間は、Control Rotation を変えない（Lock-On 中のゲームプレイが変わってしまうため）。
		return;
	}
	// この要求の軌道だけ。隠れた Rig は評価されないので、最初に表示されたときに最後の値が適用される。
	Director->SetOrbitRotation(Handle, FRotator(Context.ViewRotation.Pitch, Context.ViewRotation.Yaw, 0.0), /*bInstant*/ true);
}

void FACFCameraZoneRequestState::WarnSamePriority(const FACFCameraZoneRequestContext& Context)
{
	if (bWarnedSamePriority)
	{
		return;
	}
	// 優先度の約束（README のカメラゾーンの章）: ゾーンと同じ優先度のゲームの要求は、ゾーンと「一番新しいものが勝つ」で競合する。
	// この時点で、このプレイヤーには他のゾーンの要求は無い（前の要求はこの確認の前に解放した）。
	TArray<FACFCameraRequestInfo> Infos;
	Context.Director->GetRequestInfos(Infos);
	if (const FACFCameraRequestInfo* Same = Infos.FindByPredicate([this, &Context](const FACFCameraRequestInfo& Info) { return Info.Handle != Handle && Info.Priority == Context.Priority; }))
	{
		bWarnedSamePriority = true;
		UE_LOG(LogActionCamera, Warning, TEXT("ACF Camera Zone: request %s has the zone request priority %d; it competes with the zone cameras (the most recent wins). Use a lower priority for exploration cameras and a higher one for cameras that must win over zones."),
			*Same->DebugName.ToString(), Context.Priority);
	}
}

void FACFCameraZoneRequestState::Leave(const FACFCameraZoneRequestContext& Context, FACFCameraRequestHandle Old, const UACFCameraZoneComponent* OldZone)
{
	UACFCameraDirector* Director = Context.Director;
	// 画面に出ている: 再生中の要求で、まだ一番上（このフレームに、より上の要求は来ていない）。
	const bool bOnScreen = Director->GetActiveRequest() == Old && Director->GetBestRequest() == Old;
	FACFCameraRequestHandle Release = Old;
	if (!bOnScreen)
	{
		// Lock-On / Finisher の下に隠れている（またはまだ表示されていない）: 画面は変わらないので、他には触れない。
		if (Context.Camera)
		{
			Context.Camera->ReleaseCamera(Release);
		}
		else
		{
			Director->RemoveRequest(Old);
		}
		return;
	}
	const FACFCameraBlendSettings BlendOut = Context.bCut ? FACFCameraBlendSettings::MakeCut() : OldZone ? OldZone->GetExitBlend() : FACFCameraBlendSettings();
	// 他の生きている要求は全てゾーンより下（ゾーンが一番上）: それが引き継ぐ。
	const bool bRequestBelow = Director->GetNumRequests() > 1;
	if (bRequestBelow)
	{
		// 探索用のカメラが、ゾーンの Blend Out で引き継ぐ（自分の Blend In ではなく）。
		if (Context.Camera)
		{
			Context.Camera->ReleaseCameraWithReturnBlend(Release, BlendOut);
		}
		else
		{
			Director->RemoveRequest(Old, &BlendOut, /*bOverrideAnyReturn*/ true);
		}
		// Sequencer のカメラが画面を握っている間はしない（その視点はゾーンのカメラのものではない）。
	if ((!OldZone || OldZone->ExitRotation == EACFCameraZoneRotationHandoff::KeepView) && !Director->IsViewOwnedExternally())
		{
			HandOffRotation(Context, Director->GetBestRequest());
		}
	}
	else
	{
		// ゾーンの Blend Out で UE のカメラへ戻る。
		if (Context.Camera)
		{
			Context.Camera->ReleaseCameraWithBlend(Release, BlendOut);
		}
		else
		{
			Director->RemoveRequest(Old, &BlendOut);
		}
	}
}

void FACFCameraZoneRequestState::HandOffRotation(const FACFCameraZoneRequestContext& Context, FACFCameraRequestHandle Target)
{
	if (!Context.bHasViewRotation || !Target.IsValid() || Context.ViewRotation.ContainsNaN())
	{
		return;
	}
	const FRotator View(Context.ViewRotation.Pitch, Context.ViewRotation.Yaw, 0.0);
	if (ACFCameraZoneRequestImpl::UsesControlRotation(Context.Director->GetRequestPreset(Target)))
	{
		// このようなカメラの軌道は毎フレーム Control Rotation に追従するので、軌道を設定しても保たれない。
		if (Context.SetControlRotation)
		{
			Context.SetControlRotation(View);
		}
		return;
	}
	Context.Director->SetOrbitRotation(Target, View, /*bInstant*/ true); // Orbital Follow が無ければ false（何も変えない）
}

void FACFCameraZoneRequestState::Release(UACFCameraDirector* Director)
{
	if (Director && Handle.IsValid())
	{
		Director->RemoveRequest(Handle);
	}
	Handle.Invalidate();
	ActiveZone.Reset();
	bHasActiveZone = false;
	bTrackViewUntilShown = false;
	NumLost = 0;
	bWaitingForRetry = false;
	bFailed = false;
}
