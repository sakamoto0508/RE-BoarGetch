#include "Boar/BoarBase.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Boar/BoarMovementComponent.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "BrainComponent.h"
#include "Cage/Cage.h"
#include "Boar/BoarDiscoveryIconComponent.h"
#include "Boar/StateTree/BoarPatrolLocation.h"
#include "Capture/CaptureComponent.h"
#include "Component/FootstepDustComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "HAL/IConsoleManager.h"
#include "Components/StateTreeComponent.h"
#include "Algo/Find.h"
#include "Engine/Engine.h"
#include "REBoarGetch.h"

namespace
{
	/** 疲労ループ音の開始・停止のフェード時間（秒）。 */
	constexpr float TiredLoopFadeTime = 0.2f;

	/** 攻撃予備動作の再生速度の下限（0除算を避ける）。 */
	constexpr float MinAttackTelegraphPlayRate = 0.01f;

	/** 切り返し中の旋回ループMontageの再生速度の下限。 */
	constexpr float MinEscapeTurnLoopPlayRate = 0.1f;

	/** 檻からの解放先を抽選する最大回数。 */
	constexpr int32 MaxReleaseLocationAttempts = 30;

	/** 檻からの解放先と檻の壁の間に空ける距離（cm）。 */
	constexpr double ReleaseCageClearanceCm = 50.0;

	/** 逃走・切り返しのデバッグログ。0=無効、1=Output Log、2=Output Log＋画面表示。 */
	int32 GBoarEscapeTurnDebug = 0;
	FAutoConsoleVariableRef CVarBoarEscapeTurnDebug(
		TEXT("Boar.AI.EscapeTurnDebug"),
		GBoarEscapeTurnDebug,
		TEXT("通常Boarの逃走・切り返しのデバッグログ。0 = 無効、1 = Output Log（LogREBoarGetch）、2 = Output Log＋画面表示。"),
		ECVF_Cheat);

	/** 移動アニメーションのデバッグログ。0=無効、1=Output Log。 */
	int32 GBoarAnimDebug = 0;

	/** 移動アニメーションのデバッグログを出す間隔（秒）。 */
	constexpr float AnimDebugInterval = 0.2f;

	/** PIE中にコンソールで切り替えても効くよう、プレイ中の全Boarのログ用Timerを張り直す。 */
	void HandleAnimDebugChanged(IConsoleVariable*)
	{
		for (TObjectIterator<ABoarBase> It; It; ++It)
		{
			if (!It->IsTemplate() && It->HasActorBegunPlay())
			{
				It->RefreshAnimDebugTimer();
			}
		}
	}

	FAutoConsoleVariableRef CVarBoarAnimDebug(
		TEXT("Boar.AI.AnimDebug"),
		GBoarAnimDebug,
		TEXT("Boarの移動アニメーションのデバッグログ（0.2秒ごと）。0 = 無効、1 = Output Log（LogREBoarGetch）。"),
		FConsoleVariableDelegate::CreateStatic(&HandleAnimDebugChanged),
		ECVF_Cheat);

	/** AnimBP（ABP_NormalBoar）の変数を名前で読む（デバッグ表示用。無ければNaN）。 */
	double ReadAnimNumber(const UObject* Object, const TCHAR* Name)
	{
		const FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
		if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
		{
			const void* Value = Numeric->ContainerPtrToValuePtr<void>(Object);
			return Numeric->IsFloatingPoint()
				       ? Numeric->GetFloatingPointPropertyValue(Value)
				       : static_cast<double>(Numeric->GetSignedIntPropertyValue(Value));
		}

		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
			return Bool->GetPropertyValue_InContainer(Object) ? 1.0 : 0.0;

		return TNumericLimits<double>::Max();
	}

	const TCHAR* PivotReasonName(EBoarEscapePivotReason Reason)
	{
		switch (Reason)
		{
		case EBoarEscapePivotReason::Reevaluate: return TEXT("ReevaluatePivot");
		case EBoarEscapePivotReason::NaturalObstacle: return TEXT("ObstaclePivot");
		default: return TEXT("None");
		}
	}

	// デバッグログ用の名前。リフレクション（StaticEnum）に頼らず、IDEの解析でも解決できる形にする。
	FString EscapePhaseName(EBoarEscapeTurnPhase Phase)
	{
		switch (Phase)
		{
		case EBoarEscapeTurnPhase::None: return TEXT("None");
		case EBoarEscapeTurnPhase::StartTurn: return TEXT("StartTurn");
		case EBoarEscapeTurnPhase::Decelerate: return TEXT("Decelerate");
		case EBoarEscapeTurnPhase::Brace: return TEXT("Brace");
		case EBoarEscapeTurnPhase::Hold: return TEXT("Hold");
		case EBoarEscapeTurnPhase::Accelerate: return TEXT("Accelerate");
		}
		return FString::Printf(TEXT("Phase%d"), static_cast<int32>(Phase));
	}

	const TCHAR* ArchetypeName(EBoarArchetype Archetype)
	{
		switch (Archetype)
		{
		case EBoarArchetype::Normal: return TEXT("Normal");
		case EBoarArchetype::PlayerAttacker: return TEXT("PlayerAttacker");
		case EBoarArchetype::EscapeSpecialist: return TEXT("EscapeSpecialist");
		case EBoarArchetype::CageBreaker: return TEXT("CageBreaker");
		}
		return TEXT("Unknown");
	}
}

// CharacterMovementは演出用の移動時間倍率を持つUBoarMovementComponentにする（Component名・既存設定はそのまま）。
ABoarBase::ABoarBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBoarMovementComponent>(CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	RefreshStaminaReadouts();
	CaptureComponent = CreateDefaultSubobject<UCaptureComponent>(TEXT("CaptureComponent"));

	FootstepDustComponent = CreateDefaultSubobject<UFootstepDustComponent>(TEXT("FootstepDustComponent"));
	FootstepDustComponent->BoarArchetypes = {EBoarArchetype::EscapeSpecialist};
	FootstepDustComponent->MinSpeed = 420.0f;
	FootstepDustComponent->FullStrengthSpeed = 650.0f;
	FootstepDustComponent->MinStrength = FFootstepDustStrength(
		/*SpawnCount=*/4, /*SizeScale=*/0.60f, /*Lifetime=*/0.40f, /*KickSpeed=*/120.0f, /*KickUp=*/40.0f,
		               /*StreakCount=*/0);
	FootstepDustComponent->FullStrength = FFootstepDustStrength(
		/*SpawnCount=*/8, /*SizeScale=*/0.90f, /*Lifetime=*/0.55f, /*KickSpeed=*/260.0f, /*KickUp=*/55.0f,
		               /*StreakCount=*/2);
	FootstepDustComponent->StreakMinSpeed = 560.0f;
	FootstepDustComponent->StreakLength = 90.0f;
	FootstepDustComponent->Spread = 0.45f;
	FootstepDustComponent->MinIntervalPerFoot = 0.08f;

	DiscoveryIconComponent = CreateDefaultSubobject<UBoarDiscoveryIconComponent>(TEXT("DiscoveryIconComponent"));
	DiscoveryIconComponent->SetupAttachment(GetRootComponent());
}

