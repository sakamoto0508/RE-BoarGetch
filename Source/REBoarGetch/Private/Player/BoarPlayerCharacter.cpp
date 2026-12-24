#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "REBoarGetch.h"
#include "Audio/BoarAudioManagerSubsystem.h"
#include "Engine/GameInstance.h"

#include "Boar/BoarBase.h"
#include "Core/BoarGameMode.h"
#include "Core/BoarGadgetLoadoutInitializer.h"
#include "Component/HealthComponent.h"
#include "Gadget/GadgetComponent.h"
#include "Capture/CaptureComponent.h"
#include "Player/PlayerHitReactionComponent.h"
#include "Player/PlayerAirNetDropComponent.h"
#include "Player/PlayerSwordAttackComponent.h"
#include "Component/FootstepDustComponent.h"
#include "Player/PlayerFootstepAudioComponent.h"
#include "Player/PlayerJumpDustComponent.h"
#include "Player/BoarPlayerMovementComponent.h"

#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Gadget/NetGadget.h"
#include "Gadget/SwordGadget.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace BoarPlayer
{
	/** Capsuleが無いときに使う大きさ（UEの標準的なCharacterと同じ、cm）。 */
	constexpr float FallbackCapsuleRadius = 34.0f;
	constexpr float FallbackCapsuleHalfHeight = 88.0f;
}

ABoarPlayerCharacter::ABoarPlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBoarPlayerMovementComponent>(CharacterMovementComponentName))
{
	// Tickはダッシュスタミナの消費・回復と、空中アミ捕獲中の急降下制御・剣の攻撃（それぞれのComponentへ委譲）に使う。
	// Pause中はTickしない（bTickEvenWhenPaused=false）ため、回復待ち時間も進まない。
	PrimaryActorTick.bCanEverTick = true;

	//-------------------------------------------------
	// Components
	//-------------------------------------------------

	// 各機能を担当するActorComponentを生成
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	GadgetComponent = CreateDefaultSubobject<UGadgetComponent>(TEXT("GadgetComponent"));
	CaptureComponent = CreateDefaultSubobject<UCaptureComponent>(TEXT("CaptureComponent"));

	// 被弾・Stunの演出はGameplay結果のEventを受けて再生する。
	HitReactionComponent = CreateDefaultSubobject<UPlayerHitReactionComponent>(TEXT("HitReactionComponent"));

	// 空中アミ捕獲の段階進行・急降下・Animation。使用開始の可否とガジェット使用の終了はCharacterが行う。
	AirNetDropComponent = CreateDefaultSubobject<UPlayerAirNetDropComponent>(TEXT("AirNetDropComponent"));

	// 剣の連撃・向き・前進。使用開始の可否とガジェット使用の終了はCharacterが行う。
	SwordAttackComponent = CreateDefaultSubobject<UPlayerSwordAttackComponent>(TEXT("SwordAttackComponent"));

	// 走行の土煙（演出のみ）。Walk（〜250cm/s）では出さず、Run（500）で軽く、Dash（900）でやや強く。
	FootstepDustComponent = CreateDefaultSubobject<UFootstepDustComponent>(TEXT("FootstepDustComponent"));
	FootstepDustComponent->MinSpeed = 250.0f;
	FootstepDustComponent->FullStrengthSpeed = 900.0f;
	FootstepDustComponent->MinStrength = FFootstepDustStrength(/*SpawnCount=*/3, /*SizeScale=*/0.40f, /*Lifetime=*/0.30f, /*KickSpeed=*/70.0f, /*KickUp=*/30.0f, /*StreakCount=*/0);
	FootstepDustComponent->FullStrength = FFootstepDustStrength(/*SpawnCount=*/6, /*SizeScale=*/0.62f, /*Lifetime=*/0.42f, /*KickSpeed=*/150.0f, /*KickUp=*/50.0f, /*StreakCount=*/0);
	FootstepDustComponent->Spread = 0.6f;

	// 接地面（Surface Type）ごとの足音。CharacterはComponentを持つだけで、選択・Trace・再生要求は担当Componentが行う。
	FootstepAudioComponent = CreateDefaultSubobject<UPlayerFootstepAudioComponent>(TEXT("FootstepAudioComponent"));

	// ジャンプ・二段ジャンプ・着地の土煙（演出のみ）。Characterは成立を通知するだけで、量・位置・Niagaraは担当Componentが決める。
	JumpDustComponent = CreateDefaultSubobject<UPlayerJumpDustComponent>(TEXT("JumpDustComponent"));

	// TPS操作：体は移動方向へ向け、カメラだけをControllerの回転に追従させる。
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetRootComponent());
	CameraBoom->TargetArmLength = CameraArmLength;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 10.0f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	GetCharacterMovement()->RotationRate = FRotator(0.f, RotationRate, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = JumpVelocity;

	// Characterの標準ジャンプ回数設定を使って二段ジャンプに対応する。
	JumpMaxCount = FMath::Max(1, MaxJumpCountSetting);
	GetCharacterMovement()->AirControl = AirControl;
}

int32 ABoarPlayerCharacter::ResolveJumpMaxCount(int32 Setting, int32 Limit)
{
	const int32 Base = FMath::Max(1, Setting);
	return Limit > 0 ? FMath::Min(Base, Limit) : Base;
}

USoundBase* ABoarPlayerCharacter::SelectLandSound(const FBoarPlayerAudioSettings& Audio, float FallSpeed, bool bAirNetDropLanding)
{
	USoundBase* Hard = Audio.HardLand ? Audio.HardLand.Get() : Audio.Land.Get();
	if (bAirNetDropLanding)
		return Audio.AirNetSlamLand ? Audio.AirNetSlamLand.Get() : Hard;
	if (FallSpeed < Audio.MinLandSpeed)
		return nullptr;
	return FallSpeed >= Audio.HardLandSpeed ? Hard : Audio.Land.Get();
}

float ABoarPlayerCharacter::SelectLandSoundLeadTime(const FBoarPlayerAudioSettings& Audio, bool bAirNetDropLanding)
{
	return bAirNetDropLanding ? Audio.AirNetSlamLandLeadTime : Audio.LandSoundLeadTime;
}

FVector ABoarPlayerCharacter::PredictFallLocation(const FVector& Location, const FVector& Velocity, float GravityZ, float LeadTime)
{
	return Location + Velocity * LeadTime + FVector(0.0f, 0.0f, 0.5f * GravityZ * LeadTime * LeadTime);
}

float ABoarPlayerCharacter::PredictImpactFallSpeed(float VelocityZ, float GravityZ, float TimeToImpact)
{
	return -(VelocityZ + GravityZ * TimeToImpact);
}

void ABoarPlayerCharacter::SetJumpCountLimit(int32 Limit)
{
	JumpMaxCount = ResolveJumpMaxCount(MaxJumpCountSetting, Limit);
}

void ABoarPlayerCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// BP側でMaxStaminaを上書きしていても、開始時は満タンから始める。
	// OnPossessがBeginPlayより先に来てもHUDが正しい初期値を受け取れるよう、ここで確定させる。
	Stamina.Reset(MakeStaminaSettings());

	if (AirNetDropComponent)
	{
		AirNetDropComponent->OnFinished.BindUObject(this, &ABoarPlayerCharacter::HandleAirNetDropFinished);
	}
}

void ABoarPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// ストリーミング再開で同じActorに戻った場合も、EndPlayで解除した完了通知を接続する。
	if (AirNetDropComponent && !AirNetDropComponent->OnFinished.IsBound())
		AirNetDropComponent->OnFinished.BindUObject(this, &ABoarPlayerCharacter::HandleAirNetDropFinished);

	// 購読済みの表示側へ初期値を確実に届ける。
	BroadcastStaminaChanged(true);

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		// プレイヤー被弾判定はカプセル接触で受ける。
		Capsule->OnComponentBeginOverlap.AddDynamic(this, &ABoarPlayerCharacter::OnCapsuleBeginOverlap);

		// Pawn同士がBlockする設定では接触はHitとして届くため、同じ被弾処理へ渡す。
		Capsule->OnComponentHit.AddDynamic(this, &ABoarPlayerCharacter::OnCapsuleHit);
	}

	if (HealthComponent)
	{
		// HP0時の遷移はGameModeに一本化する。
		HealthComponent->OnDeath.AddDynamic(this, &ABoarPlayerCharacter::OnDeath);
	}

	// ステージではBeginPlay前にGameModeがPlayerを準備済み。GameModeの管理外のLobbyや、
	// 実行中にSpawnされたPlayerは、ここで同じ初期化を明示的なContextで行う。
	if (!bStageInitialized && ABoarGameMode::IsStageProgressAllowed(this) &&
		!InitializeForPlay(BoarGadgetLoadoutInitializer::ResolveContext(GetWorld())))
	{
		GetCharacterMovement()->DisableMovement();
		UE_LOG(LogREBoarGetch, Error, TEXT("[WorldInit] Playerの準備に失敗しました: %s"), *GetName());
	}
}

bool ABoarPlayerCharacter::InitializeForPlay(const FBoarGadgetLoadoutContext& Context)
{
	if (bStageInitialized)
		return true;
	if (!HealthComponent || !HealthComponent->InitializeHealth()
		|| !BoarGadgetLoadoutInitializer::Initialize(GadgetComponent, Context))
		return false;

	bStageInitialized = true;
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageInit] Playerの準備完了: %s"), *GetName());
	return true;
}

void ABoarPlayerCharacter::SetStageStopped(bool bStopped)
{
	if (bStopped)
	{
		// 空中アミが保持した移動設定を戻してから移動を無効にする。
		InterruptGadgetUse();
		StopDash();
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->StopMovementImmediately();
			Move->DisableMovement();
		}
	}
	else if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Walking);
	}

	SetCanBeDamaged(!bStopped);
}

void ABoarPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	TickStamina(DeltaSeconds);
	TickLandSoundPrediction();
	TickHoldUseFacing(DeltaSeconds);

	if (IsAirNetDropActive())
	{
		AirNetDropComponent->TickDrop(DeltaSeconds);
	}

	// 攻撃していない間も、着地後の受付と構え戻りのために呼ぶ。
	if (SwordAttackComponent && SwordAttackComponent->TickAttack(DeltaSeconds))
	{
		EndGadgetUse(false);
	}
}

void ABoarPlayerCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// 空中アミ捕獲中はUseGadget状態を上書きせず、着地だけを専用処理へ渡す。
	if (IsAirNetDropActive())
	{
		const UCharacterMovementComponent* Move = GetCharacterMovement();
		if (Move && Move->IsMovingOnGround())
		{
			AirNetDropComponent->HandleLanded();
		}
		else if (Move && !Move->IsFalling())
		{
			// 地上・空中以外（移動無効化など）へ移った場合は継続させない。
			EndGadgetUse(true);
		}

		return;
	}

	if (const TOptional<EPlayerActionState> NewState = FPlayerActionRules::ResolveMovementModeState(
			MakeActionStatus(), CurrentActionState, JumpCurrentCount, bHadMoveInput))
	{
		SetPlayerActionState(*NewState);
	}
}

void ABoarPlayerCharacter::Move(const FVector2D& Input)
{
	if (!Controller)
		return;

	const bool bSwordAttacking = IsSwordAttacking();
	const bool bAirSteering = (AirNetDropComponent && AirNetDropComponent->AllowsAirSteering()) ||
		(bSwordAttacking && SwordAttackComponent->AllowsMoveInput());
	const bool bCanMove = FPlayerActionRules::CanApplyMovementInput(MakeActionStatus(), bAirSteering);
	if (!bCanMove && (!bSwordAttacking || IsGameplayActionBlocked()))
		return;

	// カメラのYaw回転だけを使用し、上下のカメラ角度によって移動方向が傾かないようにする。
	const FRotator ControlRot = Controller->GetControlRotation();
	const FRotator YawRot(0.f, ControlRot.Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	if (bSwordAttacking)
	{
		// 地上の攻撃中は動かさないが、次の段の向きと、攻撃後に戻る行動状態のために入力は覚えておく。
		SwordAttackComponent->SetMoveInput(Forward * Input.Y + Right * Input.X);
		if (!bCanMove)
		{
			bHadMoveInput = !Input.IsNearlyZero();
			return;
		}
	}

	if (!FMath::IsNearlyZero(Input.Y))
	{
		AddMovementInput(Forward, Input.Y);
	}

	if (!FMath::IsNearlyZero(Input.X))
	{
		AddMovementInput(Right, Input.X);
	}

	// スタン終了時や着地時にも正しい移動状態へ戻せるよう、最後に移動入力があったかを保存しておく。
	const bool bHasMoveInput = !FMath::IsNearlyZero(Input.X) || !FMath::IsNearlyZero(Input.Y);
	bHadMoveInput = bHasMoveInput;

	// 地上にいる場合は入力内容に応じて切り替える。
	UpdateGroundActionState(bHasMoveInput);
}

void ABoarPlayerCharacter::Look(const FVector2D& Input)
{
	if (Controller == nullptr)
		return;

	// ControllerのYawを変更し、SpringArmをプレイヤーの周囲に回転させる。
	if (!FMath::IsNearlyZero(Input.X))
	{
		AddControllerYawInput(Input.X);
	}

	// ControllerのPitchを変更し、カメラを上下方向へ回転させる。
	if (!FMath::IsNearlyZero(Input.Y))
	{
		AddControllerPitchInput(Input.Y);
	}

	// 移動を止める使用（アミ）では、カメラのYawにキャラクターの向きを即座に追従させる。
	// 移動を許可するHold型（レーダー等）はここで向きを変えない。移動中は移動方向を優先し、静止中はTickで滑らかに旋回する。
	// 剣の攻撃は、段の始めに決めた向きを振り終わりまで保つ。
	if (bIsGadgetInUse && !bGadgetUseAllowsMovement && !IsSwordAttacking())
	{
		const FRotator ControlRotation = Controller->GetControlRotation();
		SetActorRotation(FRotator(0.0f, ControlRotation.Yaw, 0.0f));
	}
}

void ABoarPlayerCharacter::StartJump()
{
	const bool bCancelsGadgetUse = CanCancelGadgetUse();
	if (!CanUseMovementActions() && !bCancelsGadgetUse)
		return;
	if (!CanJump())
		return;

	// 跳べると分かってから攻撃を打ち切る。跳べない入力で攻撃だけが止まらないようにする。
	if (bCancelsGadgetUse)
		EndGadgetUse(true);

	// 地上ジャンプ前は0、二段ジャンプ前は1
	const bool bIsDoubleJump = GetCharacterMovement() &&
		GetCharacterMovement()->IsFalling() &&
		JumpCurrentCount >= 1;

	Jump();
	PlayPlayerSound(bIsDoubleJump ? PlayerAudio.DoubleJump.Get() : PlayerAudio.Jump.Get());

	SetPlayerActionState(bIsDoubleJump
			? EPlayerActionState::DoubleJump
			: EPlayerActionState::Jump);
}

void ABoarPlayerCharacter::StopJump()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move && Move->IsFalling() && Move->Velocity.Z > 0.f && !(AirNetDropComponent && AirNetDropComponent->IsMovementOverridden()))
	{
		Move->Velocity.Z *= JumpCutMultiplier;
	}
	StopJumping();
}

