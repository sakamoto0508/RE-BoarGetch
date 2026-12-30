#include "Cage/Cage.h"
#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Cage/CageVisualComponent.h"
#include "Boar/BoarBase.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "TimerManager.h"
#include "Capture/CaptureComponent.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Boar/StateTree/BoarPatrolLocation.h"

namespace
{
	/** 復旧時に檻の外へ移すBoarと壁の間に空ける距離（cm）。 */
	constexpr double RespawnClearanceCm = 50.0;
}

ACage::ACage()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	Presentation = CreateDefaultSubobject<UCageVisualComponent>(TEXT("CagePresentation"));
	Presentation->SetupAttachment(SceneRoot);

	CapturedBoarArea = CreateDefaultSubobject<UBoxComponent>(TEXT("CapturedBoarArea"));
	CapturedBoarArea->SetupAttachment(SceneRoot);
	// 既定の収容範囲（cm）。中心を床から100cm上げ、幅400×奥行400×高さ200の箱にする。檻ごとの大きさはBP／配置側で調整する。
	CapturedBoarArea->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
	CapturedBoarArea->SetBoxExtent(FVector(200.0f, 200.0f, 100.0f));
	CapturedBoarArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CapturedBoarArea->SetGenerateOverlapEvents(false);
}

void ACage::BeginPlay()
{
	Super::BeginPlay();

	// ステージ配置の檻はBeginPlay前にGameModeが初期化済み。単体で置かれた檻も、
	// 起動段階を知らずに同じ初期化（何度呼んでも安全）を通す。
	InitializeForStage();
}

void ACage::InitializeForStage()
{
	if (bStageInitialized)
		return;

	bStageInitialized = true;
	MaxHp = FMath::Max(MaxHp, 1.0f);
	CurrentHp = MaxHp;
	bIsDestroyed = false;
	OnHealthChanged.Broadcast(CurrentHp, MaxHp);
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] 檻の準備完了: %s"), *GetName());
}

void ACage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Level遷移やActor破棄後に再出現処理が発火しないよう、予約を解除する。
	GetWorldTimerManager().ClearTimer(RespawnTimerHandle);

	Super::EndPlay(EndPlayReason);
}