// Blueprintの既定値を含めてActorが完成した後にDataAsset設定を適用する。
// スタミナ非対応個体は毎フレーム処理が不要なのでActor Tick自体を止める。
void ABoarBase::BeginPlay()
{
	Super::BeginPlay();

	// プレイヤーのSpringArmはCamera ChannelでTraceするため、Boarと重なるとカメラが急に寄ってしまう。
	// Pawn・CharacterMeshの既定ではCameraをBlockするので、Blueprint側の設定に関わらずIgnoreにする。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	if (USkeletalMeshComponent* SkeletalMesh = GetMesh())
	{
		SkeletalMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	InitializeForStage();

	// 無効のときはTimerを張らない（全Boarで空回りさせない）。
	RefreshAnimDebugTimer();
}

void ABoarBase::RefreshAnimDebugTimer()
{
	UWorld* World = GetWorld();
	if (!World)
		return;

	FTimerManager& Timers = World->GetTimerManager();
	if (GBoarAnimDebug == 0)
	{
		Timers.ClearTimer(AnimDebugTimerHandle);
	}
	else if (!Timers.IsTimerActive(AnimDebugTimerHandle))
	{
		Timers.SetTimer(AnimDebugTimerHandle, this, &ABoarBase::LogAnimDebug, AnimDebugInterval, true);
	}
}

void ABoarBase::LogAnimDebug() const
{
	LogAnimDebugEvent(TEXT("tick"));
}

// Gameplay側（実速度・MaxWalkSpeed・段階・向き追従）とAnimation側（ABPの入力値・Montageの再生／保持状態）を1行に並べ、
void ABoarBase::LogAnimDebugEvent(const TCHAR* Trigger) const
{
	if (GBoarAnimDebug == 0)
		return;

	const USkeletalMeshComponent* SkeletalMesh = GetMesh();
	const UAnimInstance* AnimInstance = SkeletalMesh ? SkeletalMesh->GetAnimInstance() : nullptr;
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const UWorld* World = GetWorld();
	FString MontageText = TEXT("none");

	if (AnimInstance != nullptr)
	{
		if (const UAnimMontage* Montage = AnimInstance->GetCurrentActiveMontage())
		{
			// playing=0のままweightが残っていれば、自動Blend Out無効のMontageが最終フレームで保持されている。
			MontageText = FString::Printf(
				TEXT("%s pos=%.2f/%.2f rate=%.2f playing=%d slotWeight=%.2f"), *Montage->GetName(),
				AnimInstance->Montage_GetPosition(Montage), Montage->GetPlayLength(),
				AnimInstance->Montage_GetPlayRate(Montage),
				AnimInstance->Montage_IsPlaying(Montage) ? 1 : 0,
				AnimInstance->GetSlotMontageGlobalWeight(FName(TEXT("DefaultSlot"))));
		}
	}

	FString StateText = TEXT("-");

	if (const AController* OwnerController = GetController())
	{
		if (const UStateTreeComponent* StateTree = OwnerController->FindComponentByClass<UStateTreeComponent>())
		{
			// GetActiveStateNamesはGameplay Debuggerがあるビルド（Shipping以外）にだけ存在する。
#if WITH_GAMEPLAY_DEBUGGER
			TArray<FString> Names;

			for (const FName& Name : StateTree->GetActiveStateNames())
				Names.Add(Name.ToString());

			StateText = FString::Join(Names, TEXT("/"));
#else
			(void)StateTree;
#endif
		}
	}

	UE_LOG(LogREBoarGetch, Log,
	       TEXT(
		       "[AnimDebug] %s(%s) %s t=%.2f state=%s speed=%.0f maxWalk=%.0f escaping=%d phase=%s orient=%d | abpSpeed=%.0f norm=%.2f blendX=%.2f playRate=%.2f mode=%.0f charging=%.0f tired=%.0f | montage=%s"
	       ),
	       *GetName(), ArchetypeName(BoarArchetype), Trigger,
	       World ? World->GetTimeSeconds() : 0.0, *StateText, GetVelocity().Size2D(), Move ? Move->MaxWalkSpeed : 0.0f,
	       bIsEscaping ? 1 : 0, *EscapePhaseName(EscapeMotion.GetState().Phase),
	       Move && Move->bOrientRotationToMovement ? 1 : 0,
	       ReadAnimNumber(AnimInstance, TEXT("Speed")), ReadAnimNumber(AnimInstance, TEXT("NormalizedSpeed")),
	       ReadAnimNumber(AnimInstance, TEXT("LocomotionBlendX")),
	       ReadAnimNumber(AnimInstance, TEXT("LocomotionPlayRate")),
	       ReadAnimNumber(AnimInstance, TEXT("LocomotionMode")), ReadAnimNumber(AnimInstance, TEXT("bIsCharging")),
	       ReadAnimNumber(AnimInstance, TEXT("bIsTired")), *MontageText);
}

void ABoarBase::InitializeForStage()
{
	if (bSettingsInitialized)
		return;

	ApplyArchetypeDefaults();
	Stamina.InitializeForStage(ActiveSettings.MaxStamina, ActiveSettings.bUseStamina);
	RefreshStaminaReadouts();
	UpdateTickEnabled();
	bSettingsInitialized = true;
}

void ABoarBase::SetStageStopped(bool bStopped)
{
	if (AAIController* AI = Cast<AAIController>(GetController()); IsValid(AI))
	{
		if (bStopped)
			AI->StopMovement();

		if (UBrainComponent* Brain = AI->GetBrainComponent(); IsValid(Brain))
		{
			if (bStopped)
				Brain->StopLogic(TEXT("Stage stopped"));
			else if (!IsCaptured())
				Brain->RestartLogic();
		}
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		// 開始前の慣性も残さない。Brainの通知で捕獲状態が変わり得るため、Walking復帰の直前に確認する。
		Move->StopMovementImmediately();
		if (bStopped)
			Move->DisableMovement();
		else if (!IsCaptured())
			Move->SetMovementMode(MOVE_Walking);
	}

	if (bStopped)
		StopBoarLoopingSounds();
}

// Tickが有効なのは原則としてスタミナ対応かつ未捕獲の個体だけ。
void ABoarBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return;

	UpdateStamina(DeltaSeconds);
	TickEscapeTurn(DeltaSeconds);
}

void ABoarBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(AnimDebugTimerHandle);

	// Destroy・Level遷移・PIE終了で向き追従や速度を変えたまま残さない。
	ResetEscapeMotion();
	StopBoarLoopingSounds();
	Super::EndPlay(EndPlayReason);
}

// Componentで二重捕獲を拒否してから、GameModeへ檻収容・カウント・ドロップ処理を委譲する。
void ABoarBase::Capture()
{
	CaptureWithFeedback(true);
}

bool ABoarBase::CaptureWithFeedback(bool bSharedFeedback)
{
	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return false;
	if (!CaptureComponent || !CaptureComponent->Capture(nullptr))
		return false;
	// デバッグ：どの段階で捕まったか（切り返しの好機で捕まえられたか、通常走行中か）を残す。
	if (IsEscapeTurnDebugEnabled())
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		LogEscapeTurn(FString::Printf(
			TEXT("CapturedDuring phase=%s lastPivot=%s sinceLastPivotStart=%.2fs speed=%.0f threatDist=%.0f"),
			*EscapePhaseName(EscapeMotion.GetState().Phase), PivotReasonName(EscapeMotion.GetState().LastPivotReason),
			Now - EscapeMotion.GetState().LastPivotTime,
			GetVelocity().Size2D(), GetEscapeThreatDistance()));
	}

	// 切り返し中に捕獲されても、向き追従・速度倍率を捕獲前の状態へ戻してから止める。
	ResetEscapeMotion();
	StopBoarLoopingSounds();
	SetActorTickEnabled(false);

	// 捕獲中は認識更新が止まるため、捕獲前の「認識中」が残ると解放後の最初の発見を通知できない。
	bPlayerAwareForDiscovery = false;

	// 捕獲に成功したBoarは、演出が終わるまで元の位置に残す。確定を待つか即時確定するかはGameModeが決める。
	ABoarGameMode::BeginCaptureResolution(this, bSharedFeedback);
	return true;
}

bool ABoarBase::IsCaptured() const
{
	return CaptureComponent != nullptr && CaptureComponent->IsCaptured();
}

// 各候補を「安い距離判定 -> 視野角 -> Visibility Trace」の順で絞り込み、
// 条件を満たした最寄り対象だけをStateTree向けキャッシュへ保存する。
bool ABoarBase::RefreshPerceptionTargets()
{
	if (IsCaptured())
	{
		RememberedThreatPlayer.Reset();
		PerceivedPlayer = nullptr;
		PerceivedCage = nullptr;
		PerceivedPlayerDistance = BIG_NUMBER;
		PerceivedCageDistance = BIG_NUMBER;
		return false;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
		return false;

	PerceivedPlayer = nullptr;
	PerceivedCage = nullptr;
	PerceivedPlayerDistance = BIG_NUMBER;
	PerceivedCageDistance = BIG_NUMBER;

	// 視界条件を満たすプレイヤーのうち、一番近い対象を取得する。
	const int32 NumPlayers = UGameplayStatics::GetNumPlayerControllers(World);
	for (int32 i = 0; i < NumPlayers; ++i)
	{
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, i);
		if (PlayerPawn == nullptr)
			continue;

		const float Distance = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
		if (Distance < PerceivedPlayerDistance && CanDetectTarget(PlayerPawn, Distance))
		{
			PerceivedPlayer = PlayerPawn;
			PerceivedPlayerDistance = Distance;
		}
	}

	// 逃走中は背を向けて視野角から外れるため、記憶範囲内のプレイヤーは見えていなくても認識を続ける。
	if (PerceivedPlayer != nullptr)
	{
		RememberedThreatPlayer = PerceivedPlayer;
	}
	else if (APawn* Remembered = RememberedThreatPlayer.Get())
	{
		const float Distance = FVector::Dist(GetActorLocation(), Remembered->GetActorLocation());
		if (ActiveSettings.ThreatMemoryRange > 0.0f && Distance <= ActiveSettings.ThreatMemoryRange)
		{
			PerceivedPlayer = Remembered;
			PerceivedPlayerDistance = Distance;
		}
		else
		{
			RememberedThreatPlayer.Reset();
		}
	}

	// 逃走中（EscapeTurn有効の種別）は、逃げ切るまで逃げている相手を認識し続ける。
	// 見失ってすぐ徘徊へ戻り、また見つけて逃げ始める…の繰り返しを防ぐ。
	UpdateEscapeThreatHold();

	// 警戒音はPlayerを「新たに」認識した瞬間だけ。認識の継続中・Cooldown中は鳴らさない。
	const bool bAwareNow = PerceivedPlayer != nullptr;
	if (bAwareNow && !bPlayerAwareForAudio && ActiveSettings.Audio.Alert
		&& World->GetTimeSeconds() - LastAlertSoundTime >= ActiveSettings.Audio.AlertCooldown)
	{
		LastAlertSoundTime = World->GetTimeSeconds();
		PlayBoarSound(ActiveSettings.Audio.Alert);
	}
	bPlayerAwareForAudio = bAwareNow;

	// 発見通知は警戒音のCooldownや音の設定に縛られず、遷移のたびに出す（連打の間引きは受け手の演出が決める）。
	// 受け手の処理中に再び認識更新が呼ばれても二重に通知しないよう、前回状態を先に更新してから通知する。
	const bool bNewlyDiscovered = bAwareNow && !bPlayerAwareForDiscovery;
	bPlayerAwareForDiscovery = bAwareNow;
	if (bNewlyDiscovered)
	{
		OnPlayerDiscovered.Broadcast(this, PerceivedPlayer);
	}

	// 視界条件を満たす檻のうち、一番近い対象を取得する。
	for (TActorIterator<ACage> It(World); It; ++It)
	{
		ACage* Cage = *It;

		// 破壊済みの檻は認識対象から除外する
		if (Cage == nullptr || Cage->GetIsCageDestroyed())
			continue;

		FVector ClosestPointOnCage;
		const float CollisionDistance = Cage->ActorGetDistanceToCollision(
			GetActorLocation(), ECC_Pawn, ClosestPointOnCage);

		const float Distance = CollisionDistance >= 0.0f
			                       ? CollisionDistance
			                       : FVector::Dist(GetActorLocation(), Cage->GetActorLocation());
		if (Distance < PerceivedCageDistance && CanDetectTarget(Cage, Distance))
		{
			PerceivedCage = Cage;
			PerceivedCageDistance = Distance;
		}
	}

	return PerceivedPlayer != nullptr || PerceivedCage != nullptr;
}