void ABoarPlayerCharacter::StartGadgetUse()
{
	// 剣の攻撃中の押し直しは、新しい使用ではなく次の段への入力として扱う。
	if (IsSwordAttacking())
	{
		if (!IsGameplayActionBlocked())
			SwordAttackComponent->PressAttack();
		return;
	}

	if (GadgetComponent && !IsActionLocked())
	{
		AGadgetBase* CurrentGadget = GadgetComponent->GetCurrentGadget();
		if (CurrentGadget == nullptr)
			return;

		// 空中かどうかは使用開始のこの時点で確定させ、途中で上昇→下降に変わっても地上用へ切り替えない。
		const bool bAirNetDrop = AirNetDropComponent && AirNetDropComponent->ShouldStart(CurrentGadget);

		// Notifyが捕獲窓を管理する現行仕様では、素材欠落時に別の判定を代用しない。
		// 使用開始・Cooldown・速度変更より前に拒否し、通常の空中移動をそのまま保つ。
		if (bAirNetDrop && !AirNetDropComponent->HasPresentation())
		{
			UE_LOG(LogREBoarGetch, Warning, TEXT("[AirNetDrop] 必要なアニメーションかAnimInstanceが無いため、移動とクールダウンを変えずに使用を却下しました。"));
			return;
		}

		// 空中攻撃を使い切った・Montageが無い場合も、使用開始より前に拒否して通常の移動を保つ。
		const bool bSword = SwordAttackComponent && CurrentGadget->IsA<ASwordGadget>();
		if (bSword && !SwordAttackComponent->CanStart())
			return;

		// 使用開始後にガジェットが切り替わっても判定できるよう、UseStyleをCharacter側へ保存する。
		CurrentGadgetUseStyle = CurrentGadget->GetUseStyle();

		if (!GadgetComponent->BeginUseCurrentGadget())
			return;

		// 移動可否も使用開始時点で確定する。空中アミは専用の操舵だけを許可するため対象外。
		bGadgetUseAllowsMovement = !bAirNetDrop && CurrentGadget->CanMoveWhileUsing();
		bIsGadgetInUse = true;

		// 移動を止める使用（空中アミを含む）では、移動方向への自動回転を止める。
		RefreshOrientRotationToMovement();

		// 空中アミは鉛直速度を残したまま急降下へ移るため、StopMovementImmediatelyを通さない。
		// 剣もダッシュの勢いや空中の速度を使うため通さず、攻撃ごとの速度はSwordAttackComponentが決める。
		if (UCharacterMovementComponent* Move = GetCharacterMovement();
				Move && !bAirNetDrop && !bSword && !bGadgetUseAllowsMovement)
		{
				// ガジェット使用中は移動入力を受けても動かないようにする。
				Move->StopMovementImmediately();
		}

		// 移動を止める使用だけ入力記録を消す。移動可能な使用では現在の入力を維持する。
		if (!bGadgetUseAllowsMovement)
		{
			bHadMoveInput = false;
		}

		SetPlayerActionState(EPlayerActionState::UseGadget);

		if (bAirNetDrop)
		{
			// 空中用AnimationはC++側でFullBodyスロットへ再生する（BPの地上用Montageは再生しない）。
			if (!AirNetDropComponent->Begin())
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[AirNetDrop] アニメーションを再生できないため、ガジェットの使用を終了します"));
				EndGadgetUse(true);
			}

			return;
		}

		if (bSword)
		{
			// 剣のMontageもC++側で再生する（BPの使用開始イベントはアミ用のMontageを再生するため通さない）。
			if (!SwordAttackComponent->Begin())
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Sword] 攻撃を再生できないため、ガジェットの使用を終了します"));
				EndGadgetUse(true);
			}

			return;
		}

		// 地上用MontageはBPが再生するため、呼び出し前後の再生インスタンスを比べて今回の使用分だけを記録する。
		// 既に再生中の無関係なMontageは記録せず、中断時にも止めない。
		UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		const FAnimMontageInstance* MontageBefore = AnimInstance ? AnimInstance->GetActiveMontageInstance() : nullptr;
		const int32 MontageIDBefore = MontageBefore ? MontageBefore->GetInstanceID() : INDEX_NONE;
		GadgetUseMontage = nullptr;
		GadgetUseMontageInstanceID = INDEX_NONE;

		// BPがこのイベント内で再生したMontageを、使用中のMontageとして後で特定できるよう前後のInstanceを比べる。
		OnGadgetUseStarted(CurrentGadgetUseStyle, CurrentGadget);

		const FAnimMontageInstance* MontageAfter = AnimInstance ? AnimInstance->GetActiveMontageInstance() : nullptr;
		if (bIsGadgetInUse && MontageAfter && MontageAfter->GetInstanceID() != MontageIDBefore)
		{
			GadgetUseMontage = MontageAfter->Montage;
			GadgetUseMontageInstanceID = MontageAfter->GetInstanceID();
		}

		UpdateGroundActionState(bHadMoveInput);
	}
}

void ABoarPlayerCharacter::StopGadgetUse()
{
	if (!bIsGadgetInUse)
		return;

	// OneShotは入力を離した時ではなく、Montageの完了時に終了する。
	if (CurrentGadgetUseStyle == EGadgetUseStyle::OneShot)
		return;

	// Holdなどの継続使用形式は、入力を離した時点で使用を終了する。
	EndGadgetUse(false);
}