void ACage::CollectBoar(ABoarBase* Boar)
{
	if (Boar == nullptr)
		return;
	if (!CanAdvance())
		return;
	if (bIsDestroyed)
	{
		Boar->SetActorLocation(GetCapturedBoarLocation(0, Boar), false, nullptr, ETeleportType::TeleportPhysics);
		Boar->ReleaseBoar();
		NotifyHousedCountChanged();
		return;
	}

	if (!Boar->IsCaptured() || CapturedBoars.Contains(Boar))
		return;

	// 破棄済みの参照を除外し、新しい個体が空いた収容枠を利用できるようにする。
	CapturedBoars.RemoveAll([](const TObjectPtr<ABoarBase>& CapturedBoar)
	{
		return !IsValid(CapturedBoar);
	});

	const int32 SlotIndex = CapturedBoars.AddUnique(Boar);
	Boar->OnDestroyed.AddUniqueDynamic(this, &ACage::HandleHousedBoarDestroyed);

	// 捕獲地点から檻までの座標差が物理速度に反映されないよう、TeleportPhysicsで配置する。
	Boar->SetActorLocation(
		GetCapturedBoarLocation(SlotIndex, Boar),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
	UE_LOG(LogREBoarGetch, Log, TEXT("[Cage] Collected %s Total=%d"), *GetNameSafe(Boar), CapturedBoars.Num());
	NotifyHousedCountChanged();
}

FVector ACage::GetCapturedBoarLocation(int32 SlotIndex, const ABoarBase* Boar) const
{
	if (CapturedBoarArea == nullptr)
		return GetActorLocation();

	const int32 BoarsPerRow = FMath::Max(1, CapturedBoarsPerRow);
	FVector2D SlotOffset = CapturedBoarCenterOffset;

	// 1頭目は中央へ置き、2頭目以降は中央の前後へ交互に列を増やす。
	if (SlotIndex > 0)
	{
		const int32 GridIndex = SlotIndex - 1;
		const int32 Row = GridIndex / BoarsPerRow + 1;
		const int32 Column = GridIndex % BoarsPerRow;
		const float CenteredColumn = static_cast<float>(Column) - static_cast<float>(BoarsPerRow - 1) * 0.5f;
		const int32 SignedRow = (Row % 2 == 1) ? (Row + 1) / 2 : -(Row / 2);

		SlotOffset.X += CenteredColumn * CapturedBoarSpacing;
		SlotOffset.Y += static_cast<float>(SignedRow) * CapturedBoarSpacing;
	}

	const FVector AreaExtent = CapturedBoarArea->GetScaledBoxExtent();
	const float CapsuleHalfHeight = Boar && Boar->GetCapsuleComponent()
			? Boar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
			: 0.0f;

	return CapturedBoarArea->GetComponentLocation()
		+ CapturedBoarArea->GetForwardVector() * SlotOffset.X
		+ CapturedBoarArea->GetRightVector() * SlotOffset.Y
		+ CapturedBoarArea->GetUpVector()
		* (-AreaExtent.Z + CapsuleHalfHeight + CapturedBoarFloorOffset);
}

void ACage::ApplyDamage(float Damage)
{
	ApplyDamageInternal(Damage, nullptr, FVector::ZeroVector);
}

void ACage::ApplyAttackDamage(float Damage, const FVector& HitLocation, const FVector& HitDirection)
{
	ApplyDamageInternal(Damage, &HitLocation, HitDirection);
}

bool ACage::ApplyDamageInternal(float Damage, const FVector* HitLocation, const FVector& HitDirection)
{
	if (!CanAdvance() || bIsDestroyed || Damage <= 0.0f)
		return false;

	SecondsSinceDamage = 0.0f;

	const float PreviousRatio = CurrentHp / FMath::Max(MaxHp, 1.0f);
	CurrentHp = FMath::Clamp(CurrentHp - Damage, 0.0f, MaxHp);
	OnHealthChanged.Broadcast(CurrentHp, MaxHp);
	UE_LOG(LogREBoarGetch, Log, TEXT("[Cage] %s Damage %.0f -> HP %.0f/%.0f"), *GetName(), Damage, CurrentHp, MaxHp);

	// 命中音は攻撃が通った時だけ。危険域の警告はしきい値をまたいだ時と、再警告間隔ごとに限る。
	PlayCageSound(HitSound, false);
	const float Ratio = CurrentHp / FMath::Max(MaxHp, 1.0f);
	if (CurrentHp > 0.0f && Ratio <= WarningHpRatio && GetWorld())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (PreviousRatio > WarningHpRatio || (WarningRepeatInterval > 0.0f && Now - LastWarningSoundTime >= WarningRepeatInterval))
		{
			LastWarningSoundTime = Now;
			PlayCageSound(LowHpWarningSound, true);
		}
	}

	// 攻撃が通った瞬間の衝撃波（演出のみ）。破壊になる一撃は電気ショートの破壊演出に任せ、重ねない。
	if (CurrentHp > 0.0f && Presentation)
		Presentation->PlayHitVFX(HitLocation ? *HitLocation : Presentation->GetCageCenter(), HitDirection);

	if (CurrentHp <= 0.0f)
	{
		DestroyCage();
	}

	return true;
}

void ACage::DestroyCage()
{
	if (!CanAdvance() || bIsDestroyed)
		return;

	bIsDestroyed = true;

	OnCageDestroyed.Broadcast();
	PlayCageSound(DestroyedSound, true);

	// 同じActorで再出現するため、破壊中は衝突・Tickだけを停止する。
	// Actorは隠さない。破壊中の見た目（台座だけ残る機能停止・再構築）はOnCageDestroyedを受けたPresentationが描く。
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);

	// 解放時の通知から再集計されても収容数が残らないよう、反復前に元の配列を空にする。
	const TArray<TObjectPtr<ABoarBase>> ReleasedBoars = CapturedBoars;
	CapturedBoars.Empty();

	if (ReleasedBoars.Num() > 0)
		PlayCageSound(BoarReleasedSound, false);

	for (ABoarBase* Boar : ReleasedBoars)
	{
		if (IsValid(Boar))
		{
			Boar->OnDestroyed.RemoveDynamic(this, &ACage::HandleHousedBoarDestroyed);
			Boar->ReleaseBoar();
		}
	}

	NotifyHousedCountChanged();

	// 待機を0秒にできるよう、正の待機時間だけをゲーム時間のタイマーに渡す。
	if (RespawnDelay <= 0.0f)
	{
		RespawnCage();
		return;
	}

	GetWorldTimerManager().SetTimer(RespawnTimerHandle, this, &ACage::RespawnCage, RespawnDelay, false);
}