// 視線Traceの終点。Actor原点は檻のように床面(z=0)にあり床メッシュへ刺さるため、当たり判定の中心を狙う。
// 当たり判定を持つComponentが無い場合だけActor原点を使う。
static FVector GetSightTargetLocation(const AActor* TargetActor)
{
	FVector Origin, Extent;
	TargetActor->GetActorBounds(true, Origin, Extent);
	return Extent.IsNearlyZero() ? TargetActor->GetActorLocation() : Origin;
}

bool ABoarBase::CanDetectTarget(const AActor* TargetActor, float Distance) const
{
	if (TargetActor == nullptr || Distance > ActiveSettings.SightRange)
		return false;

	// 水平方向のAIなので、高低差を除いた方向ベクトルで視野角を判定する。
	const FVector ToTarget = (TargetActor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();

	// 設定値は視野全体の角度なので、正面ベクトルとの比較には半角を使う。
	const float HalfSightAngle = FMath::Clamp(ActiveSettings.SightAngleDegrees * 0.5f, 0.0f, 180.0f);
	const float SightDotThreshold = FMath::Cos(FMath::DegreesToRadians(HalfSightAngle));
	const bool bInsideSightAngle = FVector::DotProduct(Forward, ToTarget) >= SightDotThreshold;
	const bool bInsideAbsoluteRange = Distance <= ActiveSettings.AbsoluteDetectionRange;

	// 通常は正面の視野角内だけ認識し、至近距離では角度条件を免除する。
	if (!bInsideSightAngle && !bInsideAbsoluteRange)
		return false;

	UWorld* World = GetWorld();
	if (World == nullptr)
		return false;

	FHitResult HitResult;

	// SCENE_QUERY_STAT名を付け、Insights/Collision Analyzerで視界Traceだけ識別できるようにする。
	// 複雑なMeshポリゴン判定は不要なのでbTraceComplex=falseとし、自分自身は除外する。
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BoarSight), false, this);

	// 最初の遮蔽物だけ分かればよいためSingle Traceを使う。
	const bool bHit = World->LineTraceSingleByChannel(
		HitResult,
		GetPawnViewLocation(),
		GetSightTargetLocation(TargetActor),
		ECC_Visibility,
		QueryParams);

	// Traceが何にも当たらない場合と、対象自身が最初に当たる場合だけ視線が通っている。
	return !bHit || HitResult.GetActor() == TargetActor;
}

// 種別変更API。BPやデバッグ用途でランタイム切替できるようにする。
void ABoarBase::SetBoarArchetype(EBoarArchetype NewArchetype)
{
	// 種別の再初期化で回復状態を捨てると回復完了イベントが来ないため、旧種別のループを明示的に止める。
	StopBoarLoopingSounds();
	BoarArchetype = NewArchetype;
	ApplyArchetypeDefaults();
	Stamina.Reset(ActiveSettings.MaxStamina);
	RefreshStaminaReadouts();
	ResetEscapeMotion();
}

// RefreshPerceptionTargetsで保存した認識結果を使い、種類ごとの仕様に従って優先対象を決める。
void ABoarBase::GetTargetPreference(bool& bOutPreferPlayer, bool& bOutPreferCage, bool& bOutPreferEscape) const
{
	const bool bHasPlayer = PerceivedPlayer != nullptr;
	const bool bHasCage = IsValid(PerceivedCage) &&
		!PerceivedCage->GetIsCageDestroyed() &&
		ActiveSettings.bCanAttackCage &&
		PerceivedCage->GetCapturedBoarCount() > 0;
	bOutPreferPlayer = false;
	bOutPreferCage = false;
	bOutPreferEscape = false;

	switch (BoarArchetype)
	{
	case EBoarArchetype::Normal:
		bOutPreferEscape = bHasPlayer;
		bOutPreferCage = !bHasPlayer && bHasCage;
		break;
	case EBoarArchetype::PlayerAttacker:
		bOutPreferPlayer = bHasPlayer;
		bOutPreferCage = !bHasPlayer && bHasCage;
		break;
	case EBoarArchetype::EscapeSpecialist:
		bOutPreferEscape = bHasPlayer;
		break;
	case EBoarArchetype::CageBreaker:
		bOutPreferCage = bHasCage;
		bOutPreferPlayer = !bHasCage && bHasPlayer;
		break;
	default:
		break;
	}
}

// 逃走優先かどうかを返す。スタミナ回復中は強制的に逃走側へ寄せる。
// スタミナ回復中は優先度に関係なく逃走を選ぶ。
// それ以外は設定された優先度で判定する。
bool ABoarBase::ShouldPreferEscape() const
{
	if (ActiveSettings.bUseStamina && Stamina.IsRecovering())
		return true;

	return ActiveSettings.EscapePriorityWeight > FMath::Max(ActiveSettings.PlayerPriorityWeight,
	                                                        ActiveSettings.CagePriorityWeight);
}

float ABoarBase::GetAttackTelegraphDuration() const
{
	if (ActiveSettings.AttackTelegraphAnimation)
	{
		return ActiveSettings.AttackTelegraphAnimation->GetPlayLength() / FMath::Max(
			ActiveSettings.AttackTelegraphPlayRate, MinAttackTelegraphPlayRate);
	}

	return FMath::Max(ActiveSettings.AttackTelegraphDuration, 0.0f);
}

bool ABoarBase::IsPlayerAttackReady() const
{
	const UWorld* World = GetWorld();
	return World != nullptr && World->GetTimeSeconds() >= NextPlayerAttackTime;
}

bool ABoarBase::CanStartPlayerAttack() const
{
	return !IsCaptured() && IsValid(PerceivedPlayer)
		&& PerceivedPlayerDistance <= ActiveSettings.PlayerAttackRange && IsPlayerAttackReady();
}

void ABoarBase::StartPlayerAttackCooldown()
{
	if (const UWorld* World = GetWorld())
	{
		NextPlayerAttackTime = World->GetTimeSeconds() + ActiveSettings.PlayerAttackCooldown;
	}
}

void ABoarBase::BeginChargeHitTracking()
{
	ChargeCageWalls.Reset();
	bTrackingChargeHit = true;
	bChargeBlockingHit = false;
}

void ABoarBase::EndChargeHitTracking()
{
	ChargeCageWalls.Reset();
	bTrackingChargeHit = false;
	bChargeBlockingHit = false;
}

bool ABoarBase::HasChargeHitCage(const ACage& Cage) const
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Contact : ChargeCageWalls)
	{
		const UPrimitiveComponent* Wall = Contact.Get();
		if (Wall && Wall->GetOwner() == &Cage && Wall->IsQueryCollisionEnabled()
			&& Wall->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			return true;
	}
	return false;
}

// 突進中の接触だけを記録する。プレイヤーへのダメージ・スタンは
// BoarPlayerCharacterが同じBlocking Hitから既存処理で適用するため、ここでは与えない。
void ABoarBase::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
                          bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse,
                          const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);

	if (!bTrackingChargeHit)
		return;

	// 坂や段差など歩行可能な面との接触は、突進を止める障害物として扱わない。
	if (const UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->IsWalkable(Hit))
			return;
	}

	bChargeBlockingHit = true;

	// 後退の条件は従来どおり。檻への命中だけは、歩行不可面を実際にブロックした相手も記録する。
	if (Hit.bBlockingHit && IsValid(OtherComp) && OtherComp->GetOwner() == Other && Cast<ACage>(Other))
		ChargeCageWalls.AddUnique(OtherComp);
}

