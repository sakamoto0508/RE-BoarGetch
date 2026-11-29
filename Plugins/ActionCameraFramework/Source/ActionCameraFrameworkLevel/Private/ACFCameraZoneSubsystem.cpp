#include "ACFCameraZoneSubsystem.h"
#include "ACFCameraZoneComponent.h"
#include "ACFCameraZoneResolver.h"
#include "ACFCameraZoneSettings.h"
#include "ACFCameraDirector.h"
#include "ACFCameraSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ActionCameraFrameworkLevel)

UACFCameraZoneSettings::UACFCameraZoneSettings()
{
}

namespace ACFCameraZoneSubsystemImpl
{
	static UACFCameraSubsystem* GetCamera(const ULocalPlayer* Player)
	{
		return Player ? Player->GetSubsystem<UACFCameraSubsystem>() : nullptr;
	}

	/** ゾーン A → ゾーン B は max(A の Exit Delay, B の Enter Delay) 待つ。入るときは Enter Delay、出るときは Exit Delay を待つ。 */
	static float RequiredDelay(const UACFCameraZoneComponent* From, const UACFCameraZoneComponent* To)
	{
		float Delay = 0.f;
		if (From)
		{
			Delay = FMath::Max(Delay, From->ExitDelay);
		}
		if (To)
		{
			Delay = FMath::Max(Delay, To->EnterDelay);
		}
		return FMath::IsFinite(Delay) ? Delay : 0.f;
	}
}

bool UACFCameraZoneSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// プレイヤーはゲーム・PIE の World にしかいない（Editor やプレビューの World にはゾーンの選択が無い）。
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UACFCameraZoneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UACFCameraZoneSubsystem::Deinitialize()
{
	// World が終わる: ゾーンの要求を外す（ローカルプレイヤーとそのカメラは World より長く生きるため）。
	// これ以降は変化を伝えない（待っているものは捨てる）。
	bNotificationsClosed = true;
	PendingNotifications.Empty();
	ReleaseAllZoneRequests();
	Zones.Reset();
	Players.Reset();
	SuppressionSources.Reset();
	Super::Deinitialize();
}

void UACFCameraZoneSubsystem::RegisterZone(UACFCameraZoneComponent* Zone)
{
	if (Zone && !Zones.Contains(Zone))
	{
		Zones.Add(Zone);
	}
}

void UACFCameraZoneSubsystem::UnregisterZone(UACFCameraZoneComponent* Zone)
{
	FNotifyScope Notify(*this);
	Zones.RemoveAll([Zone](const TWeakObjectPtr<UACFCameraZoneComponent>& Entry) { return !Entry.IsValid() || Entry.Get() == Zone; });
	ResolvePlayersOf(Zone);
}

void UACFCameraZoneSubsystem::NotifyZoneChanged(UACFCameraZoneComponent* Zone)
{
	FNotifyScope Notify(*this); // 受け取る側はループの後で呼ぶ（プレイヤーを追加・削除することがあるため）
	// 有効・無効が変わった: 全てのプレイヤーを最後の位置から決め直す（無効にしたゾーンはすぐに離れ、有効にしたゾーンは
	// 既に中にいるプレイヤーが次のフレームを待たずに選ぶ）。
	for (FPlayerState& State : Players)
	{
		if (State.Player.IsValid())
		{
			Resolve(State, EResolveMode::Normal, 0.f);
		}
	}
}

void UACFCameraZoneSubsystem::GetZones(TArray<UACFCameraZoneComponent*>& Out) const
{
	Out.Reset();
	for (const TWeakObjectPtr<UACFCameraZoneComponent>& Entry : Zones)
	{
		if (UACFCameraZoneComponent* Zone = Entry.Get())
		{
			Out.Add(Zone);
		}
	}
}

int32 UACFCameraZoneSubsystem::GetNumZones() const
{
	int32 Num = 0;
	for (const TWeakObjectPtr<UACFCameraZoneComponent>& Entry : Zones)
	{
		Num += Entry.IsValid() ? 1 : 0;
	}
	return Num;
}