void ABoarPlayerCharacter::FinishGadgetUseAnimation(bool bWasInterrupted)
{
	// 剣の攻撃は再生位置で終わりを決める。ここへ届くのは、持ち替える前のアミのMontageの遅れた終了通知だけ。
	if (IsSwordAttacking())
		return;

	// BPのPlayMontageはどのMontageの終了かを渡さない。今回の使用で開始したMontageがまだ再生中
	// （BlendOutも始まっていない）なら、届いたのは以前の使用の古い終了通知なので今回の使用を終えない。
	if (bIsGadgetInUse && GadgetUseMontageInstanceID != INDEX_NONE)
	{
		UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		const FAnimMontageInstance* Instance =
			AnimInstance ? AnimInstance->GetMontageInstanceForID(GadgetUseMontageInstanceID) : nullptr;
		if (Instance && Instance->IsActive())
		{
			UE_LOG(LogREBoarGetch, Verbose, TEXT("[Gadget] 古いガジェットMontageからの終了通知を無視しました"));
			return;
		}
	}

	EndGadgetUse(bWasInterrupted);
}

bool ABoarPlayerCharacter::CanOpenNetCaptureWindow(const ANetGadget* Gadget, int32 MontageInstanceID) const
{
	if (!IsValid(this) || !IsValid(Gadget) || GadgetComponent == nullptr)
		return false;
	// 中断済み（Stun・Downed・装備解除・Stage終了）の後に届いたNotifyでは開かない。
	if (!bIsGadgetInUse || IsGameplayActionBlocked())
		return false;
	// Notifyの対象と現在使用中のガジェットが同じ網であること。
	if (GadgetComponent->GetCurrentGadget() != Gadget)
		return false;
	// 地上アミは今回の使用で開始したMontageのNotifyだけを受け付ける（BlendOut中の古いインスタンスを除外）。
	// 空中アミは段階ごとにC++がMontageを差し替えるため、使用中・空中段階であることで判断する。
	if (!IsAirNetDropActive() && MontageInstanceID != INDEX_NONE &&
		GadgetUseMontageInstanceID != INDEX_NONE && MontageInstanceID != GadgetUseMontageInstanceID)
		return false;

	return true;
}

void ABoarPlayerCharacter::StopGadgetUseMontage()
{
	UAnimMontage* Montage = GadgetUseMontage;
	const int32 InstanceID = GadgetUseMontageInstanceID;

	// 停止で届くInterrupted通知が再入しても、記録が消えているため二重に停止しない。
	GadgetUseMontage = nullptr;
	GadgetUseMontageInstanceID = INDEX_NONE;

	if (Montage == nullptr || InstanceID == INDEX_NONE)
		return;

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(InstanceID) : nullptr;

	// 既にBlendOut中・終了済み、または別のMontageに置き換わっている場合は触らない。
	if (Instance == nullptr || !Instance->IsActive() || Instance->Montage != Montage)
		return;
	// Montage自身のBlendOut設定で止め、他のMontage・同じMontageの別インスタンスには影響させない。
	Instance->Stop(Montage->BlendOut);
}

void ABoarPlayerCharacter::SwitchGadgetSlot(int32 SlotIndex)
{
	// Stun・Downed・Stage停止中、およびOneShot使用中（アミ等）は切り替えない。
	if (GadgetComponent == nullptr || !CanSwitchGadgetSlot())
		return;

	// 同じSlot・範囲外・選べないSlot（試用の一時装備の空き）では装備が変わらないため、何もしない（Hold使用も継続する）。
	if (!GadgetComponent->WouldSwitchChangeGadget(SlotIndex))
		return;

	if (bIsGadgetInUse)
	{
		// CanSwitchGadgetSlotによりここへ来るのは、Hold使用中か剣の攻撃の後半だけ。ボタンを離した時と同じ通常終了経路で
		// 演出停止・使用状態解除・既存のCooldown開始を一度だけ行ってから切り替える。
		// 後続のUnequipGadget→InterruptGadgetUseは使用中フラグが下りているため重複しない。
		EndGadgetUse(false);
	}

	if (!GadgetComponent->SwitchGadgetBySlot(SlotIndex))
	{
		// 装備に失敗した場合、GadgetComponentは旧Gadgetを装備したまま残す。
		// Hold使用は終了済みで入力ロックも残らず、旧Gadgetを再度押せば通常どおり使用できる。
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] スロット %d への素早い切替に失敗したため、前のガジェットを装備したままにします"), SlotIndex);
	}
}

void ABoarPlayerCharacter::Capture()
{
	if (CaptureComponent == nullptr || IsActionLocked())
		return;

	SetPlayerActionState(EPlayerActionState::Capture);

	// 捕獲対象の検索や捕獲成立判定はCaptureComponent側へ任せる。
	CaptureComponent->Capture(this);

	// Captureが同期的に完了する仕様の場合は、捕獲終了後の地上状態へ戻す。
	UpdateGroundActionState(bHadMoveInput);
}

void ABoarPlayerCharacter::StartDash()
{
	const bool bCancelsGadgetUse = CanCancelGadgetUse();
	if (!CanUseMovementActions() && !bCancelsGadgetUse)
		return;
	// Dash入力のStarted（押した瞬間）からだけ呼ばれる。スタミナ切れで拒否した入力は、
	// 押し続けても再試行されないため、回復後も押し直しが必要になる。
	if (!CanStartDash())
		return;

	if (bCancelsGadgetUse)
		EndGadgetUse(true);

	bIsDashing = true;
	PlayPlayerSound(PlayerAudio.DashStart);
	ApplyGroundMoveSpeed();
	UpdateGroundActionState(bHadMoveInput);
}

void ABoarPlayerCharacter::StopDash()
{
	bIsDashing = false;
	ApplyGroundMoveSpeed();
	UpdateGroundActionState(bHadMoveInput);
}

//-------------------------------------------------
// ---- ダッシュとスタミナ ----
//-------------------------------------------------

void ABoarPlayerCharacter::ApplyGroundMoveSpeed()
{
	// Player側でMaxWalkSpeedを書くのはDash状態の切替だけ（Stunは入力拒否とノックバック、Stage停止はDisableMovement、空中アミはGravity/AirControl）。
	// スタミナの回復処理からは呼ばないため、他の状態が設定した移動値を回復のたびに上書きしない。
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bIsDashing ? DashSpeed : WalkSpeed;
	}
}

bool ABoarPlayerCharacter::CanStartDash() const
{
	// 自発的に止めた場合は残量があれば再使用でき、枯渇した場合だけしきい値まで禁止する。
	return Stamina.CanStartDash();
}

FPlayerStaminaSettings ABoarPlayerCharacter::MakeStaminaSettings() const
{
	FPlayerStaminaSettings Settings;
	Settings.MaxStamina = MaxStamina;
	Settings.DrainPerSecond = DashDrainPerSecond;
	Settings.RegenPerSecond = StaminaRegenPerSecond;
	Settings.RegenDelay = StaminaRegenDelay;
	Settings.RestartThresholdRatio = DashRestartThresholdRatio;
	return Settings;
}