/** 檻が破壊されたときに、捕獲中のイノシシを解放して周囲へ移動させる。 */
void ABoarBase::ReleaseBoar()
{
	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return;
	// 捕獲済みの個体だけを解放対象にし、二重解放を防止する。
	if (CaptureComponent == nullptr || !CaptureComponent->IsCaptured())
		return;

	// 捕獲時に停止したAIと、檻から歩いて出るための目的地を準備する。
	AAIController* AIController = Cast<AAIController>(GetController());
	FVector ReleaseLocation = GetActorLocation();
	bool bFoundReleaseLocation = false;

	// 瞬間移動は行わず、現在地から到達可能なNavMesh上の地点を移動先にする。
	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(World))
		{
			const FVector CapsuleExtent = GetCapsuleComponent()->GetCollisionShape().GetExtent();
			const double BoarHeight = 2.0 * CapsuleExtent.Z;
			const double Clearance = CapsuleExtent.X + ReleaseCageClearanceCm;

			// 檻の範囲内を目的地にすると、復旧した壁の中に閉じ込められる。中にいる檻の大きさだけ探索を広げ、外側だけを選ぶ。
			float SearchRadius = ReleaseRadius;
			TArray<FBox, TInlineAllocator<2>> CageBounds;
			for (TActorIterator<ACage> It(World); It; ++It)
			{
				const FBox Bounds = It->GetBoarBlockingBounds(*this);
				if (!Bounds.IsValid)
					continue;

				CageBounds.Add(Bounds);
				if (BoarPatrolLocation::IsWithinCageClearance(Bounds, GetNavAgentLocation(), BoarHeight, Clearance))
					SearchRadius = FMath::Max(SearchRadius, ReleaseRadius + static_cast<float>(Bounds.GetExtent().Size2D()));
			}

			for (int32 Attempt = 0; Attempt < MaxReleaseLocationAttempts && !bFoundReleaseLocation; ++Attempt)
			{
				FNavLocation NavLocation;
				if (!NavigationSystem->GetRandomReachablePointInRadius(GetActorLocation(), SearchRadius, NavLocation))
					break;

				bFoundReleaseLocation = !CageBounds.ContainsByPredicate([&](const FBox& Bounds)
				{
					return BoarPatrolLocation::IsWithinCageClearance(Bounds, NavLocation.Location, BoarHeight, Clearance);
				});
				if (bFoundReleaseLocation)
					ReleaseLocation = NavLocation.Location;
			}
		}
	}

	if (AIController)
	{
		// 通常StateTreeのMove Toと解放移動が競合しないよう、一時的に停止する。
		AIController->StopMovement();

		if (UBrainComponent* BrainComponent = AIController->GetBrainComponent())
		{
			BrainComponent->StopLogic(TEXT("Leaving cage"));
		}
	}

	if (!CaptureComponent->Release())
	{
		FinishReleaseMovement();
		return;
	}

	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
		It->ForgetBoar(this);

	// 回復停止中に捕獲された個体が速度0のまま解放移動できなくならないよう、スタミナを満タンへ戻す。
	Stamina.Reset(ActiveSettings.MaxStamina);
	RefreshStaminaReadouts();
	bIsEscaping = false;
	ResetEscapeMotion();
	ApplyMovementSpeed();

	// 捕獲前と同じ条件で毎フレーム更新へ戻す（逃走状態は直前のResetEscapeMotionで解除済み）。
	UpdateTickEnabled();

	PerceivedPlayer = nullptr;
	PerceivedCage = nullptr;
	PerceivedPlayerDistance = BIG_NUMBER;
	PerceivedCageDistance = BIG_NUMBER;

	if (AIController == nullptr || !bFoundReleaseLocation)
	{
		FinishReleaseMovement();
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Boar] %s を解放しました（解放後の移動先なし）。"),
		       *GetNameSafe(this));
		return;
	}

	bIsLeavingCage = true;

	// 解放移動が終わったタイミングで通常StateTreeへ復帰するため、完了通知を監視する。
	AIController->ReceiveMoveCompleted.AddUniqueDynamic(
		this, &ABoarBase::HandleReleaseMoveCompleted);

	const EPathFollowingRequestResult::Type MoveResult = AIController->MoveToLocation(
		ReleaseLocation, ReleaseAcceptanceRadius);

	if (MoveResult != EPathFollowingRequestResult::RequestSuccessful)
	{
		FinishReleaseMovement();
	}

	UE_LOG(LogREBoarGetch, Log, TEXT("[Boar] Released %s. MoveTarget=%s"),
	       *GetNameSafe(this), *ReleaseLocation.ToCompactString());
}

void ABoarBase::HandleReleaseMoveCompleted(
	FAIRequestID RequestID, EPathFollowingResult::Type Result)
{
	// 成否にかかわらず解放移動を終了し、通常AIが停止したままになることを防ぐ。
	(void)RequestID;
	(void)Result;
	FinishReleaseMovement();
}

void ABoarBase::FinishReleaseMovement()
{
	bIsLeavingCage = false;

	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		// 次回の解放時に通知が重複しないよう、登録したDelegateを解除する。
		AIController->ReceiveMoveCompleted.RemoveDynamic(
			this, &ABoarBase::HandleReleaseMoveCompleted);

		if (UBrainComponent* BrainComponent = AIController->GetBrainComponent())
		{
			// 解放移動後は既存のStateTreeに制御を戻し、通常の徘徊を再開する。
			if (ABoarGameMode::IsStageProgressAllowed(this))
				BrainComponent->RestartLogic();
		}
	}
}

// スタミナの正規化値を返す。スタミナ非対応種別は常に1.0を返す。
float ABoarBase::GetStaminaNormalized() const
{
	return Stamina.GetNormalized(ActiveSettings.MaxStamina, ActiveSettings.bUseStamina);
}

void ABoarBase::RefreshStaminaReadouts()
{
	CurrentStamina = Stamina.GetCurrent();
	bIsRecoveringStamina = Stamina.IsRecovering();
}

// DataAssetから種別に応じた基本パラメータを一括設定する。
void ABoarBase::ApplyArchetypeDefaults()
{
	const FBoarArchetypeSettings& Settings = BoarDataAsset
		                                         ? BoarDataAsset->GetSettings(BoarArchetype)
		                                         : UBoarDataAsset::GetDefaultSettings(BoarArchetype);

	ActiveSettings = Settings;

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->RotationRate.Yaw = Settings.TurnRateDegreesPerSecond;
		Move->MaxWalkSpeed = ActiveSettings.BaseWalkSpeed;
	}

	// ランタイムで種別を切り替えた場合もTick状態を新しい設定へ同期する。
	UpdateTickEnabled();
}

void ABoarBase::UpdateStamina(float DeltaSeconds)
{
	if (!ActiveSettings.bUseStamina || IsCaptured())
		return;

	const FBoarStaminaSettings Settings{
		ActiveSettings.MaxStamina,
		ActiveSettings.StaminaDrainPerSecond,
		ActiveSettings.StaminaRecoveryPerSecond,
		ActiveSettings.StaminaRecoverExitRatio,
		ActiveSettings.bUseStamina,
		ActiveSettings.bDrainStaminaOnlyWhileEscaping,
	};
	const bool bIsMoving = GetVelocity().SizeSquared2D() > FMath::Square(ActiveSettings.MovingSpeedThreshold);
	const EBoarStaminaUpdate Result = Stamina.Update(DeltaSeconds, bIsMoving, bIsEscaping, Settings);
	RefreshStaminaReadouts();
	if (Result == EBoarStaminaUpdate::NoSideEffects)
		return;

	// 0到達の1回だけ移動要求を止める。以後はStateTreeの回復Stateが再移動を抑止する。
	if (Result == EBoarStaminaUpdate::Exhausted && ActiveSettings.bStopWhileRecoveringStamina)
	{
		StopForStaminaRecovery();
	}

	// 移動停止に伴う通知で種別や回復状態が変わる可能性があるため、枯渇SEの前に読み直す。
	if (Result == EBoarStaminaUpdate::Exhausted && Stamina.IsRecovering())
	{
		PlayBoarSound(ActiveSettings.Audio.StaminaExhausted);
		if (ActiveSettings.Audio.TiredLoop && !TiredLoopComponent && GetGameInstance())
			if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
				TiredLoopComponent = Audio->SpawnManagedSoundAttached(ActiveSettings.Audio.TiredLoop,
				                                                      GetRootComponent(),
				                                                      ActiveSettings.Audio.Attenuation, 1.0f, 1.0f,
				                                                      TiredLoopFadeTime);
	}
	else if (Result == EBoarStaminaUpdate::Recovered)
	{
		StopBoarLoopingSounds();
		PlayBoarSound(ActiveSettings.Audio.StaminaRecovered);
	}

	ApplyMovementSpeed();
}

void ABoarBase::PlayBoarSound(USoundBase* Sound, float VolumeMultiplier, bool bAs2D)
{
	if (!Sound || IsCaptured() || !GetGameInstance())
		return;

	// Clear / GameOver / 開始前など、Stageが進行していない間はAIの中断で発生する通知を鳴らさない。
	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return;

	auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>();
	if (!Audio)
		return;

	if (bAs2D)
		Audio->PlaySoundEffect2D(this, Sound, VolumeMultiplier);
	else
		Audio->PlayWorldSoundEffect(this, Sound, GetActorLocation(), GetRootComponent(),
		                            ActiveSettings.Audio.Attenuation,
		                            VolumeMultiplier);
}

void ABoarBase::PlayAttackTelegraphSound()
{
	PlayBoarSound(ActiveSettings.Audio.AttackTelegraph, ActiveSettings.Audio.AttackTelegraphVolume,
	              ActiveSettings.Audio.bAttackTelegraphAs2D);
}