UACFCameraZoneSubsystem::FPlayerState& UACFCameraZoneSubsystem::FindOrAddState(ULocalPlayer* Player)
{
	Players.RemoveAll([](const FPlayerState& State) { return !State.Player.IsValid(); }); // 削除されたローカルプレイヤー
	if (FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; }))
	{
		return *Found;
	}
	FPlayerState& Added = Players.AddDefaulted_GetRef();
	Added.Player = Player;
	return Added;
}

UACFCameraZoneComponent* UACFCameraZoneSubsystem::UpdatePlayer(ULocalPlayer* Player, const FVector* Location)
{
	FACFCameraZonePlayerUpdate Update;
	Update.Location = Location;
	return UpdatePlayer(Player, Update);
}

UACFCameraZoneComponent* UACFCameraZoneSubsystem::UpdatePlayer(ULocalPlayer* Player, const FACFCameraZonePlayerUpdate& Update)
{
	if (!Player)
	{
		return nullptr;
	}
	{
		FNotifyScope Notify(*this); // 受け取る側はこのブロックの終わりで呼ぶ。その後で State は使わない
		FPlayerState& State = FindOrAddState(Player);
		const bool bHasLocation = Update.Location && !Update.Location->ContainsNaN();
		EResolveMode Mode = EResolveMode::Normal;
		if (!bHasLocation)
		{
			// Pawn が無い: 追う対象が無いので、すぐにゾーンを離れる。次の Pawn は履歴なしで始める。
			Mode = EResolveMode::Immediate;
			State.LastPawn.Reset();
		}
		else
		{
			bool bTeleport = Update.bTeleport;
			if (Update.Pawn)
			{
				if (State.LastPawn.Get() != Update.Pawn || State.LastPawn.IsExplicitlyNull())
				{
					// 新しい Pawn（最初の Pawn、Possess、リスポーン）: 移動の履歴も、古い Pawn の待っている変化も持ち越さない。
					bTeleport = true;
					State.LastPawn = Update.Pawn;
				}
				else if (State.bHasLocation && FVector::DistSquared(State.Location, *Update.Location) > FMath::Square(static_cast<double>(GetDefault<UACFCameraZoneSettings>()->TeleportDistance)))
				{
					bTeleport = true; // 同じ Pawn が飛んだ
				}
			}
			if (bTeleport)
			{
				Mode = EResolveMode::Teleport;
				++State.NumTeleports;
			}
		}
		State.bHasLocation = bHasLocation;
		State.Location = bHasLocation ? *Update.Location : FVector::ZeroVector;
		Resolve(State, Mode, FMath::IsFinite(Update.DeltaTime) ? FMath::Max(Update.DeltaTime, 0.f) : 0.f);
	}
	// 探し直す。受け取る側がこのプレイヤーを動かした・削除した・追加し直した（または状態の配列を確保し直した）かもしれないため。
	return GetSelectedZone(Player);
}

bool UACFCameraZoneSubsystem::IsUsable(const UACFCameraZoneComponent* Zone) const
{
	return Zone && Zone->IsZoneEnabled() && Zone->GetShapeComponent() && Zones.Contains(Zone);
}