bool ABoarPlayerCharacter::ShouldDrainDashStamina() const
{
	if (!bIsDashing || Stamina.GetCurrent() <= 0.0f || bMenuOpen)
		return false;
	// Stun・Downed・Stage停止・移動不可のガジェット使用中は消費しない。
	if (!CanUseMovementActions())
		return false;

	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || !Move->IsMovingOnGround())
		return false;

	// 移動入力の有無はCMCが入力から作るAccelerationで判断する（入力なしの慣性移動では0）。
	// IgnoreMoveInput中もAddMovementInputが無視されるため0になる。
	const FVector InputAccel2D(Move->GetCurrentAcceleration().X, Move->GetCurrentAcceleration().Y, 0.0f);

	if (InputAccel2D.IsNearlyZero())
		return false;

	// Walking中のVelocityは実際の移動量から求め直されるため、壁へ正面から押し付けている間はほぼ0になる。
	const FVector Velocity2D(GetVelocity().X, GetVelocity().Y, 0.0f);

	if (Velocity2D.SizeSquared() < FMath::Square(DashDrainMinSpeed))
		return false;

	// 入力と逆向きへ慣性で滑っているだけ（切り返し直後など）は、まだDash移動が成立していないとみなす。
	return FVector::DotProduct(Velocity2D, InputAccel2D) > 0.0f;
}

void ABoarPlayerCharacter::TickStamina(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.0f)
		return;

	// 消費・回復・枯渇の計算はFPlayerStaminaが行い、ここではDash移動が成立しているか（どう扱うか）だけを決める。
	EPlayerStaminaTickMode Mode = EPlayerStaminaTickMode::Regen;
	if (ShouldDrainDashStamina())
	{
		Mode = EPlayerStaminaTickMode::Drain;
	}
	else
	{
		const UCharacterMovementComponent* Move = GetCharacterMovement();

		// 既存仕様ではDash状態のままジャンプすると空中でもDash速度の上限が残る。
		// 空中は消費しない代わりに、Dashの勢いを保っている間は回復待ちも進めない（Dashジャンプ連打で無償回復しない）。
		const bool bCarryingDashInAir = bIsDashing && Move && Move->IsFalling() &&
			FVector(GetVelocity().X, GetVelocity().Y, 0.0f).SizeSquared() > FMath::Square(WalkSpeed);
		if (bCarryingDashInAir)
			Mode = EPlayerStaminaTickMode::Hold;
	}

	if (Stamina.Tick(DeltaSeconds, Mode, MakeStaminaSettings()) && bIsDashing)
	{
		// 再使用ロックは枯渇時に確定済み。速度は入力を離したときと同じ経路で通常移動へ戻す。
		StopDash();
	}

	BroadcastStaminaChanged();
}

void ABoarPlayerCharacter::BroadcastStaminaChanged(bool bForce)
{
	const float CurrentStamina = Stamina.GetCurrent();
	const bool bDashLocked = Stamina.IsExhausted();
	if (!bForce && CurrentStamina == LastBroadcastStamina && bDashLocked == bLastBroadcastDashLocked)
		return;

	LastBroadcastStamina = CurrentStamina;
	bLastBroadcastDashLocked = bDashLocked;
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina, bDashLocked);
}

// イノシシとの接触時に呼ばれる
void ABoarPlayerCharacter::OnCapsuleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
                                                 UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
                                                 const FHitResult& SweepResult)
{
	(void)OverlappedComponent;
	(void)OtherComp;
	(void)OtherBodyIndex;
	(void)bFromSweep;
	(void)SweepResult;
	HandleBoarContact(OtherActor);
}

void ABoarPlayerCharacter::OnCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
                                        FVector NormalImpulse, const FHitResult& Hit)
{
	(void)HitComponent;
	(void)OtherComp;
	(void)NormalImpulse;
	(void)Hit;
	HandleBoarContact(OtherActor);
}

void ABoarPlayerCharacter::HandleBoarContact(AActor* OtherActor)
{
	if (!HealthComponent || !OtherActor || OtherActor == this)
		return;

	// 捕獲後も演出・檻収容のためActorは残るが、接触ダメージの対象からは即時除外する。
	const ABoarBase* Boar = Cast<ABoarBase>(OtherActor);
	if (!IsValid(Boar) || Boar->IsCaptured())
		return;
	// 攻撃（突進）中のイノシシに当たったときだけ被弾する。逃走・徘徊中などにぶつかっただけではスタンしない。
	if (!Boar->IsPlayerAttackHitActive())
		return;
	if (!FPlayerActionRules::CanReceiveBoarContact(MakeActionStatus(), IsInvincible()))
		return;

	// 命中情報は被弾が成立する前の位置・移動状態から確定する（Gadget中断やノックバックで変わる前）。
	FBoarPlayerHitInfo HitInfo;
	HitInfo.Attacker = OtherActor;
	HitInfo.AttackerLocation = OtherActor->GetActorLocation();
	FVector Away = GetActorLocation() - HitInfo.AttackerLocation;
	Away.Z = 0.0;
	HitInfo.HitDirection = Away.IsNearlyZero() ? -GetActorForwardVector().GetSafeNormal2D() : Away.GetSafeNormal();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();

	const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : BoarPlayer::FallbackCapsuleRadius;
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : BoarPlayer::FallbackCapsuleHalfHeight;

	// 攻撃側を向いたCapsule表面の、胴（中心よりHalf Heightの15%上）の高さを命中位置とする。
	constexpr double TorsoHeightRatio = 0.15;
	HitInfo.HitLocation = GetActorLocation() - HitInfo.HitDirection * Radius + FVector(0.0, 0.0, HalfHeight * TorsoHeightRatio);
	HitInfo.bAirborne = GetCharacterMovement() && GetCharacterMovement()->IsFalling();

	HealthComponent->TakeDamage(ContactDamage);

	// HP0ではStunを開始せず、GameOver演出のダウンアニメがStun状態で上書きされないようにする。
	// カメラ・フラッシュ・SEはGameOver演出（AGameOverPresentationDirector）に任せ、
	// 最後の一撃が見えるよう衝撃波と頭上の星だけを被弾演出側で出す（bLethal）。
	if (HealthComponent->IsDead())
	{
		EnterDowned();
		HitInfo.bLethal = true;
		OnPlayerHitReceived.Broadcast(HitInfo);
		return;
	}

	// 多段ヒットを防ぎ、Stunとは独立した時間で無敵を解除する。
	StartInvincibility(FMath::Max(InvincibleDuration, KINDA_SMALL_NUMBER));

	// Gameplayの結果（ダメージ成立・Stun開始）を確定してから演出へ通知する。
	// 演出側の失敗・欠落はこの後のStun進行に影響しない。
	BeginStun(HitInfo);
	OnPlayerHitReceived.Broadcast(HitInfo);
}

void ABoarPlayerCharacter::OnDeath()
{
	EnterDowned();

	if (ABoarGameMode* GameMode = GetWorld()->GetAuthGameMode<ABoarGameMode>())
	{
		GameMode->HandlePlayerDeath(this);
	}
}