void ABoarBase::StopBoarLoopingSounds()
{
	UAudioComponent* Voice = TiredLoopComponent;
	// 停止の同期通知から再入しても、解放済みの再生を二重に止めない。
	TiredLoopComponent = nullptr;
	if (IsValid(Voice))
	{
		if (UBoarAudioManagerSubsystem* Audio = GetGameInstance()
			                                        ? GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>()
			                                        : nullptr)
			Audio->StopManagedSound(Voice, TiredLoopFadeTime);
		else
			Voice->Stop();
	}
}

void ABoarBase::SetEscaping(bool bNewEscaping)
{
	if (bIsEscaping == bNewEscaping)
		return;

	bIsEscaping = bNewEscaping;
	if (bIsEscaping)
	{
		// 到着直後の再入は「継続」なので鳴らさない。新しい逃走の開始だけを知らせる。
		if (const UWorld* World = GetWorld();
			World && EscapeMotion.GetSecondsSinceExit(World->GetTimeSeconds()) > ActiveSettings.Audio.EscapeStartMinGap)
			PlayBoarSound(ActiveSettings.Audio.EscapeStart);
		// 逃走中は向き追従の旋回速度を逃走用（直進的）にする。EscapeTurn無効の種別は変わらない。
		ApplyEscapeRotationRate();
	}
	else
	{
		// 逃走Stateを抜けた時刻を残し、到着直後の再入を「逃走開始」ではなく「継続」と判定できるようにする。
		if (const UWorld* World = GetWorld())
			EscapeMotion.MarkExit(World->GetTimeSeconds());

		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(
				FString::Printf(
					TEXT("EscapeEnded (phase=%s を中断して復元)"), *EscapePhaseName(EscapeMotion.GetState().Phase)));

		ResetEscapeMotion();
	}

	// スタミナ非対応かつ逃走倍率1.0の種別は、従来どおりMaxWalkSpeedに触れない。
	if (ActiveSettings.bUseStamina || !FMath::IsNearlyEqual(ActiveSettings.EscapeSpeedMultiplier, 1.0f))
	{
		ApplyMovementSpeed();
	}
}

// 回復中の停止・減速、逃走中の加速、通常速度の優先順で決める。
// 毎Tick呼ばれても結果が状態だけで決まるため、回復終了後は自動で通常速度へ戻る。
void ABoarBase::ApplyMovementSpeed()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr)
		return;

	if (ActiveSettings.bUseStamina && Stamina.IsRecovering())
	{
		Move->MaxWalkSpeed = ActiveSettings.bStopWhileRecoveringStamina
			                     ? 0.0f
			                     : ActiveSettings.BaseWalkSpeed * ActiveSettings.StaminaRecoverySpeedMultiplier;
		return;
	}

	// 逃走中は切り返しの減速・停止・加速の倍率を合成する（旋回していないときは1）。
	Move->MaxWalkSpeed = bIsEscaping
		                     ? ActiveSettings.BaseWalkSpeed * ActiveSettings.EscapeSpeedMultiplier *
		                     GetEscapeTurnSpeedScale()
		                     : ActiveSettings.BaseWalkSpeed;
}

void ABoarBase::StopForStaminaRecovery()
{
	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		AIController->StopMovement();
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
	}
}

// ---- 逃走開始の旋回と逃走中の大きな切り返し ----
// 判断（いつ切り返すか・旋回先）はEscape Taskが渡す方向で一度だけ決め、ここでは段階の進行と移動・向きの制御だけを持つ。
// 停止中はMaxWalkSpeedを0にしてMove Toの経路追従は続けたままにするため、障害物回避・到達不能時の再計画は既存の流れを使う。

namespace
{
	float GetYawDelta(const ABoarBase& Boar, const FVector& Direction)
	{
		return FRotator::NormalizeAxis(Direction.Rotation().Yaw - Boar.GetActorRotation().Yaw);
	}

	/** 再開を見送った理由（ログ用）。 */
	const TCHAR* ResumeRejectName(EBoarEscapeResumeResult Result)
	{
		switch (Result)
		{
		case EBoarEscapeResumeResult::Disabled: return TEXT("Disabled");
		case EBoarEscapeResumeResult::Captured: return TEXT("Captured");
		case EBoarEscapeResumeResult::DifferentThreat: return TEXT("DifferentThreat");
		case EBoarEscapeResumeResult::GapTooLong: return TEXT("GapTooLong");
		case EBoarEscapeResumeResult::AlreadyEscaped: return TEXT("AlreadyEscaped"); // 逃げ切って終えた逃走は再開しない
		default: return TEXT("Unknown");
		}
	}
}

void ABoarBase::BeginEscapeMotion(const FVector& EscapeDirection)
{
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	if (!Settings.bEnabled || GetWorld() == nullptr || EscapeDirection.IsNearlyZero())
		return;

	// 新しい逃走：前回の逃走方向・方向維持・控えた逃走は引き継がない。
	// （同じ逃走への再入はEscape TaskがContinueEscapeMotion（Sustained）／TryResumeEscape（Changed）で扱う。）
	ResetEscapeMotion();
	SetEscapeHeading(EscapeDirection);

	// 逃走の継続時間（最短時間・逃げ切り判定）はここから数える。同じ逃走への再入では数え直さない。
	EscapeMotion.BeginSession(GetWorld()->GetTimeSeconds());
	const float Delta = GetYawDelta(*this, EscapeDirection);
	if (FMath::Abs(Delta) >= Settings.StartTurnMinAngle)
	{
		EscapeMotion.BeginStartTurn(EscapeDirection.Rotation().Yaw, Delta);

		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(
				TEXT("EscapeStarted (新しい逃走) StartTurn #%d angle=%.1f rate=%.0f threatDist=%.0f"),
				EscapeMotion.GetState().StartTurnCount, Delta, Settings.StartTurnRateDegreesPerSecond,
				GetEscapeThreatDistance()));
		HoldOrientRotation();
		SetEscapeTurnPhase(EBoarEscapeTurnPhase::StartTurn);
	}
	else
	{
		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(
				TEXT("EscapeStarted (新しい逃走) 旋回なし angle=%.1f < StartTurnMinAngle threatDist=%.0f"),
				Delta, GetEscapeThreatDistance()));
		EscapeMotion.SetAcceleration(Settings.StartInitialSpeedRatio, Settings.StartAccelerationDuration);
		StartEscapeCommit(true);
		SetEscapeTurnPhase(Settings.StartAccelerationDuration > 0.0f
			                   ? EBoarEscapeTurnPhase::Accelerate
			                   : EBoarEscapeTurnPhase::None);
	}
}

void ABoarBase::UpdateEscapeThreatHold()
{
	const UWorld* World = GetWorld();
	APawn* Threat = Cast<APawn>(const_cast<AActor*>(EscapeMotion.GetThreat()));
	const bool bActive = bIsEscaping && World != nullptr && Threat != nullptr;
	const double Now = World ? World->GetTimeSeconds() : -1.0;
	const bool bThreatPerceived = Threat != nullptr && PerceivedPlayer == Threat;
	const bool bOtherPerceived = PerceivedPlayer != nullptr && !bThreatPerceived;
	const FBoarEscapeThreatHoldResult Result = EscapeMotion.UpdateThreatHold(
		Now, bActive, bThreatPerceived, bOtherPerceived, ActiveSettings.EscapeTurn);

	if (IsEscapeTurnDebugEnabled())
	{
		if (Result.bReacquired)
			LogEscapeTurn(FString::Printf(TEXT("EscapeThreatReacquired 見失い%.2fs後に再認識 → 逃走継続"), Result.LostSeconds));

		if (Result.bJustLost)
			LogEscapeTurn(FString::Printf(
				TEXT("EscapeThreatLost 逃走相手を見失った（%.0fcm）→ 逃げ切り判定開始 lose=%.1fs min=%.1fs elapsed=%.2fs"),
				FVector::Dist(GetActorLocation(), Threat->GetActorLocation()),
				ActiveSettings.EscapeTurn.EscapeLoseDuration,
				ActiveSettings.EscapeTurn.EscapeMinDuration, Result.SessionSeconds));

		if (Result.Outcome == EBoarEscapeThreatHold::Escaped)
			LogEscapeTurn(FString::Printf(TEXT("EscapeSucceeded 逃げ切り（見失って%.2fs・逃走%.2fs）→ 徘徊へ"),
			                              Result.LostSeconds, Result.SessionSeconds));
	}

	if (Result.Outcome == EBoarEscapeThreatHold::Holding)
	{
		// まだ逃げ切っていない：見えていなくても同じ相手から逃げ続ける。
		PerceivedPlayer = Threat;
		PerceivedPlayerDistance = FVector::Dist(GetActorLocation(), Threat->GetActorLocation());
	}
}

void ABoarBase::SuspendEscape()
{
	if (!bIsEscaping)
		return;
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : -1.0;
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	// 速度・回転・Montageを戻す前に、再開に必要な分だけ控える。
	const FBoarSuspendedEscape Snapshot = World ? EscapeMotion.MakeSuspended(Now, Settings) : FBoarSuspendedEscape();
	// 通常の逃走終了と同じ復元（ResetEscapeMotion）を行う。旋回の途中でもMontage・速度倍率・向き追従は残さない。
	SetEscaping(false);

	if (!Snapshot.bValid)
		return;

	EscapeMotion.SetSuspended(Snapshot);

	if (IsEscapeTurnDebugEnabled())
		LogEscapeTurn(FString::Printf(
			TEXT("EscapeSuspended (別Stateへ遷移) heading=%.0f committed=%.2fs phase=%s → %.2fs以内に同じ相手で戻れば再開"),
			Snapshot.Heading.Rotation().Yaw, Snapshot.CommitElapsed, *EscapePhaseName(Snapshot.Phase),
			ActiveSettings.EscapeTurn.ContinueEscapeGraceDuration));
}