UACFCameraZoneComponent* UACFCameraZoneSubsystem::FindCandidate(const FPlayerState& State, const UACFCameraZoneComponent* Selected, bool bUseMargin) const
{
	if (!State.bHasLocation)
	{
		return nullptr;
	}
#if !UE_BUILD_SHIPPING
	const uint64 GeometryStart = bRecordCost ? FPlatformTime::Cycles64() : 0;
#endif
	// 候補になるのは、その点を含むゾーン（選んでいるゾーンは Margin の範囲内）だけ。他は勝てない。
	TArray<FACFCameraZoneCandidate, TInlineAllocator<16>> Candidates;
	TArray<UACFCameraZoneComponent*, TInlineAllocator<16>> Owners;
	for (const TWeakObjectPtr<UACFCameraZoneComponent>& Entry : Zones)
	{
		UACFCameraZoneComponent* Zone = Entry.Get();
		if (!Zone || !Zone->IsZoneEnabled() || !Zone->GetShapeComponent())
		{
			continue;
		}
		FACFCameraZoneCandidate Candidate;
		Candidate.bCurrent = Zone == Selected;
		Candidate.bInside = Zone->ContainsPoint(State.Location, 0.0);
		Candidate.bInsideWithMargin = Candidate.bInside || (bUseMargin && Candidate.bCurrent && Zone->ContainsPoint(State.Location, Zone->ExitMargin));
		if (!ACFCameraZoneResolver::IsEligible(Candidate))
		{
			continue;
		}
		Candidate.Priority = Zone->ZonePriority;
		Candidate.Volume = Zone->GetZoneVolume();
		Candidate.StableKey = Zone->GetStableKey();
		Candidates.Add(MoveTemp(Candidate));
		Owners.Add(Zone);
	}
#if !UE_BUILD_SHIPPING
	const uint64 ResolverStart = bRecordCost ? FPlatformTime::Cycles64() : 0;
#endif
	const int32 Winner = ACFCameraZoneResolver::Resolve(Candidates);
#if !UE_BUILD_SHIPPING
	if (bRecordCost)
	{
		const uint64 End = FPlatformTime::Cycles64();
		Cost.GeometryCycles += ResolverStart - GeometryStart;
		Cost.ResolverCycles += End - ResolverStart;
		Cost.ZonesTested += Zones.Num();
		Cost.Candidates += Candidates.Num();
	}
#endif
	return Winner != INDEX_NONE ? Owners[Winner] : nullptr;
}

void UACFCameraZoneSubsystem::Resolve(FPlayerState& State, EResolveMode Mode, float DeltaTime)
{
	UACFCameraZoneComponent* Previous = State.Selected.Get();
	// 選んでいたゾーンが消えた（破棄・ストリーミングで除去）・無効になった・形が無い場合は、待ち時間の間も保たない。
	const bool bSelectedInvalid = !State.Selected.IsExplicitlyNull() && !IsUsable(Previous);
	if (bSelectedInvalid && Mode == EResolveMode::Normal)
	{
		Mode = EResolveMode::Immediate;
	}
	if (State.bHasPending && !State.Pending.IsExplicitlyNull() && !IsUsable(State.Pending.Get()))
	{
		State.bHasPending = false; // 待っていたゾーンが消えたので、それへの参照は持たない
		State.Pending.Reset();
	}
	const UACFCameraZoneComponent* Current = bSelectedInvalid ? nullptr : Previous;
	UACFCameraZoneComponent* Candidate = FindCandidate(State, Current, /*bUseMargin*/ Mode != EResolveMode::Teleport);

	bool bCommit = false;
	if (!bSelectedInvalid && Candidate == Previous)
	{
		State.bHasPending = false; // 選んでいるゾーンに戻った（またはまだその中にいる）ので、待っている変化は捨てる
		State.Pending.Reset();
		State.PendingElapsed = 0.f;
	}
	else if (Mode != EResolveMode::Normal)
	{
		bCommit = true;
	}
	else
	{
		const float Required = ACFCameraZoneSubsystemImpl::RequiredDelay(Current, Candidate);
		if (!State.bHasPending || State.Pending.Get() != Candidate)
		{
			State.bHasPending = true; // 新しい候補。ここから待ち始める
			State.Pending = Candidate;
			State.PendingElapsed = 0.f;
		}
		else
		{
			State.PendingElapsed += DeltaTime;
		}
		bCommit = State.PendingElapsed >= Required - 1e-4f;
	}

	if (bCommit)
	{
		State.Selected = Candidate;
		State.bHasPending = false;
		State.Pending.Reset();
		State.PendingElapsed = 0.f;
	}
#if !UE_BUILD_SHIPPING
	const uint64 RequestStart = bRecordCost ? FPlatformTime::Cycles64() : 0;
#endif
	SyncRequest(State, /*bCut*/ bCommit && Mode == EResolveMode::Teleport);
#if !UE_BUILD_SHIPPING
	if (bRecordCost)
	{
		Cost.RequestCycles += FPlatformTime::Cycles64() - RequestStart;
		++Cost.Updates;
	}
#endif
	// 一番外側の呼び出しが終わったときに伝える（FNotifyScope）。その時点で選択と要求は揃っていて、
	// 受け取る側が動いた後に State（Players の要素）は使わない。
	if (bCommit && (Candidate != Previous || bSelectedInvalid) && !bNotificationsClosed)
	{
		PendingNotifications.Add({ State.Player, Previous, Candidate });
	}
}

