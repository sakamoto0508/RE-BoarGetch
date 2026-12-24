#include "Player/PlayerSwordAttackComponent.h"

#include "Gadget/GadgetComponent.h"
#include "Gadget/SwordGadget.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerCharacter.h"

UPlayerSwordAttackComponent::UPlayerSwordAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerSwordAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	End(true);
	Super::EndPlay(EndPlayReason);
}

bool UPlayerSwordAttackComponent::CanStart() const
{
	const ASwordGadget* Gadget = GetEquippedSword();
	return Gadget && !IsAttacking() && Gadget->CanPlayAttack(ChooseFirstAttack(*Gadget));
}

bool UPlayerSwordAttackComponent::Begin()
{
	if (!CanStart())
		return false;

	Sword = GetEquippedSword();

	// 同じフレームの移動入力は攻撃入力より後に届くことがあるため、まだ無ければ直前のフレームの入力を使う。
	const APawn* Pawn = GetPlayer();
	const FVector Pending = Pawn->GetPendingMovementInputVector();
	MoveInput = Pending.IsNearlyZero() ? Pawn->GetLastMovementInputVector() : Pending;
	return StartAttack(ChooseFirstAttack(*Sword));
}

void UPlayerSwordAttackComponent::PressAttack()
{
	const USwordAttackDataAsset* Data = Sword.IsValid() ? Sword->GetAttackData() : nullptr;
	if (IsAttacking() && Data)
		Combo.PressAttack(Data->InputBufferSeconds);
}

bool UPlayerSwordAttackComponent::TickAttack(float DeltaSeconds)
{
	// 押し続けた移動入力は毎フレーム届くため、使い終えたら消して、離した後の向きに残さない。
	ON_SCOPE_EXIT { MoveInput = FVector::ZeroVector; };

	const bool bFalling = IsFalling();
	if (!bFalling)
		bAirAttackUsed = false;

	if (!IsAttacking())
	{
		Combo.TickLandingWindow(DeltaSeconds);

		// 立ち止まっている間だけ構えへ戻る動きを見せる。動き始めたら、足が滑って見えないよう移動の姿勢へ譲る。
		const UCharacterMovementComponent* Move = GetMovement();
		if (Sword.IsValid() && Sword->GetAttackPosition() && (bFalling || (Move && !Move->GetCurrentAcceleration().IsNearlyZero())))
			Sword->StopAttack();
		return false;
	}

	// 被弾などで別のMontageに置き換わったら、位置が分からなくなるので攻撃も終える。
	const FSwordAttackSettings* Settings = GetCurrentSettings();
	const TOptional<float> Position = Sword.IsValid() ? Sword->GetAttackPosition() : TOptional<float>();
	if (!Settings || !Position)
		return true;

	switch (Combo.Advance(DeltaSeconds, *Position, *Settings, bFalling))
	{
	case ESwordComboResult::Next:
		return !StartAttack(Combo.GetNextAttack());
	case ESwordComboResult::End:
		return true;
	default:
		break;
	}

	Sword->UpdateAttackPlayRate();
	UpdateGroundMotion(*Settings, *Position, DeltaSeconds);
	return false;
}

void UPlayerSwordAttackComponent::End(bool bStopMontage)
{
	if (!IsAttacking())
		return;

	Combo.End();
	StopGroundMotion();
	if (bStopMontage && Sword.IsValid())
		Sword->StopAttack();
}

bool UPlayerSwordAttackComponent::CanCancel() const
{
	const FSwordAttackSettings* Settings = GetCurrentSettings();
	const TOptional<float> Position = Settings ? Sword->GetAttackPosition() : TOptional<float>();
	return Position && Combo.CanCancel(*Position, *Settings);
}

bool UPlayerSwordAttackComponent::AllowsMoveInput() const
{
	return Combo.GetCurrent() == ESwordAttack::Air && IsFalling();
}

void UPlayerSwordAttackComponent::HandleLanded()
{
	const USwordAttackDataAsset* Data = Sword.IsValid() ? Sword->GetAttackData() : nullptr;
	if (bAirAttackUsed && Data)
		Combo.NotifyAirAttackLanded(Data->AirLandingChainSeconds);

	bAirAttackUsed = false;
}

float UPlayerSwordAttackComponent::CalcMoveDistance(const FSwordAttackSettings& Settings, float Position)
{
	const float Duration = Settings.MoveEndTime - Settings.MoveStartTime;
	if (Duration <= UE_KINDA_SMALL_NUMBER)
		return Position >= Settings.MoveStartTime ? Settings.MoveDistance : 0.0f;

	const float Alpha = FMath::Clamp((Position - Settings.MoveStartTime) / Duration, 0.0f, 1.0f);
	return Settings.MoveDistance * FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 2.0f);
}

float UPlayerSwordAttackComponent::CalcDashSpeed(float StartSpeed, float Position, float KeepTime, float EndTime)
{
	if (Position <= KeepTime)
		return StartSpeed;
	if (Position >= EndTime)
		return 0.0f;

	return StartSpeed * (EndTime - Position) / (EndTime - KeepTime);
}

ESwordAttack UPlayerSwordAttackComponent::ChooseFirstAttack(const ASwordGadget& Gadget) const
{
	const ABoarPlayerCharacter* Player = GetPlayer();
	const USwordAttackDataAsset* Data = Gadget.GetAttackData();
	if (!Player || !Data)
		return ESwordAttack::None;

	const bool bFastDash = Player->IsDashing() && Player->GetVelocity().Size2D() >= Data->DashAttackMinSpeed;
	return Combo.ChooseFirstAttack(IsFalling(), bFastDash, !bAirAttackUsed);
}