void ABoarPlayerCharacter::BeginStun()
{
	FBoarPlayerHitInfo HitInfo;
	HitInfo.HitLocation = GetActorLocation();
	HitInfo.bAirborne = GetCharacterMovement() && GetCharacterMovement()->IsFalling();
	BeginStun(HitInfo);
}

void ABoarPlayerCharacter::BeginStun(const FBoarPlayerHitInfo& HitInfo)
{
	if (bIsDowned)
		return;

	bIsStunned = true;
	SetPlayerActionState(EPlayerActionState::Stun);

	// ガジェット使用中に被弾した場合はMontageや捕獲判定を中断扱いで終了する（空中アミの重力・AirControlもここで戻る）。
	EndGadgetUse(true);
	StopDash();

	// 押しっぱなしのJump入力がスタン解除後に勝手にジャンプとして残らないようにする。
	StopJumping();

	// このフレームまでに積まれた移動入力を捨て、Stun中の加速に使わせない。
	ConsumeMovementInputVector();
	bHadMoveInput = false;

	// ノックバックの速度方向へ振り向かないよう、Stun中は向きを固定する。
	RefreshOrientRotationToMovement();

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		const FVector Push = HitInfo.HitDirection.GetSafeNormal2D();
		if (bFaceAttackerOnStun && !Push.IsNearlyZero())
		{
			// 攻撃してきた方向を向き、後方へ倒れるリアクションで攻撃方向が伝わるようにする。
			SetActorRotation(FRotator(0.0, (-Push).Rotation().Yaw, 0.0));
		}

		if (Move->IsFalling())
		{
			// 空中では静止させず、落下を続けたまま攻撃方向へ流す（着地後にしりもちへ進む）。
			Move->Velocity.X = Push.X * StunAirborneKnockbackSpeed;
			Move->Velocity.Y = Push.Y * StunAirborneKnockbackSpeed;
		}
		else
		{
			// 地上では一度止めてから攻撃方向へ短く押し出す。入力はないため、通常の地上減速で自然に止まる。
			Move->StopMovementImmediately();

			if (Move->IsMovingOnGround())
				Move->Velocity = Push * StunKnockbackSpeed;
		}
	}

	// 連続してスタン処理が呼ばれた場合に備え、以前のTimerを破棄してから新しく設定する。
	ClearStunTimers();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	bStunAwaitingLanding = Move && Move->IsFalling();

	// 開始通知は残り時間の計測（OnStunRecoveryStarted）より先に送る。
	OnStunStarted.Broadcast(HitInfo);

	if (!bIsStunned)
		return; // 通知先が同期的にダウン等で打ち切った場合

	// 落ち続けても、待機上限でスタン時間の計測へ進む。
	if (bStunAwaitingLanding && StunAirborneMaxWait > 0.0f)
	{
		GetWorldTimerManager().SetTimer(StunAirborneWaitTimerHandle, this, &ABoarPlayerCharacter::StartStunRecovery,
			StunAirborneMaxWait, false);
		return;
	}

	StartStunRecovery();
}

void ABoarPlayerCharacter::StartStunRecovery()
{
	GetWorldTimerManager().ClearTimer(StunAirborneWaitTimerHandle);
	bStunAwaitingLanding = false;

	if (!bIsStunned || bIsDowned)
		return;

	GetWorldTimerManager().ClearTimer(StunTimerHandle);
	OnStunRecoveryStarted.Broadcast(StunDuration);

	if (!bIsStunned)
		return;
	// SetTimerは0秒で何もしないため、0秒設定は即時終了として扱う。
	if (StunDuration > 0.0f)
		GetWorldTimerManager().SetTimer(StunTimerHandle, this, &ABoarPlayerCharacter::EndStun, StunDuration, false);
	else
		EndStun();
}

void ABoarPlayerCharacter::TickLandSoundPrediction()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || !Move->IsFalling())
	{
		// Landedを経ずに落下が終わった（移動無効化など）場合も、次の落下で先読みできるよう戻す。
		bLandSoundPlayedThisFall = false;
		return;
	}

	// 鳴らした後に上昇へ転じた（接地直前の二段ジャンプ等）場合は、実際の着地でもう一度鳴らせるよう戻す。
	if (Move->Velocity.Z > 0.0f)
	{
		bLandSoundPlayedThisFall = false;
		return;
	}

	const float LeadTime = SelectLandSoundLeadTime(PlayerAudio, IsAirNetDropActive());
	// Landedと同じく、スタン・ダウン中の着地は尻もちの専用音に任せる。
	if (bLandSoundPlayedThisFall || LeadTime <= 0.0f || bIsStunned || bIsDowned)
		return;

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	UWorld* World = GetWorld();
	if (!Capsule || !World)
		return;

	// 現在の落下速度と重力のままLeadTime秒進んだ位置までCapsuleを掃引し、歩ける床に当たれば接地が近いとみなす。
	const float GravityZ = Move->GetGravityZ();
	const FVector Start = GetActorLocation();
	const FVector End = PredictFallLocation(Start, Move->Velocity, GravityZ, LeadTime);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLandSoundPrediction), false, this);
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	Params.AddIgnoredActors(AttachedActors);
	FCollisionResponseParams ResponseParams;
	Capsule->InitSweepCollisionParams(Params, ResponseParams);

	FHitResult Hit;
	if (!World->SweepSingleByChannel(Hit, Start, End, GetActorQuat(), Capsule->GetCollisionObjectType(),
			Capsule->GetCollisionShape(), Params, ResponseParams) ||
		Hit.bStartPenetrating || !Move->IsWalkable(Hit))
		return;

	// 掃引は直線で近似するため、当たった割合をそのまま接地までの時間とみなす。
	const float FallSpeed = PredictImpactFallSpeed(Move->Velocity.Z, GravityZ, Hit.Time * LeadTime);
	USoundBase* Sound = SelectLandSound(PlayerAudio, FallSpeed, IsAirNetDropActive());
	if (!Sound)
		return;

	PlayPlayerSound(Sound);
	bLandSoundPlayedThisFall = true;
}

void ABoarPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	if (SwordAttackComponent)
		SwordAttackComponent->HandleLanded();

	// 先読み（TickLandSoundPrediction）で鳴らし済みなら、この着地では鳴らさない。次の落下に備えて戻す。
	const bool bLandSoundAlreadyPlayed = bLandSoundPlayedThisFall;
	bLandSoundPlayedThisFall = false;

	if (!bIsStunned && !bIsDowned)
	{
		const float FallSpeed = -GetVelocity().Z;

		// 着地音は1回の着地で通常／強着地のどちらか一方だけ。空中アミの急降下からの着地は叩き付けの音（AirNetSlamLand、未設定ならHardLand）を鳴らす。
		// 被弾の尻もち（HitReaction）は専用音に任せるため、スタン・ダウン中はここに来ない。
		// 先読みで当たらなかった着地（真横からの段差への乗り上げ等）だけ、ここで接地の瞬間に鳴らす。
		if (!bLandSoundAlreadyPlayed)
			PlayPlayerSound(SelectLandSound(PlayerAudio, FallSpeed, IsAirNetDropActive()));

		// 着地の土煙は尻もちの着地とは重ねない。空中アミの急降下からの着地は、通常の着地の代わりに叩き付けの土煙（足元・網・棒）を出す。
		// Landedは移動モードがWalkingへ切り替わる前（空中アミの段階が急降下のまま）に、接地直前の速度で呼ばれる。
		// LandedはCharacterMovementが落下→接地を確定したときだけ呼ばれるため、移動モードの切替（初期化・移動無効化）では出ない。
		if (JumpDustComponent)
		{
			if (IsAirNetDropActive())
			{
				const ANetGadget* Net = GadgetComponent ? Cast<ANetGadget>(GadgetComponent->GetCurrentGadget()) : nullptr;
				JumpDustComponent->HandleAirNetSlamLanded(Hit, Net);
			}
			else
			{
				JumpDustComponent->HandleLanded(Hit, FallSpeed);
			}
		}
	}

	if (!bIsStunned || !bStunAwaitingLanding)
		return;
	// 空中被弾の着地：横滑りしたまま座り込まないよう止めてから、しりもち→起き上がりの時間を数え始める。
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
		Move->StopMovementImmediately();

	StartStunRecovery();
}

void ABoarPlayerCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();

	// StartJumpの入力受付ではなく、CharacterMovementが跳躍を確定した後のここを演出の契機にする（拒否・回数上限では呼ばれない）。
	// JumpCurrentCountは加算済み。地上ジャンプだけが1になり、二段ジャンプ・段差から落ちた後の空中ジャンプは2以上になる。
	if (JumpDustComponent)
		JumpDustComponent->HandleJumped(JumpCurrentCount > 1);
	if (SwordAttackComponent && JumpCurrentCount > 1)
		SwordAttackComponent->HandleDoubleJumped();
}

void ABoarPlayerCharacter::PlayPlayerSound(USoundBase* Sound, float VolumeMultiplier) const
{
	if (!Sound || !GetGameInstance())
		return;

	if (auto* Audio = GetGameInstance()->GetSubsystem<UBoarAudioManagerSubsystem>())
		Audio->PlayWorldSoundEffect(const_cast<ABoarPlayerCharacter*>(this), Sound, GetActorLocation(), GetRootComponent(),
			PlayerAudio.Attenuation, VolumeMultiplier);
}

void ABoarPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Retry・Level遷移・破棄でStunが中断されても、演出側が頭上VFX等を確実に片付けられるよう終了を通知する。
	FinishStun(true);

	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(InvincibleTimerHandle);

	// 最後のStun通知後に購読を外し、Componentの終了中に接触・死亡・空中アミのコールバックが再入するのを防ぐ。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->OnComponentBeginOverlap.RemoveDynamic(this, &ABoarPlayerCharacter::OnCapsuleBeginOverlap);
		Capsule->OnComponentHit.RemoveDynamic(this, &ABoarPlayerCharacter::OnCapsuleHit);
	}
	if (HealthComponent)
		HealthComponent->OnDeath.RemoveDynamic(this, &ABoarPlayerCharacter::OnDeath);
	if (AirNetDropComponent && AirNetDropComponent->OnFinished.IsBoundToObject(this))
		AirNetDropComponent->OnFinished.Unbind();

	Super::EndPlay(EndPlayReason);
}

void ABoarPlayerCharacter::EnterDowned()
{
	if (bIsDowned)
		return;

	bIsDowned = true;

	// 既に開始していたStunのTimerで通常状態へ戻らないようにし、頭上VFX等の演出も中断扱いで終える。
	FinishStun(true);
	EndGadgetUse(true);
	StopDash();

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
		Move->StopMovementImmediately();

	SetPlayerActionState(EPlayerActionState::Down);
}

void ABoarPlayerCharacter::EndStun()
{
	FinishStun(false);
}

void ABoarPlayerCharacter::ClearStunTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StunTimerHandle);
		World->GetTimerManager().ClearTimer(StunAirborneWaitTimerHandle);
	}
}

void ABoarPlayerCharacter::FinishStun(bool bInterrupted)
{
	ClearStunTimers();
	bStunAwaitingLanding = false;
	const bool bWasStunned = bIsStunned;
	bIsStunned = false;

	if (!bWasStunned)
		return;

	// Stunが変更したのは向きの自動追従だけ。移動モード・IgnoreMoveInput等の他の所有者のロックには触れない。
	RefreshOrientRotationToMovement();

	OnStunEnded.Broadcast(bInterrupted);

	if (bInterrupted || bIsDowned || !GetWorld())
		return;
	if (!ABoarGameMode::IsStageProgressAllowed(this))
		return;

	// 起き上がった直後の再被弾を防ぐ。被弾から数えた無敵がまだ長く残っていれば、そちらを優先する。
	FTimerManager& Timers = GetWorldTimerManager();
	const float Remaining = Timers.IsTimerActive(InvincibleTimerHandle) ? Timers.GetTimerRemaining(InvincibleTimerHandle) : 0.0f;
	if (PostStunInvincibleDuration > Remaining)
		StartInvincibility(PostStunInvincibleDuration);

	ApplyGroundMoveSpeed();

	if (GetCharacterMovement() && GetCharacterMovement()->IsFalling())
		SetPlayerActionState(JumpCurrentCount >= 2 ? EPlayerActionState::DoubleJump : EPlayerActionState::Fall);
	else
		UpdateGroundActionState(bHadMoveInput);
}

void ABoarPlayerCharacter::TickHoldUseFacing(float DeltaSeconds)
{
	if (!Controller || bMenuOpen)
		return;

	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
		return;

	// 移動入力の有無はCMCの加速度で見る（入力がなければ0）。慣性で動いている間も移動方向の向きを保つ。
	const bool bHasMoveInput = !Move->GetCurrentAcceleration().IsNearlyZero();
	const bool bStationary = FVector2D(GetVelocity().X, GetVelocity().Y).Size() < HoldUseStationarySpeedThreshold;
	if (!FPlayerActionRules::ShouldTurnTowardCameraWhileHolding(MakeActionStatus(), bHasMoveInput, bStationary))
		return;

	// 身体はYawだけをカメラへ合わせる。カメラのPitch（上下）は身体の向きに使わない。
	const FRotator Current(0.0f, GetActorRotation().Yaw, 0.0f);
	const FRotator Target(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	if (Current.Equals(Target, 0.01f))
		return;

	SetActorRotation(FMath::RInterpTo(Current, Target, DeltaSeconds, HoldUseStationaryTurnInterpSpeed));
}

void ABoarPlayerCharacter::RefreshOrientRotationToMovement()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
		return;

	// 書き手を一か所にし、状態フラグから毎回決め直す。保存・復元の順序に依存しないので、連続Stunや
	// ガジェット使用中の被弾（BeginStun内のEndGadgetUse）でも、固定中の値を「本来の値」として覚え込まない。
	const bool bGadgetLocksFacing = bIsGadgetInUse && !bGadgetUseAllowsMovement;
	Move->bOrientRotationToMovement = !bIsStunned && !bGadgetLocksFacing;
}