void UACFCameraZoneSubsystem::DispatchNotifications()
{
	if (bNotifying || bNotificationsClosed || PendingNotifications.IsEmpty())
	{
		return;
	}
	TGuardValue<bool> Guard(bNotifying, true);
	constexpr int32 MaxPerDispatch = 1024; // 全ての変化に別の変化で応える受け取り側がいても、ゲームスレッドを止めないため
	int32 Sent = 0;
	while (Sent < PendingNotifications.Num() && Sent < MaxPerDispatch)
	{
		const FZoneNotification Change = PendingNotifications[Sent++]; // コピーする。受け取る側がキューを増やすことがあるため
		ULocalPlayer* Player = Change.Player.Get();
		if (!Player)
		{
			continue; // プレイヤーのオブジェクトが消えた
		}
		// この配信の中で前の受け取り側が破棄したゾーンも渡す（配信が終わるまでは回収されない）。
		UACFCameraZoneComponent* Previous = Change.Previous.Get(/*bEvenIfGarbage*/ true);
		UACFCameraZoneComponent* New = Change.New.Get(/*bEvenIfGarbage*/ true);
		OnZoneSelectionChanged.Broadcast(Player, Previous, New);
		if (bNotificationsClosed)
		{
			return;
		}
		if (OnZoneChanged.IsBound())
		{
			OnZoneChanged.Broadcast(Player->GetPlayerController(GetWorld()), Previous, New);
			if (bNotificationsClosed)
			{
				return;
			}
		}
	}
	PendingNotifications.RemoveAt(0, Sent, EAllowShrinking::No);
	if (!PendingNotifications.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ACF Camera Zone: listeners keep changing selections; %d change(s) are told at the next call."), PendingNotifications.Num());
	}
}

void UACFCameraZoneSubsystem::SyncRequest(FPlayerState& State, bool bCut)
{
	ULocalPlayer* Player = State.Player.Get();
	UACFCameraSubsystem* Camera = ACFCameraZoneSubsystemImpl::GetCamera(Player);
	UACFCameraDirector* Director = Camera ? Camera->GetDirector() : nullptr;
	UWorld* World = GetWorld();
	if (!Director || !World)
	{
		return; // ACF のカメラが無いプレイヤー（テストの素のローカルプレイヤー）: 選択だけ
	}
	if (World->bIsTearingDown)
	{
		ReleasePlayer(State);
		return;
	}
	const UACFCameraZoneSettings* Settings = GetDefault<UACFCameraZoneSettings>();
	FACFCameraZoneRequestContext Context;
	Context.Director = Director;
	Context.Camera = Camera;
	APlayerController* Controller = Player->GetPlayerController(World);
	if (Controller && Controller->GetWorld() == World)
	{
		if (APawn* Pawn = Controller->GetPawn())
		{
			Context.FollowTarget.Actor = Pawn;
		}
		if (const APlayerCameraManager* CameraManager = Controller->PlayerCameraManager)
		{
			Context.bHasViewRotation = true;
			Context.ViewRotation = CameraManager->GetCameraCacheView().Rotation; // 最後に描いた視点
		}
		TWeakObjectPtr<APlayerController> WeakController(Controller);
		Context.SetControlRotation = [WeakController](const FRotator& Rotation)
		{
			if (APlayerController* PC = WeakController.Get())
			{
				PC->SetControlRotation(Rotation);
			}
		};
	}
	Context.bCut = bCut;
	Context.Time = World->GetRealTimeSeconds();
	Context.Priority = Settings->ZoneRequestPriority;
	Context.RetryDelay = Settings->RequestRetryDelay;
	Context.RetryMaxDelay = Settings->RequestRetryMaxDelay;
	// ゾーンの要求を止めている間は、要求は「ゾーン無し」に合わせる（解放する。選択は続ける）。
	State.Request.Update(Context, AreZoneRequestsSuppressed() ? nullptr : State.Selected.Get()); // 破棄された止め元はもう数えない
}