bool ABoarBase::TryResumeEscape(const AActor* Threat)
{
	// 戻れるかの判断と、維持方向・旋回方向・方向維持の再開はFBoarEscapeMotionが行う。ここは停止・段階の切り替え・ログだけ。
	const UWorld* World = GetWorld();
	const FBoarEscapeResumeDecision Decision = EscapeMotion.BeginResume(
		World ? World->GetTimeSeconds() : -1.0, Threat, IsCaptured(), GetActorRotation().Yaw, GetActorLocation(),
		ActiveSettings.EscapeTurn);

	switch (Decision.Result)
	{
	case EBoarEscapeResumeResult::Unavailable:
		return false;
	case EBoarEscapeResumeResult::ContinueTurn:
		HoldOrientRotation();
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
			Move->StopMovementImmediately();

		SetEscapeTurnPhase(Decision.ResumePhase);

		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(
				TEXT(
					"EscapeResumed gap=%.2fs | EscapeDirectionPreserved heading=%.0f | 旋回の途中から再開 phase=%s remainingYaw=%.1f"),
				Decision.Gap, EscapeMotion.GetHeading().Rotation().Yaw, *EscapePhaseName(Decision.ResumePhase),
				Decision.RemainingYaw));
		return true;
	case EBoarEscapeResumeResult::RestartCommit:
		StartEscapeCommit(true);
		break;
	case EBoarEscapeResumeResult::ResumedCommit:
		break;
	default:
		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(TEXT("EscapeResumeRejected [%s] gap=%.2fs → 新しい逃走として開始"),
				ResumeRejectName(Decision.Result), Decision.Gap));
		return false;
	}

	if (IsEscapeTurnDebugEnabled())
		LogEscapeTurn(FString::Printf(
			TEXT("EscapeResumed gap=%.2fs | EscapeDirectionPreserved heading=%.0f | DirectionCommitRemaining=%.2fs"),
			Decision.Gap, EscapeMotion.GetHeading().Rotation().Yaw, GetEscapeCommitRemaining()));
	return true;
}

void ABoarBase::SetEscapeHeading(const FVector& Direction)
{
	EscapeMotion.SetHeading(Direction);
}

void ABoarBase::CommitEscapeHeading(const FVector& Direction, const TCHAR* DebugReason)
{
	SetEscapeHeading(Direction);
	StartEscapeCommit(false);

	if (IsEscapeTurnDebugEnabled())
		LogEscapeTurn(FString::Printf(
			TEXT("DirectionCommit start (%s) heading=%.0f duration=%.2fs threatDist=%.0f maxSpeed=%.0f"),
			DebugReason, EscapeMotion.GetState().Heading.Rotation().Yaw,
			ActiveSettings.EscapeTurn.DirectionCommitDuration,
			GetEscapeThreatDistance(), GetEscapeEffectiveMaxSpeed()));
}

float ABoarBase::GetEscapeCommitRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? EscapeMotion.GetCommitRemaining(World->GetTimeSeconds(), ActiveSettings.EscapeTurn) : -1.0f;
}

bool ABoarBase::IsEscapeCommitExpired() const
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : -1.0f;
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	return EscapeMotion.IsCommitExpired(Now, Settings);
}

float ABoarBase::GetEscapeEffectiveMaxSpeed() const
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	return Move ? Move->MaxWalkSpeed : 0.0f;
}

void ABoarBase::ApplyEscapeRotationRate()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr)
		return;

	const float RunRate = ActiveSettings.EscapeTurn.RunTurnRateDegreesPerSecond;
	Move->RotationRate.Yaw = (bIsEscaping && ActiveSettings.EscapeTurn.bEnabled && RunRate > 0.0f)
		                         ? RunRate
		                         : ActiveSettings.TurnRateDegreesPerSecond;
}

float ABoarBase::GetEscapeCommitElapsed() const
{
	const UWorld* World = GetWorld();
	return World ? EscapeMotion.GetCommitElapsed(World->GetTimeSeconds()) : -1.0f;
}

float ABoarBase::GetEscapeCommitDistance() const
{
	const FVector Location = GetActorLocation();
	return EscapeMotion.GetCommitDistance(Location);
}

float ABoarBase::GetEscapeReferenceYawDelta(const FVector& Direction) const
{
	return EscapeMotion.GetReferenceYawDelta(
		Direction,
		GetActorRotation().Yaw);
}

namespace
{
	/** 切り返し理由ごとの角度しきい値です。障害物だけは「止まらず曲がれる小さな回避」と区別するため別の値を使います。 */
	float GetPivotAngleThreshold(const FBoarEscapeTurnSettings& Settings, EBoarEscapePivotReason Reason)
	{
		return Reason == EBoarEscapePivotReason::NaturalObstacle
			       ? Settings.ObstaclePivotAngleThreshold
			       : Settings.PivotAngleThreshold;
	}
}

bool ABoarBase::NeedsEscapePivot(const FVector& EscapeDirection, EBoarEscapePivotReason Reason) const
{
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	return Settings.bEnabled && !EscapeDirection.IsNearlyZero()
		&& FMath::Abs(GetEscapeReferenceYawDelta(EscapeDirection)) >= GetPivotAngleThreshold(Settings, Reason);
}

float ABoarBase::GetEscapeThreatDistance() const
{
	const AActor* Threat = EscapeMotion.GetThreat();
	return Threat ? FVector::Dist2D(GetActorLocation(), Threat->GetActorLocation()) : -1.0f;
}

bool ABoarBase::IsEscapePivotCoolingDown() const
{
	const UWorld* World = GetWorld();
	return World && EscapeMotion.IsPivotCoolingDown(World->GetTimeSeconds(), ActiveSettings.EscapeTurn);
}

const TCHAR* ABoarBase::GetEscapePivotRejectReason(const FVector& EscapeDirection, EBoarEscapePivotReason Reason) const
{
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	const UWorld* World = GetWorld();

	if (!Settings.bEnabled)
		return TEXT("Disabled");
	if (World == nullptr || EscapeDirection.IsNearlyZero())
		return TEXT("NoDirection");
	if (FMath::Abs(GetEscapeReferenceYawDelta(EscapeDirection)) < GetPivotAngleThreshold(Settings, Reason))
		return TEXT("AngleTooSmall");
	if (EscapeMotion.IsTurnInProgress())
		return TEXT("TurnInProgress");
	// 抑制の基準は「前回の切り返しを終えて走り出した時刻」。開始時刻基準だと切り返し自体（約2秒）で抑制が切れてしまうため。
	// 再評価（Reevaluate）は切り返し後にDirectionCommitDuration走ってから行うので、抑制は障害物・再入だけに掛ける。
	if (Reason != EBoarEscapePivotReason::Reevaluate && IsEscapePivotCoolingDown())
		return TEXT("CooldownActive");

	return nullptr;
}

float ABoarBase::GetEscapeYawDelta(const FVector& Direction) const
{
	return Direction.IsNearlyZero() ? 0.0f : GetYawDelta(*this, Direction);
}

bool ABoarBase::IsEscapeTurnDebugEnabled()
{
	return GBoarEscapeTurnDebug != 0;
}

void ABoarBase::LogEscapeTurn(const FString& Message) const
{
	const UWorld* World = GetWorld();
	const FString Line = FString::Printf(TEXT("[EscapeTurn] %s t=%.2f phase=%s escaping=%d starts=%d pivots=%d | %s"),
	                                     *GetName(), World ? World->GetTimeSeconds() : 0.0,
	                                     *EscapePhaseName(EscapeMotion.GetState().Phase), bIsEscaping ? 1 : 0,
	                                     EscapeMotion.GetState().StartTurnCount, EscapeMotion.GetState().PivotCount,
	                                     *Message);
	UE_LOG(LogREBoarGetch, Log, TEXT("%s"), *Line);

	if (GBoarEscapeTurnDebug >= 2 && GEngine)
	{
		constexpr float OnScreenSeconds = 4.0f;
		GEngine->AddOnScreenDebugMessage(-1, OnScreenSeconds, FColor::Cyan, Line);
	}
}

bool ABoarBase::ContinueEscapeMotion()
{
	if (!ActiveSettings.EscapeTurn.bEnabled)
		return false;

	if (EscapeMotion.GetPhase() == EBoarEscapeTurnPhase::StartTurn)
	{
		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(TEXT("EscapeContinue (Sustained): 逃走開始の旋回を継続"));

		return true;
	}

	if (IsEscapePivoting())
	{
		// 切り返しの途中で逃走先に到着した。旋回先は固定したまま続け、減速中なら到着で止まったので踏ん張りへ進める。
		if (EscapeMotion.GetPhase() == EBoarEscapeTurnPhase::Decelerate)
		{
			SetEscapeTurnPhase(EBoarEscapeTurnPhase::Brace);

			if (UCharacterMovementComponent* Move = GetCharacterMovement())
				Move->StopMovementImmediately();
		}

		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(TEXT("EscapeContinue (Sustained): 切り返しを継続（逃走開始旋回はやり直さない）"));

		return true;
	}

	return false;
}