bool UPlayerSwordAttackComponent::StartAttack(ESwordAttack Attack)
{
	ABoarPlayerCharacter* Player = GetPlayer();
	if (!Player || !Sword.IsValid() || !Sword->PlayAttack(Attack))
		return false;

	Combo.Begin(Attack);
	MovedDistance = 0.0f;

	// 向きは各段の始めにだけ決める。振っている途中では曲がらない。
	AttackDirection = ResolveAttackDirection(MoveInput);
	Player->SetActorRotation(AttackDirection.Rotation());

	switch (Attack)
	{
	case ESwordAttack::Air:
		// 重力と空中移動はそのまま使うため、速度には触れない。
		bAirAttackUsed = true;
		break;
	case ESwordAttack::Dash:
		DashStartSpeed = Player->GetVelocity().Size2D();
		SetGroundSpeed(DashStartSpeed);
		break;
	default:
		SetGroundSpeed(0.0f);
		break;
	}
	return true;
}

const FSwordAttackSettings* UPlayerSwordAttackComponent::GetCurrentSettings() const
{
	const USwordAttackDataAsset* Data = Sword.IsValid() ? Sword->GetAttackData() : nullptr;
	return Data ? Data->Find(Combo.GetCurrent()) : nullptr;
}

FVector UPlayerSwordAttackComponent::ResolveAttackDirection(const FVector& Input) const
{
	const FVector Direction = Input.GetSafeNormal2D();
	if (!Direction.IsNearlyZero())
		return Direction;

	const ABoarPlayerCharacter* Player = GetPlayer();
	const float Yaw = Player->GetController() ? Player->GetControlRotation().Yaw : Player->GetActorRotation().Yaw;
	return FRotator(0.0f, Yaw, 0.0f).Vector();
}

void UPlayerSwordAttackComponent::UpdateGroundMotion(const FSwordAttackSettings& Settings, float Position, float DeltaSeconds)
{
	if (GroundMotionID == 0)
		return;

	// 足場から落ちたら前へ押すのをやめ、残った勢いのまま通常の落下に任せる。
	if (IsFalling())
	{
		StopGroundMotion();
		return;
	}

	if (Combo.GetCurrent() == ESwordAttack::Dash)
	{
		SetGroundSpeed(CalcDashSpeed(DashStartSpeed, Position, Sword->GetAttackData()->DashKeepSpeedTime, Settings.EndTime));
		return;
	}

	// 進んだはずの距離との差をこのフレームで進める。フレームレートや再生速度を変えても、合計の距離が変わらない。
	const float TargetDistance = CalcMoveDistance(Settings, Position);
	SetGroundSpeed(DeltaSeconds > UE_SMALL_NUMBER ? FMath::Max(0.0f, TargetDistance - MovedDistance) / DeltaSeconds : 0.0f);
	MovedDistance = TargetDistance;
}

void UPlayerSwordAttackComponent::SetGroundSpeed(float Speed)
{
	UCharacterMovementComponent* Move = GetMovement();
	if (!Move)
		return;

	// Velocityへ直接書くと、同じフレームの摩擦と減速で距離が縮む。Root Motion Sourceなら通常の加減速を通らない。
	TSharedPtr<FRootMotionSource> Source = GroundMotionID != 0 ? Move->GetRootMotionSourceByID(GroundMotionID) : TSharedPtr<FRootMotionSource>();
	if (!Source)
	{
		const TSharedPtr<FRootMotionSource_ConstantForce> NewSource = MakeShared<FRootMotionSource_ConstantForce>();
		NewSource->InstanceName = TEXT("SwordAttack");
		NewSource->AccumulateMode = ERootMotionAccumulateMode::Override;
		NewSource->Duration = -1.0f;
		// 上下の速度は上書きせず、段差や落下の計算を残す。
		NewSource->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
		GroundMotionID = Move->ApplyRootMotionSource(NewSource);
		Source = NewSource;
	}
	StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Source)->Force = AttackDirection * Speed;
}

void UPlayerSwordAttackComponent::StopGroundMotion()
{
	UCharacterMovementComponent* Move = GetMovement();
	if (GroundMotionID != 0 && Move)
		Move->RemoveRootMotionSourceByID(GroundMotionID);

	GroundMotionID = 0;
}

ABoarPlayerCharacter* UPlayerSwordAttackComponent::GetPlayer() const
{
	return Cast<ABoarPlayerCharacter>(GetOwner());
}

UCharacterMovementComponent* UPlayerSwordAttackComponent::GetMovement() const
{
	const ABoarPlayerCharacter* Player = GetPlayer();
	return Player ? Player->GetCharacterMovement() : nullptr;
}

bool UPlayerSwordAttackComponent::IsFalling() const
{
	const UCharacterMovementComponent* Move = GetMovement();
	return Move && Move->IsFalling();
}

ASwordGadget* UPlayerSwordAttackComponent::GetEquippedSword() const
{
	const ABoarPlayerCharacter* Player = GetPlayer();
	const UGadgetComponent* Gadgets = Player ? Player->GetGadgetComponent() : nullptr;
	return Gadgets ? Cast<ASwordGadget>(Gadgets->GetCurrentGadget()) : nullptr;
}