bool UACFCameraZoneSubsystem::PruneSuppressionSources()
{
	return SuppressionSources.RemoveAll([](const TWeakObjectPtr<UObject>& Source) { return !Source.IsValid(); }) > 0;
}

void UACFCameraZoneSubsystem::SyncAllRequests()
{
	for (FPlayerState& State : Players)
	{
		if (State.Player.IsValid())
		{
			SyncRequest(State);
		}
	}
}

void UACFCameraZoneSubsystem::SuppressZoneRequests(UObject* Source)
{
	PruneSuppressionSources();
	if (!Source || SuppressionSources.Contains(Source))
	{
		return;
	}
	const bool bWasSuppressed = !SuppressionSources.IsEmpty();
	SuppressionSources.Add(Source);
	if (!bWasSuppressed)
	{
		SyncAllRequests(); // ゾーンの要求を今外す
	}
}

bool UACFCameraZoneSubsystem::ReleaseZoneRequestSuppression(UObject* Source)
{
	PruneSuppressionSources();
	const bool bRemoved = Source && SuppressionSources.Remove(Source) > 0;
	if (bRemoved && SuppressionSources.IsEmpty())
	{
		SyncAllRequests(); // ゾーンの中にいるプレイヤーは、今そのカメラを取り戻す
	}
	return bRemoved;
}

bool UACFCameraZoneSubsystem::AreZoneRequestsSuppressed() const
{
	return SuppressionSources.ContainsByPredicate([](const TWeakObjectPtr<UObject>& Source) { return Source.IsValid(); });
}

UACFCameraZoneComponent* UACFCameraZoneSubsystem::GetZoneOfPlayer(const APlayerController* PlayerController) const
{
	return PlayerController ? GetSelectedZone(PlayerController->GetLocalPlayer()) : nullptr;
}

void UACFCameraZoneSubsystem::ReleaseAllZoneRequests()
{
	for (FPlayerState& State : Players)
	{
		ReleasePlayer(State);
	}
}

void UACFCameraZoneSubsystem::ReleasePlayer(FPlayerState& State)
{
	const UACFCameraSubsystem* Camera = ACFCameraZoneSubsystemImpl::GetCamera(State.Player.Get());
	State.Request.Release(Camera ? Camera->GetDirector() : nullptr);
	State.Selected.Reset();
	State.bHasPending = false;
	State.Pending.Reset();
	State.PendingElapsed = 0.f;
}

void UACFCameraZoneSubsystem::ResolvePlayersOf(const UACFCameraZoneComponent* Zone)
{
	for (FPlayerState& State : Players)
	{
		// 破棄中のゾーンの弱参照は既に無効なことがあるので、そのプレイヤーも決め直す。選んでいたゾーンが消えたらすぐに離れ
		// （Resolve）、待っていたものは捨てる。
		const bool bSelected = State.Selected.Get() == Zone || State.Selected.IsStale();
		const bool bPending = State.bHasPending && (State.Pending.Get() == Zone || State.Pending.IsStale());
		if (State.Player.IsValid() && (bSelected || bPending))
		{
			Resolve(State, EResolveMode::Normal, 0.f);
		}
	}
}

FACFCameraRequestHandle UACFCameraZoneSubsystem::GetZoneRequest(const ULocalPlayer* Player) const
{
	const FACFCameraZoneRequestState* State = GetRequestState(Player);
	return State ? State->GetHandle() : FACFCameraRequestHandle();
}

const FACFCameraZoneRequestState* UACFCameraZoneSubsystem::GetRequestState(const ULocalPlayer* Player) const
{
	const FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; });
	return Found ? &Found->Request : nullptr;
}

bool UACFCameraZoneSubsystem::GetPendingZone(const ULocalPlayer* Player, UACFCameraZoneComponent*& OutZone, float& OutElapsed) const
{
	OutZone = nullptr;
	OutElapsed = 0.f;
	const FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; });
	if (!Found || !Found->bHasPending)
	{
		return false;
	}
	OutZone = Found->Pending.Get();
	OutElapsed = Found->PendingElapsed;
	return true;
}