void ACage::RespawnCage()
{
	if (!CanAdvance() || !bIsDestroyed)
		return;

	CurrentHp = MaxHp;
	bIsDestroyed = false;
	LastWarningSoundTime = -1.0e9;

	OnHealthChanged.Broadcast(CurrentHp, MaxHp);
	OnRespawned.Broadcast();
	PlayCageSound(RestoredSound, true);

	MoveBoarsOutBeforeRespawn();
	SetActorEnableCollision(true);
	SetActorTickEnabled(true);

	GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
}

FBox ACage::GetBoarBlockingBounds(const ABoarBase& Boar) const
{
	FBox Bounds(ForceInit);
	const UCapsuleComponent* Capsule = Boar.GetCapsuleComponent();
	const ECollisionChannel BoarChannel = Capsule->GetCollisionObjectType();
	for (const UPrimitiveComponent* Component : TInlineComponentArray<UPrimitiveComponent*>(this))
	{
		// 破壊中はActor単位でCollisionが止まるため、Ownerの状態を見ずにComponent自身の設定で判定する。
		if (CollisionEnabledHasQuery(Component->BodyInstance.GetCollisionEnabled(false))
			&& Component->GetCollisionResponseToChannel(BoarChannel) == ECR_Block
			&& Capsule->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) == ECR_Block)
			Bounds += Component->Bounds.GetBox();
	}

	return Bounds;
}

void ACage::MoveBoarsOutBeforeRespawn()
{
	UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	for (TActorIterator<ABoarBase> It(GetWorld()); It; ++It)
	{
		ABoarBase* Boar = *It;
		if (Boar->IsCaptured())
			continue;

		const FBox Bounds = GetBoarBlockingBounds(*Boar);
		const FVector HalfExtent = Boar->GetCapsuleComponent()->GetCollisionShape().GetExtent();
		const FVector Center = Boar->GetActorLocation();
		const FVector Feet = Center - FVector(0.0, 0.0, HalfExtent.Z);
		if (!Bounds.IsValid
			|| !BoarPatrolLocation::IsWithinCageClearance(Bounds, Feet, 2.0 * HalfExtent.Z, HalfExtent.X))
			continue;

		// 4辺のすぐ外を近い順に試し、最初に置ける地点へ移す。
		const double Margin = HalfExtent.X + RespawnClearanceCm;
		TArray<FVector, TInlineAllocator<4>> Exits = {
			FVector(Bounds.Min.X - Margin, Center.Y, Center.Z), FVector(Bounds.Max.X + Margin, Center.Y, Center.Z),
			FVector(Center.X, Bounds.Min.Y - Margin, Center.Z), FVector(Center.X, Bounds.Max.Y + Margin, Center.Z)};
		Exits.Sort([&Center](const FVector& A, const FVector& B)
		{
			return FVector::DistSquared2D(A, Center) < FVector::DistSquared2D(B, Center);
		});

		bool bMoved = false;
		for (FVector Exit : Exits)
		{
			if (Navigation)
			{
				FNavLocation Projected;
				const FVector Search(RespawnClearanceCm, RespawnClearanceCm, 2.0 * HalfExtent.Z);
				if (!Navigation->ProjectPointToNavigation(Exit, Projected, Search))
					continue;

				Exit = Projected.Location + FVector(0.0, 0.0, HalfExtent.Z);
				if (BoarPatrolLocation::IsWithinCageClearance(
					Bounds, Projected.Location, 2.0 * HalfExtent.Z, HalfExtent.X))
					continue;
			}

			if (!Boar->TeleportTo(Exit, Boar->GetActorRotation()))
				continue;

			// 檻の中から続いている移動は、壁が戻ると進めなくなるため打ち切る（解放移動中なら通常のAIへ戻る）。
			if (AAIController* Controller = Cast<AAIController>(Boar->GetController()))
				Controller->StopMovement();
			bMoved = true;
			break;
		}

		if (bMoved)
		{
			UE_LOG(LogREBoarGetch, Log, TEXT("[Cage] 復旧前に %s を檻の外へ移しました。"), *GetNameSafe(Boar));
		}
		else
		{
			UE_LOG(LogREBoarGetch, Warning, TEXT("[Cage] %s を檻の外へ移せる地点がありません。"), *GetNameSafe(Boar));
		}
	}
}