bool ABoarBase::TryStartEscapePivot(const FVector& EscapeDirection, bool bSkipDecelerate,
                                    EBoarEscapePivotReason PivotReason)
{
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	const UWorld* World = GetWorld();

	if (const TCHAR* Reason = GetEscapePivotRejectReason(EscapeDirection, PivotReason))
	{
		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(
				TEXT("EscapeTurnRejected [%s]: %s angle(vs %s)=%.1f threshold=%.1f sinceLastPivotEnd=%.2fs"),
				PivotReasonName(PivotReason), Reason,
				EscapeMotion.GetState().bHasHeading ? TEXT("heading") : TEXT("forward"),
				GetEscapeReferenceYawDelta(EscapeDirection), GetPivotAngleThreshold(Settings, PivotReason),
				World ? World->GetTimeSeconds() - EscapeMotion.GetState().LastPivotEndTime : 0.0));
		return false;
	}

	const double Now = World->GetTimeSeconds();

	// 旋回先と回転方向はここで固定し、旋回中にプレイヤーが動いても引き直さない（旋回速度は踏ん張りの開始時に決める）。
	const float Delta = GetYawDelta(*this, EscapeDirection);
	EscapeMotion.BeginPivot(Now, EscapeDirection.Rotation().Yaw, Delta, PivotReason, GetEscapeThreatDistance());

	if (IsEscapeTurnDebugEnabled())
	{
		const AActor* Threat = EscapeMotion.GetThreat();
		LogEscapeTurn(FString::Printf(
			TEXT(
				"PivotTiming start reason=%s threatDist=%.0f threatSpeed=%.0f boarSpeed=%.0f expectedHold=%.2fs（踏ん張り＋停止の間に旋回）"),
			PivotReasonName(PivotReason), EscapeMotion.GetState().PivotStartThreatDistance,
			Threat ? Threat->GetVelocity().Size2D() : -1.0f,
			GetVelocity().Size2D(), Settings.PivotStopDuration));
		LogEscapeTurn(FString::Printf(
			TEXT("EscapeTurnStarted #%d reason=%s angle(vs heading)=%.1f turn(vs forward)=%.1f dir=%s from=%s"),
			EscapeMotion.GetState().PivotCount, PivotReasonName(PivotReason),
			GetEscapeReferenceYawDelta(EscapeDirection), Delta,
			EscapeMotion.GetState().TurnSign > 0.0f ? TEXT("R") : TEXT("L"),
			bSkipDecelerate ? TEXT("Brace(到着後)") : TEXT("Decelerate(走行中)")));
	}

	PlayBoarSound(ActiveSettings.Audio.PivotStart);

	// 切り返し後に維持する逃走方向は旋回先と同じにする（方向維持はBeginPivotで止め、旋回を終えて走り出してから始め直す）。
	// 上のログが変える前の維持方向との角度を出すため、維持方向はログの後で変える。
	SetEscapeHeading(EscapeDirection);
	HoldOrientRotation();
	SetEscapeTurnPhase(bSkipDecelerate ? EBoarEscapeTurnPhase::Brace : EBoarEscapeTurnPhase::Decelerate);

	if (bSkipDecelerate)
	{
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
			Move->StopMovementImmediately();
	}

	return true;
}

bool ABoarBase::IsEscapeMovementHeld() const
{
	return EscapeMotion.IsMovementHeld();
}

bool ABoarBase::IsEscapePivoting() const
{
	return EscapeMotion.IsPivoting();
}

float ABoarBase::GetEscapeTurnDirection() const
{
	return EscapeMotion.GetTurnDirection();
}

float ABoarBase::GetEscapeTurnRateDegreesPerSecond() const
{
	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	return EscapeMotion.GetTurnRate(Settings);
}

void ABoarBase::ResetEscapeMotion()
{
	RestoreOrientRotation();
	const bool bWasActive = EscapeMotion.Reset();
	// 逃走中の旋回速度を使っていた場合は通常歩行の値へ戻す（逃走中なら逃走用のまま）。
	ApplyEscapeRotationRate();
	// 速度倍率を掛けていた場合だけ戻す。突進など他の処理が設定した速度には触れない。
	if (bWasActive)
	{
		ApplyMovementSpeed();
		OnEscapeTurnPhaseChanged(EscapeMotion.GetPhase(), 0.0f);
	}

	UpdateTickEnabled();
}

void ABoarBase::TickEscapeTurn(float DeltaSeconds)
{
	if (EscapeMotion.GetPhase() == EBoarEscapeTurnPhase::None)
		return;

	const FBoarEscapeTurnSettings& Settings = ActiveSettings.EscapeTurn;
	EscapeMotion.AdvancePhase(DeltaSeconds);

	// デバッグ：切り返し〜再加速中のプレイヤー最接近距離（アミが届く距離まで来られたか）。切り返し中でなければ無視される。
	EscapeMotion.TrackPivotThreatDistance(GetEscapeThreatDistance());

	auto BeginAcceleration = [this](float StartRatio, float Duration)
	{
		RestoreOrientRotation();
		EscapeMotion.SetAcceleration(StartRatio, Duration);
		StartEscapeCommit(true);
		SetEscapeTurnPhase(Duration > 0.0f ? EBoarEscapeTurnPhase::Accelerate : EBoarEscapeTurnPhase::None);
	};

	// 向きを変える段階なら先に回し、段階の切り替えはFBoarEscapeMotionが経過秒数と到達から決める。
	bool bTurnReached = false;
	if (const TOptional<float> Rate = EscapeMotion.GetPhaseRotationRate(Settings))
		bTurnReached = StepEscapeRotation(*Rate, DeltaSeconds);

	switch (EscapeMotion.EvaluateTurnStep(bTurnReached, Settings))
	{
	case EBoarEscapeTurnStep::StartTurnFinished:
		if (IsEscapeTurnDebugEnabled())
			LogEscapeTurn(FString::Printf(TEXT("EscapeStartTurnCompleted %.2fs"), EscapeMotion.GetState().PhaseElapsed));

		BeginAcceleration(Settings.StartInitialSpeedRatio, Settings.StartAccelerationDuration);
		break;
	case EBoarEscapeTurnStep::EnterBrace:
		SetEscapeTurnPhase(EBoarEscapeTurnPhase::Brace);

		// 減速の残りの慣性で滑らないよう、踏ん張りの開始で止め切る。
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
			Move->StopMovementImmediately();
		break;
	case EBoarEscapeTurnStep::EnterHold:
		SetEscapeTurnPhase(EBoarEscapeTurnPhase::Hold);
		break;
	case EBoarEscapeTurnStep::PivotTurnFinished:
		{
			// 時間内に回り切れなかった分（フレーム誤差）は、走り出す前に合わせ切る。
			const float RemainingYaw = EscapeMotion.GetRemainingTurnYaw(GetActorRotation().Yaw);

			if (!bTurnReached)
				SetActorRotation(FRotator(0.0f, EscapeMotion.GetTurnTargetYaw(), 0.0f));

			if (IsEscapeTurnDebugEnabled())
				LogEscapeTurn(FString::Printf(TEXT("EscapeTurnCompleted (踏ん張り＋停止で旋回) rate=%.0f remainingYaw=%.1f"),
				                              EscapeMotion.GetState().PivotTurnRate, bTurnReached ? 0.0f : RemainingYaw));
			if (IsEscapeTurnDebugEnabled() && EscapeMotion.GetState().PivotStartTime >= 0.0)
			{
				const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
				LogEscapeTurn(FString::Printf(
					TEXT("PivotTiming turnEnd reason=%s sinceStart=%.2fs held=%.2fs threatDist start=%.0f now=%.0f min=%.0f"),
					PivotReasonName(EscapeMotion.GetState().LastPivotReason),
					Now - EscapeMotion.GetState().PivotStartTime,
					EscapeMotion.GetState().PivotHeldStartTime >= 0.0 ? Now - EscapeMotion.GetState().PivotHeldStartTime : 0.0,
					EscapeMotion.GetState().PivotStartThreatDistance, GetEscapeThreatDistance(),
					EscapeMotion.GetState().PivotMinThreatDistance));
			}

			BeginAcceleration(Settings.PivotInitialSpeedRatio, Settings.PivotAccelerationDuration);
			break;
		}
	case EBoarEscapeTurnStep::AccelerationFinished:
		if (IsEscapeTurnDebugEnabled() && EscapeMotion.GetState().PivotStartTime >= 0.0)
		{
			LogEscapeTurn(FString::Printf(
				TEXT("PivotTiming accelEnd reason=%s total=%.2fs threatDist now=%.0f min=%.0f"),
				PivotReasonName(EscapeMotion.GetState().LastPivotReason),
				GetWorld() ? GetWorld()->GetTimeSeconds() - EscapeMotion.GetState().PivotStartTime : 0.0,
				GetEscapeThreatDistance(), EscapeMotion.GetState().PivotMinThreatDistance));
		}

		EscapeMotion.EndPivotTiming();
		SetEscapeTurnPhase(EBoarEscapeTurnPhase::None);
		break;
	default:
		break;
	}

	ApplyMovementSpeed();
}