bool UACFCameraZoneSubsystem::GetPlayerDebug(const ULocalPlayer* Player, FACFCameraZonePlayerDebug& Out) const
{
	Out = FACFCameraZonePlayerDebug();
	const FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return Player && State.Player.Get() == Player; });
	if (!Found)
	{
		return false;
	}
	Out.Selected = Found->Selected;
	Out.bHasPending = Found->bHasPending;
	Out.Pending = Found->Pending;
	Out.PendingElapsed = Found->PendingElapsed;
	const UACFCameraZoneComponent* Current = IsUsable(Found->Selected.Get()) ? Found->Selected.Get() : nullptr;
	Out.PendingRequired = Found->bHasPending ? ACFCameraZoneSubsystemImpl::RequiredDelay(Current, Found->Pending.Get()) : 0.f;
	Out.NumTeleports = Found->NumTeleports;
	const FACFCameraZoneRequestState& Request = Found->Request;
	Out.RequestZone = Request.GetActiveZone();
	Out.ZoneRequest = Request.GetHandle();
	Out.bRequestFailed = Request.HasFailed();
	Out.bWaitingForRetry = Request.IsWaitingForRetry();
	Out.NumLost = Request.GetNumLost();
	const UWorld* World = GetWorld();
	Out.RetryIn = Request.IsWaitingForRetry() && World ? FMath::Max(0.0, Request.GetNextRetryTime() - World->GetRealTimeSeconds()) : 0.0;
	Out.bTrackingView = Request.IsTrackingView();
	Out.bRequestsSuppressed = AreZoneRequestsSuppressed();
	return true;
}

int32 UACFCameraZoneSubsystem::GetNumTeleports(const ULocalPlayer* Player) const
{
	const FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; });
	return Found ? Found->NumTeleports : 0;
}

UACFCameraZoneComponent* UACFCameraZoneSubsystem::GetSelectedZone(const ULocalPlayer* Player) const
{
	const FPlayerState* Found = Players.FindByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; });
	return Found ? Found->Selected.Get() : nullptr;
}

bool UACFCameraZoneSubsystem::RemovePlayer(const ULocalPlayer* Player)
{
	const int32 Index = Players.IndexOfByPredicate([Player](const FPlayerState& State) { return State.Player.Get() == Player; });
	if (!Player || Index == INDEX_NONE)
	{
		return false;
	}
	ReleasePlayer(Players[Index]);
	Players.RemoveAt(Index);
	return true;
}

int32 UACFCameraZoneSubsystem::GetNumPlayerStates() const
{
	int32 Num = 0;
	for (const FPlayerState& State : Players)
	{
		Num += State.Player.IsValid() ? 1 : 0;
	}
	return Num;
}

TStatId UACFCameraZoneSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UACFCameraZoneSubsystem, STATGROUP_Tickables);
}