float ACage::GetRespawnRemainingSeconds() const
{
	const UWorld* World = GetWorld();
	if (!bIsDestroyed || !World)
		return -1.0f;

	// 停止中（Pause・Stage停止）のTimerも残り時間を返すので、見た目はその位置で止まる。Timerが無ければ負の値。
	const float Remaining = World->GetTimerManager().GetTimerRemaining(RespawnTimerHandle);
	return Remaining >= 0.0f ? Remaining : -1.0f;
}

void ACage::PlayCageSound(USoundBase* Sound, bool bAs2D) const
{
	UGameInstance* Instance = GetGameInstance();
	auto* Audio = Sound && Instance ? Instance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;
	if (!Audio)
		return;

	if (bAs2D)
		Audio->PlaySoundEffect2D(const_cast<ACage*>(this), Sound);
	else
		Audio->PlayWorldSoundEffect(const_cast<ACage*>(this), Sound, GetActorLocation(), nullptr, SoundAttenuation);
}

bool ACage::CanAdvance() const
{
	return !bStageStopped && ABoarGameMode::IsStageProgressAllowed(this);
}

int32 ACage::GetCapturedBoarCount() const
{
	int32 Count = 0;

	for (const ABoarBase* Boar : CapturedBoars)
		if (IsValid(Boar) && Boar->IsCaptured())
			++Count;

	return Count;
}

bool ACage::IsBoarHoused(const ABoarBase* Boar) const
{
	return IsValid(Boar) && Boar->IsCaptured() &&
		CapturedBoars.ContainsByPredicate([Boar](const TObjectPtr<ABoarBase>& Housed) { return Housed.Get() == Boar; });
}

void ACage::AppendHousedBoarUniqueIds(TArray<FName>& Out) const
{
	for (const ABoarBase* Boar : CapturedBoars)
		if (IsValid(Boar) && Boar->IsCaptured() && !Boar->BoarUniqueId.IsNone())
			Out.AddUnique(Boar->BoarUniqueId);
}

void ACage::NotifyHousedCountChanged()
{
	// 檻は自分の収容個体だけを保持し、全檻の合計とClear判定はGameModeへ委譲する。
	if (ABoarGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABoarGameMode>() : nullptr)
		Mode->RefreshHousedBoarCount();
}

void ACage::ForgetBoar(ABoarBase* Boar)
{
	if (CapturedBoars.Remove(Boar) > 0)
	{
		if (Boar)
			Boar->OnDestroyed.RemoveDynamic(this, &ACage::HandleHousedBoarDestroyed);

		NotifyHousedCountChanged();
	}
}

void ACage::HandleHousedBoarDestroyed(AActor* Actor)
{
	ForgetBoar(Cast<ABoarBase>(Actor));
}

void ACage::SetStageStopped(bool bStopped)
{
	bStageStopped = bStopped;
	if
	(bStopped)
		GetWorldTimerManager().PauseTimer(RespawnTimerHandle);
	else
		GetWorldTimerManager().UnPauseTimer(RespawnTimerHandle);
}

void ACage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!CanAdvance() || bIsDestroyed)
		return;

	const float Previous = SecondsSinceDamage;
	SecondsSinceDamage += DeltaSeconds;
	const float RecoveryTime = FMath::Max(0.0f, SecondsSinceDamage - FMath::Max(Previous, RecoveryDelay));
	if (RecoveryPerSecond > 0.0f && RecoveryTime > 0.0f && CurrentHp < MaxHp)
	{
		CurrentHp = FMath::Min(MaxHp, CurrentHp + RecoveryPerSecond * RecoveryTime);
		OnHealthChanged.Broadcast(CurrentHp, MaxHp);
	}
}