void ABoarBase::SetEscapeTurnPhase(EBoarEscapeTurnPhase NewPhase)
{
	// 切り替え前の段階と経過秒数を出すため、ログは状態を変える前に出す。
	if (EscapeMotion.GetState().Phase != NewPhase && IsEscapeTurnDebugEnabled())
		LogEscapeTurn(FString::Printf(TEXT("Phase %s -> %s (%.2fs)"), *EscapePhaseName(EscapeMotion.GetState().Phase),
		                              *EscapePhaseName(NewPhase), EscapeMotion.GetState().PhaseElapsed));

	const UWorld* World = GetWorld();
	const bool bChanged = EscapeMotion.SetPhase(NewPhase, World ? World->GetTimeSeconds() : -1.0,
	                                            GetActorRotation().Yaw, ActiveSettings.EscapeTurn);

	if (NewPhase == EBoarEscapeTurnPhase::None)
		RestoreOrientRotation();

	ApplyMovementSpeed();
	UpdateTickEnabled();

	// 旋回方向はNoneで0に戻した後の値を渡す。
	if (bChanged)
	{
		OnEscapeTurnPhaseChanged(EscapeMotion.GetPhase(), GetEscapeTurnDirection());
		LogAnimDebugEvent(TEXT("phase"));
	}
}

// 既定の見た目：既存ABPのDefaultSlotへ踏ん張り・旋回のMontageを流す。Montage未設定なら何もしない。
// Gameplay（停止・旋回・捕獲）はこの処理の成否に依存しない。
void ABoarBase::OnEscapeTurnPhaseChanged_Implementation(EBoarEscapeTurnPhase NewPhase, float TurnDirection)
{
	USkeletalMeshComponent* SkeletalMesh = GetMesh();
	UAnimInstance* AnimInstance = SkeletalMesh ? SkeletalMesh->GetAnimInstance() : nullptr;
	if (AnimInstance == nullptr)
		return;

	const UAnimMontage* OwnMontages[] = {
		EscapeBraceMontage.Get(), EscapeTurnLeftMontage.Get(), EscapeTurnRightMontage.Get(),
		EscapePivotSwingLeftMontage.Get(), EscapePivotSwingRightMontage.Get(), EscapePushOffMontage.Get()
	};
	auto IsOwnMontage = [&OwnMontages](const UAnimMontage* Montage)
	{
		return Montage != nullptr && Algo::Find(OwnMontages, Montage) != nullptr;
	};

	// 旋回ループは、ループを作ったときの旋回速度（EscapeTurnAnimationRate）と実際の旋回速度の比で再生し、立脚の蹄を地面に止める。
	auto PlayTurnLoop = [&](UAnimMontage* TurnMontage, float MinPlayRate)
	{
		if (TurnMontage == nullptr)
			return false;

		const float PlayRate = FMath::Clamp(GetEscapeTurnRateDegreesPerSecond() / EscapeTurnAnimationRate, MinPlayRate,
		                                    EscapeTurnMaxPlayRate);
		if (AnimInstance->Montage_Play(TurnMontage, PlayRate) <= 0.0f)
			return false;
		// 旋回が終わるまで同じSectionを繰り返す。
		const FName Section = TurnMontage->GetSectionName(0);
		AnimInstance->Montage_SetNextSection(Section, Section, TurnMontage);
		return true;
	};
	auto StopOwnMontages = [&](const UAnimMontage* Keep)
	{
		// 踏ん張りMontageは自動Blend Out無効のため、再生し終えると再生停止（Montage_IsPlaying=false）のまま
		// weight 1で最終フレームを保持し続ける。保持中も含めて止めるためIsActive（Blend Out中でない）で判定する。
		for (const UAnimMontage* Montage : OwnMontages)
		{
			if (Montage != nullptr && Montage != Keep && AnimInstance->Montage_IsActive(Montage))
				AnimInstance->Montage_Stop(EscapeTurnBlendOutTime, Montage);
		}
	};

	switch (NewPhase)
	{
	case EBoarEscapeTurnPhase::Decelerate:
		// 急ブレーキ〜踏ん張りを1本で再生し、最終フレームで保持する（Montage側で自動Blend Outを無効にしている）。
		// 前脚の接地フレームのAnimNotifyが土煙を出す（Gameplayの切り返し判断とは結合しない）。
		if (EscapeBraceMontage)
			AnimInstance->Montage_Play(EscapeBraceMontage);

		break;
	case EBoarEscapeTurnPhase::Brace:
		// 減速を飛ばして踏ん張りから始めた場合は、踏ん張りの位置から再生する。
		// 最終フレームで保持中（再生は終わっているがweightは残る）のMontageも「再生中」として扱い、二重に再生し直さない。
		if (EscapeBraceMontage && !AnimInstance->Montage_IsActive(EscapeBraceMontage))
			AnimInstance->Montage_Play(EscapeBraceMontage, 1.0f, EMontagePlayReturnType::MontageLength,
			                           FMath::Min(ActiveSettings.EscapeTurn.DecelerateDuration,
			                                      EscapeBraceMontage->GetPlayLength()));
		break;
	case EBoarEscapeTurnPhase::Hold:
		// 止まったまま旋回する間は、頭→肩→腰の順に旋回先へ向きながら脚を踏み替えるループへ移る。
		// 未設定なら従来どおり踏ん張りの最終ポーズのまま回る。
		PlayTurnLoop(TurnDirection < 0.0f ? EscapePivotSwingLeftMontage.Get() : EscapePivotSwingRightMontage.Get(),
		             /*MinPlayRate=*/0.3f);
		break;
	case EBoarEscapeTurnPhase::StartTurn:
		// 発見リアクション等の別Montageが再生中なら上書きしない（旋回自体はGameplay側で進む）。
		if (UAnimMontage* Current = AnimInstance->GetCurrentActiveMontage(); Current != nullptr && !
			IsOwnMontage(Current))
			break;

		PlayTurnLoop(TurnDirection < 0.0f ? EscapeTurnLeftMontage.Get() : EscapeTurnRightMontage.Get(),
		             MinEscapeTurnLoopPlayRate);
		break;
	case EBoarEscapeTurnPhase::Accelerate:
		// 切り返しの旋回を終えて走り出すときは、後脚で地面を蹴るMontageを1回再生してからLocomotionへ戻る（自動Blend Out）。
		// Montage_Playが同じSlotの旋回ループを再生中のBlend時間で置き換える。逃走開始の旋回の後は加速の始まり方が違うので使わない。
		if (EscapeMotion.GetPreviousPhase() == EBoarEscapeTurnPhase::Hold && EscapePushOffMontage != nullptr
			&& AnimInstance->Montage_Play(EscapePushOffMontage) > 0.0f)
		{
			StopOwnMontages(EscapePushOffMontage);
			break;
		}

		StopOwnMontages(nullptr);
		break;
	default:
		// 通常走行へ戻った・中断（捕獲・逃走終了）では、自分が再生したMontageだけを止めて既存のLocomotionへ戻す。
		StopOwnMontages(nullptr);
		break;
	}
}

bool ABoarBase::StepEscapeRotation(float RateDegreesPerSecond, float DeltaSeconds)
{
	// 角度の計算はFBoarEscapeMotion（決めた回転方向に沿って進め、残り0.5度未満で旋回先にそろえる）。ここは向きの適用だけ。
	FRotator Rotation = GetActorRotation();
	const FBoarEscapeRotationStep Step = EscapeMotion.StepRotation(Rotation.Yaw, RateDegreesPerSecond, DeltaSeconds);
	Rotation.Yaw = Step.Yaw;
	SetActorRotation(Rotation);
	return Step.bReached;
}

void ABoarBase::HoldOrientRotation()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bOrientRotationHeld || Move == nullptr)
		return;

	bSavedOrientRotationToMovement = Move->bOrientRotationToMovement;
	Move->bOrientRotationToMovement = false;
	bOrientRotationHeld = true;
}

void ABoarBase::RestoreOrientRotation()
{
	if (!bOrientRotationHeld)
		return;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement = bSavedOrientRotationToMovement;
	}

	bOrientRotationHeld = false;
}

void ABoarBase::StartEscapeCommit(bool bFromTurnEnd)
{
	if (const UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		const FVector Location = GetActorLocation();
		EscapeMotion.StartCommit(Now, Location, bFromTurnEnd);

		if (bFromTurnEnd && IsEscapeTurnDebugEnabled())
		{
			LogEscapeTurn(FString::Printf(
				TEXT("DirectionCommit start (TurnEnd) heading=%.0f duration=%.2fs threatDist=%.0f"),
				EscapeMotion.GetState().bHasHeading
					? EscapeMotion.GetState().Heading.Rotation().Yaw
					: GetActorRotation().Yaw,
				ActiveSettings.EscapeTurn.DirectionCommitDuration, GetEscapeThreatDistance()));
		}
	}
}

float ABoarBase::GetEscapeTurnSpeedScale() const
{
	return EscapeMotion.GetSpeedScale(ActiveSettings.EscapeTurn);
}

void ABoarBase::UpdateTickEnabled()
{
	SetActorTickEnabled(
		!IsCaptured() && (ActiveSettings.bUseStamina || EscapeMotion.GetPhase() != EBoarEscapeTurnPhase::None));
}