void UACFCameraZoneSubsystem::Tick(float DeltaTime)
{
	// このフレームの Actor の後（Pawn は移動済み）、カメラの更新の前（LevelTick: Tickable のオブジェクト、次に
	// PlayerCameraManager）。この World の全てのローカルプレイヤーが対象で、ACF に要求が無いときも動く。
	UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (!GameInstance)
	{
		return;
	}
	// 受け取る側は、フレームの更新が全て終わってから呼ぶ（ローカルプレイヤーやゾーンを追加・削除することがあるため）。
	FNotifyScope Notify(*this);
	// 破棄された止め元は止めるのをやめる（要求はこのフレームの更新で戻る）。
	PruneSuppressionSources();
#if !UE_BUILD_SHIPPING
	// ACF.Zone.Profile: このフレームの更新の負荷を、計測中の値に加える。
	const uint64 TickStart = ProfileFramesLeft > 0 ? FPlatformTime::Cycles64() : 0;
	ON_SCOPE_EXIT
	{
		if (ProfileFramesLeft > 0)
		{
			ProfileTickCycles.Add(FPlatformTime::Cycles64() - TickStart);
			if (--ProfileFramesLeft == 0)
			{
				ReportProfile();
			}
		}
	};
#endif
	const TArray<ULocalPlayer*>& LocalPlayers = GameInstance->GetLocalPlayers();
	for (ULocalPlayer* Player : LocalPlayers)
	{
		const APlayerController* Controller = Player ? Player->GetPlayerController(World) : nullptr;
		if (!Controller || Controller->GetWorld() != World)
		{
			continue;
		}
		const APawn* Pawn = Controller->GetPawn();
		const FVector Location = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		FACFCameraZonePlayerUpdate Update;
		Update.Location = Pawn ? &Location : nullptr;
		Update.DeltaTime = DeltaTime; // ゲーム時間（Time Dilation が掛かる）。Pause 中は Tick しないので、待ち時間は進まない
		Update.Pawn = Pawn;
		{
			// 前のフレームから、このプレイヤーの ACF のカメラにゲームが NotifyTeleport したか。
			FPlayerState& State = FindOrAddState(Player);
			const UACFCameraSubsystem* Camera = ACFCameraZoneSubsystemImpl::GetCamera(Player);
			if (const UACFCameraDirector* Director = Camera ? Camera->GetDirector() : nullptr)
			{
				const uint32 Count = Director->GetNumTeleportNotifications();
				Update.bTeleport = State.bHasTeleportCount && Count != State.LastTeleportCount;
				State.LastTeleportCount = Count;
				State.bHasTeleportCount = true;
			}
			State.bDrivenByTick = true;
		}
		UpdatePlayer(Player, Update);
	}
	// この処理が更新したプレイヤーが、もうこの World のプレイヤーではない（GameInstance から削除された、または Controller が
	// 別の場所にいる）: そのゾーンの要求をすぐ外し、状態を捨てる。プレイヤーのオブジェクトが GC されるのを待たない。
	Players.RemoveAll([this, World, &LocalPlayers](FPlayerState& State)
	{
		ULocalPlayer* Player = State.Player.Get();
		if (!State.bDrivenByTick || !Player)
		{
			return false;
		}
		const APlayerController* Controller = Player->GetPlayerController(World);
		if (LocalPlayers.Contains(Player) && Controller && Controller->GetWorld() == World)
		{
			return false;
		}
		ReleasePlayer(State);
		return true;
	});
}

#if !UE_BUILD_SHIPPING
void UACFCameraZoneSubsystem::StartProfile(int32 Frames)
{
	ProfileFramesLeft = FMath::Clamp(Frames, 1, 100000);
	ProfileTickCycles.Reset(ProfileFramesLeft);
	SetCostRecording(true);
	UE_LOG(LogTemp, Display, TEXT("ACF.Zone.Profile: measuring the next %d frames of %s (%d zone(s), %d player(s))."), ProfileFramesLeft, *GetNameSafe(GetWorld()), GetNumZones(), GetNumPlayerStates());
}

void UACFCameraZoneSubsystem::ReportProfile()
{
	TArray<double> Us;
	Us.Reserve(ProfileTickCycles.Num());
	for (const uint64 Cycles : ProfileTickCycles)
	{
		Us.Add(FPlatformTime::ToMilliseconds64(Cycles) * 1000.0);
	}
	Us.Sort();
	auto At = [&Us](double Fraction) { return Us.IsEmpty() ? 0.0 : Us[FMath::Clamp(FMath::FloorToInt32(Fraction * (Us.Num() - 1) + 0.5), 0, Us.Num() - 1)]; };
	const double Updates = FMath::Max(Cost.Updates, 1);
	auto PerUpdate = [Updates](uint64 Cycles) { return FPlatformTime::ToMilliseconds64(Cycles) * 1000.0 / Updates; };
	UE_LOG(LogTemp, Display, TEXT("ACF.Zone.Profile: %d frames, %d zone(s): Tick p50 %.2f us, p95 %.2f us, max %.2f us (counters included). Per player update: geometry %.2f us (%.0f zones tested), resolver %.2f us (%.1f candidates), request %.2f us."),
		Us.Num(), GetNumZones(), At(0.5), At(0.95), Us.IsEmpty() ? 0.0 : Us.Last(), PerUpdate(Cost.GeometryCycles), Cost.ZonesTested / Updates, PerUpdate(Cost.ResolverCycles), Cost.Candidates / Updates, PerUpdate(Cost.RequestCycles));
	SetCostRecording(false);
	ProfileTickCycles.Empty();
}