bool ABoarPlayerCharacter::IsInvincible() const
{
	// 捕獲カメラ中は回避操作ができないので、カメラの再生状態をそのまま見る（Timerを持たず、中断時に無敵が残らない）。
	const ABoarPlayerController* PC = Cast<ABoarPlayerController>(Controller);
	return bIsInvincible || (PC && PC->IsCaptureCameraActive());
}

void ABoarPlayerCharacter::StartInvincibility(float DurationSeconds)
{
	bIsInvincible = true;
	// 同じHandleへの設定で旧Timerを置き換え、以前の終了時刻から無敵が解除されないようにする。
	GetWorldTimerManager().SetTimer(InvincibleTimerHandle, this, &ABoarPlayerCharacter::EndInvincible, DurationSeconds, false);
}

void ABoarPlayerCharacter::EndInvincible()
{
	bIsInvincible = false;
}

void ABoarPlayerCharacter::EndGadgetUse(bool bWasInterrupted)
{
	// Montage停止後にInterruptedコールバックが重複しても、一度だけ終了する。
	if (!bIsGadgetInUse)
		return;

	AGadgetBase* CurrentGadget =
		GadgetComponent ? GadgetComponent->GetCurrentGadget() : nullptr;

	// Notify OFFに到達しない中断時も、捕獲判定を必ず閉じる。
	if (ANetGadget* NetGadget = Cast<ANetGadget>(CurrentGadget))
	{
		NetGadget->EndCaptureWindow();
	}

	// 空中アミ捕獲の急降下・移動値・Montageをどの終了経路でも必ず元に戻す。
	const bool bWasAirNetDrop = IsAirNetDropActive();
	if (AirNetDropComponent)
	{
		AirNetDropComponent->End();
	}

	// 剣の攻撃の移動の上書きと連撃も、どの終了経路でも必ず片付ける。通常の終わりでは、構えへ戻る動きだけ続ける。
	const bool bWasSwordAttack = IsSwordAttacking();
	if (SwordAttackComponent)
	{
		SwordAttackComponent->End(bWasInterrupted);
	}

	if (GadgetComponent)
	{
		GadgetComponent->EndUseCurrentGadget();
	}

	bIsGadgetInUse = false;
	bGadgetUseAllowsMovement = false;

	// 中断時は地上用Montageも止め、後続の捕獲Notifyを再生させない。
	// 使用中フラグを先に下ろしているため、停止によるInterrupted通知が再入しても終了処理は重複しない。
	// OneShotの通常終了（OnCompleted）では既に再生が終わっているので、記録だけを消す。
	// Holdの通常終了（ボタン解除・クイック切替）では構えMontageが自然終了しないため、今回の使用分だけを止める。
	if (bWasInterrupted || CurrentGadgetUseStyle == EGadgetUseStyle::Hold)
	{
		StopGadgetUseMontage();
	}
	else
	{
		GadgetUseMontage = nullptr;
		GadgetUseMontageInstanceID = INDEX_NONE;
	}

	RefreshOrientRotationToMovement();

	// AnimBPへ通常終了または中断終了したことを通知する。
	OnGadgetUseStopped(CurrentGadgetUseStyle, CurrentGadget);

	if (bWasInterrupted)
	{
		OnGadgetUseInterrupted();
	}

	// 空中で引き戻しや剣の空中攻撃まで終えた場合は、UseGadgetのまま落下しないよう通常のFallへ戻す。
	if ((bWasAirNetDrop || bWasSwordAttack) && !bIsStunned && !bIsDowned && GetCharacterMovement() && GetCharacterMovement()->IsFalling())
	{
		SetPlayerActionState(EPlayerActionState::Fall);
	}

	// ガジェットによる入力ロックが解除されたため、現在の移動入力からIdle・Walk・Runへ復帰させる。
	UpdateGroundActionState(bHadMoveInput);
}

void ABoarPlayerCharacter::UpdateGroundActionState(bool bHasMoveInput)
{
	// 行動が止まっている・空中にいるときは変えない。
	if (const TOptional<EPlayerActionState> NewState = FPlayerActionRules::ResolveGroundState(MakeActionStatus(), bHasMoveInput))
	{
		SetPlayerActionState(*NewState);
	}
}

void ABoarPlayerCharacter::SetPlayerActionState(EPlayerActionState NewState)
{
	CurrentActionState = NewState;
}

FPlayerActionStatus ABoarPlayerCharacter::MakeActionStatus() const
{
	FPlayerActionStatus Status;
	Status.bStageProgressAllowed = ABoarGameMode::IsStageProgressAllowed(this);
	Status.bStunned = bIsStunned;
	Status.bDowned = bIsDowned;
	Status.bGadgetInUse = bIsGadgetInUse;
	Status.bGadgetUseAllowsMovement = bGadgetUseAllowsMovement;
	Status.bGadgetUseIsHold = CurrentGadgetUseStyle == EGadgetUseStyle::Hold;
	Status.bAirNetDropActive = IsAirNetDropActive();
	Status.bGadgetUseCancelable = bIsGadgetInUse && SwordAttackComponent && SwordAttackComponent->CanCancel();
	Status.bFalling = GetCharacterMovement() && GetCharacterMovement()->IsFalling();
	Status.bDashing = bIsDashing;
	return Status;
}

bool ABoarPlayerCharacter::IsGameplayActionBlocked() const
{
	return FPlayerActionRules::IsGameplayBlocked(MakeActionStatus());
}

bool ABoarPlayerCharacter::CanUseMovementActions() const
{
	return FPlayerActionRules::CanUseMovement(MakeActionStatus());
}

bool ABoarPlayerCharacter::CanSwitchGadgetSlot() const
{
	return FPlayerActionRules::CanSwitchGadgetSlot(MakeActionStatus());
}

bool ABoarPlayerCharacter::CanCancelGadgetUse() const
{
	return FPlayerActionRules::CanCancelGadgetUse(MakeActionStatus());
}

bool ABoarPlayerCharacter::IsSwordAttacking() const
{
	return SwordAttackComponent && SwordAttackComponent->IsAttacking();
}

bool ABoarPlayerCharacter::IsActionLocked() const
{
	return FPlayerActionRules::IsActionLocked(MakeActionStatus());
}

//-------------------------------------------------
// Air Net Drop（空中アミ捕獲）
//-------------------------------------------------

EAirNetDropPhase ABoarPlayerCharacter::GetAirNetDropPhase() const
{
	return AirNetDropComponent ? AirNetDropComponent->GetPhase() : EAirNetDropPhase::None;
}

bool ABoarPlayerCharacter::IsAirNetDropActive() const
{
	return AirNetDropComponent && AirNetDropComponent->IsDropActive();
}

void ABoarPlayerCharacter::HandleAirNetDropFinished(bool bAborted)
{
	if (bAborted)
	{
		EndGadgetUse(true);
		return;
	}

	// 引き戻し・着地の完了で空中アミ捕獲を終える。
	FinishGadgetUseAnimation(false);
}