namespace ACFCameraZoneDebug
{
	// ACF.Zone.Status: 登録されたゾーンと、この World の各ローカルプレイヤーの選択を表示する。
	static void Status(UWorld* World)
	{
		const UACFCameraZoneSubsystem* Subsystem = World ? World->GetSubsystem<UACFCameraZoneSubsystem>() : nullptr;
		if (!Subsystem)
		{
			UE_LOG(LogTemp, Display, TEXT("ACF.Zone.Status: no zone subsystem in %s."), *GetNameSafe(World));
			return;
		}
		TArray<UACFCameraZoneComponent*> Zones;
		Subsystem->GetZones(Zones);
		UE_LOG(LogTemp, Display, TEXT("ACF.Zone.Status: %d zone(s) in %s%s"), Zones.Num(), *World->GetName(), Subsystem->AreZoneRequestsSuppressed() ? TEXT(", zone requests SUPPRESSED") : TEXT(""));
		for (const UACFCameraZoneComponent* Zone : Zones)
		{
			UE_LOG(LogTemp, Display, TEXT("  %s: priority %d, %s, exit margin %.0f cm, enter / exit delay %.2f / %.2f s, volume %.3g cm3%s"), *GetNameSafe(Zone->GetOwner()), Zone->ZonePriority,
				Zone->IsZoneEnabled() ? TEXT("enabled") : TEXT("disabled"), Zone->ExitMargin, Zone->EnterDelay, Zone->ExitDelay, Zone->GetZoneVolume(), Zone->GetShapeComponent() ? TEXT("") : TEXT(" (no shape)"));
		}
		if (const UGameInstance* GameInstance = World->GetGameInstance())
		{
			for (ULocalPlayer* Player : GameInstance->GetLocalPlayers())
			{
				const UACFCameraZoneComponent* Selected = Subsystem->GetSelectedZone(Player);
				const FACFCameraZoneRequestState* Request = Subsystem->GetRequestState(Player);
				FString RequestText = TEXT("no state");
				if (Request)
				{
					RequestText = Request->GetHandle().IsValid() ? Request->GetHandle().ToString()
						: Request->HasFailed() ? FString(TEXT("no request (no preset)"))
						: Request->IsWaitingForRetry() ? FString::Printf(TEXT("lost %d time(s), retry at %.2f"), Request->GetNumLost(), Request->GetNextRetryTime())
						: FString(TEXT("no request"));
				}
				UACFCameraZoneComponent* Pending = nullptr;
				float Elapsed = 0.f;
				const FString PendingText = Subsystem->GetPendingZone(Player, Pending, Elapsed)
					? FString::Printf(TEXT(", pending %s for %.2f s"), Pending ? *GetNameSafe(Pending->GetOwner()) : TEXT("no zone"), Elapsed) : FString();
				UE_LOG(LogTemp, Display, TEXT("  player %s: %s%s, zone request %s"), *GetNameSafe(Player), Selected ? *GetNameSafe(Selected->GetOwner()) : TEXT("no zone"), *PendingText, *RequestText);
			}
		}
	}

		// ACF.Zone.Profile [Frames=300]: この World のゾーンのフレーム処理の負荷を、次のフレームにわたって計る（Development ビルド）。
	static void Profile(const TArray<FString>& Args, UWorld* World)
	{
		if (UACFCameraZoneSubsystem* Subsystem = World ? World->GetSubsystem<UACFCameraZoneSubsystem>() : nullptr)
		{
			Subsystem->StartProfile(Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 300);
		}
	}
	static FAutoConsoleCommandWithWorldAndArgs GProfileCmd(TEXT("ACF.Zone.Profile"), TEXT("Measure the Camera Zone frame driver over the next [Frames=300] frames (p50 / p95 / max, geometry / resolver / request)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Profile));

	static FAutoConsoleCommandWithWorld GStatusCmd(TEXT("ACF.Zone.Status"), TEXT("Camera Zones of this World and each local player's selected zone."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Status));
}
#endif
