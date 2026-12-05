#include "Component/PlayerAirNetDropComponent.h"

#include "Component/GadgetComponent.h"
#include "Gadget/NetGadget.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace PlayerAirNetDrop
{
	/** 急降下ループのループ回数。着地でLandingへ切り替えるまで回し続けるための、実質無限の値。 */
	constexpr int32 LoopCount = 1000;
}

UPlayerAirNetDropComponent::UPlayerAirNetDropComponent()
{
	// CharacterのTickからTickDropを呼ぶため、自分ではTickしない。
	PrimaryComponentTick.bCanEverTick = false;

	// Animationの既定値。BP_PlayerCharacterのAirNetDropComponentで差し替え可能。
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> AirAnticipation(
		TEXT("/Game/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Anticipation"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> AirSwing(
		TEXT("/Game/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Swing"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> AirLoop(
		TEXT("/Game/Animation/Player/AirNetDrop/A_Player_AirNetDrop_DropLoop"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> AirRecovery(
		TEXT("/Game/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Recovery"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> AirLand(
		TEXT("/Game/Animation/Player/AirNetDrop/A_Player_AirNetDrop_Land"));
	AnticipationAnimation = AirAnticipation.Object;
	SwingAnimation = AirSwing.Object;
	LoopAnimation = AirLoop.Object;
	RecoveryAnimation = AirRecovery.Object;
	LandAnimation = AirLand.Object;
}

ACharacter* UPlayerAirNetDropComponent::GetOwnerCharacter() const
{
	return Cast<ACharacter>(GetOwner());
}

UCharacterMovementComponent* UPlayerAirNetDropComponent::GetOwnerMovement() const
{
	const ACharacter* Character = GetOwnerCharacter();
	return Character ? Character->GetCharacterMovement() : nullptr;
}

UAnimInstance* UPlayerAirNetDropComponent::GetOwnerAnimInstance() const
{
	const ACharacter* Character = GetOwnerCharacter();
	return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

ANetGadget* UPlayerAirNetDropComponent::GetEquippedNetGadget() const
{
	const AActor* Owner = GetOwner();
	const UGadgetComponent* Gadgets = Owner ? Owner->FindComponentByClass<UGadgetComponent>() : nullptr;
	return Gadgets ? Cast<ANetGadget>(Gadgets->GetCurrentGadget()) : nullptr;
}

bool UPlayerAirNetDropComponent::AllowsAirSteering() const
{
	return Phase != EAirNetDropPhase::None && Phase != EAirNetDropPhase::Landing && HorizontalControlMultiplier > 0.0f;
}

bool UPlayerAirNetDropComponent::ShouldStart(const AGadgetBase* Gadget) const
{
	const UCharacterMovementComponent* Move = GetOwnerMovement();

	// Jump上昇中・二段ジャンプ中・落下中はいずれもFalling。
	return Cast<ANetGadget>(Gadget) && Move && Move->IsFalling();
}

bool UPlayerAirNetDropComponent::HasPresentation() const
{
	return AnticipationAnimation && SwingAnimation && LoopAnimation && RecoveryAnimation && LandAnimation &&
		GetOwnerAnimInstance();
}

bool UPlayerAirNetDropComponent::Begin()
{
	ACharacter* Character = GetOwnerCharacter();
	UCharacterMovementComponent* Move = GetOwnerMovement();
	if (Character == nullptr || Move == nullptr)
		return false;

	// 押しっぱなしのジャンプ入力で上昇が再加算されないようにする（ジャンプ回数は変更しない）。
	Character->StopJumping();

	SavedGravityScale = Move->GravityScale;
	SavedAirControl = Move->AirControl;
	bMovementOverridden = true;
	Move->AirControl = SavedAirControl * HorizontalControlMultiplier;

	// 予備動作：上昇を止め、重力を弱めて一瞬ためる。
	Move->Velocity.Z = FMath::Min(Move->Velocity.Z, AnticipationMaxRiseSpeed);
	Move->GravityScale = SavedGravityScale * AnticipationGravityMultiplier;

	DiveElapsed = 0.0f;
	if (EnterPhase(EAirNetDropPhase::Anticipation))
		return true;

	// 再生できなかった：変更した移動値と段階をここで戻す（失敗した開始で状態を残さない）。
	End();
	return false;
}

void UPlayerAirNetDropComponent::TickDrop(float DeltaSeconds)
{
	if (Phase == EAirNetDropPhase::None)
		return;

	PhaseElapsed += DeltaSeconds;
	UCharacterMovementComponent* Move = GetOwnerMovement();
	if (Move && Move->IsFalling() && (Phase == EAirNetDropPhase::Swing || Phase == EAirNetDropPhase::Drop))
	{
		// Swingも急降下中として数える。見た目の再生速度・長さにかかわらず、
		// Gameplayの上限に達したフレームでは追加加速・掃引より先に終了する。
		DiveElapsed += FMath::Max(DeltaSeconds, 0.0f);

		if (DiveElapsed >= FMath::Max(0.0f, MaxDiveDuration))
		{
			BeginRecovery();
			return;
		}
	}

	// 網が1フレームで大きく動くため、判定窓が開いている間は移動量を掃引して取りこぼしを防ぐ。
	if (ANetGadget* NetGadget = GetEquippedNetGadget())
	{
		NetGadget->SweepCaptureWindow();
	}

	if (Move == nullptr || !Move->IsFalling())
		return;

	switch (Phase)
	{
	case EAirNetDropPhase::Anticipation:
	{
		Move->Velocity.Z = FMath::Min(Move->Velocity.Z, AnticipationMaxRiseSpeed);

		// 次のAnimationへクロスフェードできるよう、ブレンド時間ぶん早めに切り替える。
		if (PhaseElapsed >= FMath::Max(0.0f, AnticipationDuration - BlendTime))
		{
			BeginDive();

			if (!EnterPhase(EAirNetDropPhase::Swing))
				Abort();
		}
		break;
	}
	case EAirNetDropPhase::Swing:
	case EAirNetDropPhase::Drop:
	{
		// 急降下：通常重力の代わりに設定加速度で加速し、最大落下速度で止める。
		Move->Velocity.Z = FMath::Max(Move->Velocity.Z - DownAcceleration * DeltaSeconds, -MaxFallSpeed);

		if (Phase == EAirNetDropPhase::Swing)
		{
			const float SwingDuration = SwingAnimation->GetPlayLength() / FMath::Max(0.1f, SwingPlayRate);
			if (PhaseElapsed >= FMath::Max(0.0f, SwingDuration - BlendTime))
			{
				if (!EnterPhase(EAirNetDropPhase::Drop))
					Abort();
			}
		}
		break;
	}
	default:
		break;
	}
}

void UPlayerAirNetDropComponent::BeginRecovery()
{
	// Capture OFF Notifyが未到達でも、時間上限を過ぎて捕獲性能を延長しない。
	if (ANetGadget* NetGadget = GetEquippedNetGadget())
		NetGadget->EndCaptureWindow();

	RestoreMovement();

	if (!EnterPhase(EAirNetDropPhase::Recovery))
		Abort();
}

void UPlayerAirNetDropComponent::BeginDive()
{
	UCharacterMovementComponent* Move = GetOwnerMovement();
	if (Move == nullptr)
		return;

	// 急降下中の加速は設定値で管理するため、通常重力は止める（終了時にRestoreで戻す）。
	Move->GravityScale = 0.0f;
	Move->Velocity.Z = FMath::Min(Move->Velocity.Z, -InitialDownSpeed);
	Move->Velocity.X *= HorizontalVelocityScale;
	Move->Velocity.Y *= HorizontalVelocityScale;
	DiveElapsed = 0.0f;
}

bool UPlayerAirNetDropComponent::EnterPhase(EAirNetDropPhase NewPhase)
{
	Phase = NewPhase;
	PhaseElapsed = 0.0f;

	switch (NewPhase)
	{
	case EAirNetDropPhase::Anticipation:
	{
		if (AnticipationAnimation == nullptr)
			return false;

		// 予備動作Animationは設定秒数に合わせて再生速度を変える。
		const float Length = AnticipationAnimation->GetPlayLength();
		return PlayAnimation(AnticipationAnimation, Length / FMath::Max(0.02f, AnticipationDuration), 1, 0.0f);
	}
	case EAirNetDropPhase::Swing:
		return PlayAnimation(SwingAnimation, SwingPlayRate, 1, 0.0f);
	case EAirNetDropPhase::Drop:
		// 着地か最大急降下時間まで構えを保持する。
		return PlayAnimation(LoopAnimation, 1.0f, PlayerAirNetDrop::LoopCount, 0.0f);
	case EAirNetDropPhase::Recovery:
		return PlayAnimation(RecoveryAnimation, 1.0f, 1, 0.0f);
	default:
		return false;
	}
}

void UPlayerAirNetDropComponent::HandleLanded()
{
	if (Phase == EAirNetDropPhase::None || Phase == EAirNetDropPhase::Landing)
		return;

	// 着地後に急降下の速度制御が残らないよう、先に移動値を戻す。
	RestoreMovement();

	// 振り下ろし前・振り下ろし中・急降下中の着地はアミを地面へ叩き付ける（冒頭のNotifyで判定窓ON→OFF）。
	// 引き戻し中は判定窓が閉じているため、叩き付けNotifyより後ろから再生して再び開かない。
	const bool bSlam = Phase != EAirNetDropPhase::Recovery;
	if (!bSlam)
	{
		if (ANetGadget* NetGadget = GetEquippedNetGadget())
		{
			NetGadget->EndCaptureWindow();
		}
	}

	Phase = EAirNetDropPhase::Landing;
	PhaseElapsed = 0.0f;
	if (LandAnimation == nullptr)
	{
		Abort();
		return;
	}

	const float Length = LandAnimation->GetPlayLength();
	const float StartTime = bSlam ? 0.0f : FMath::Min(LandingSkipCaptureTime, Length);
	const float PlayRate = Length / FMath::Max(0.05f, LandingRecoveryDuration);
	if (!PlayAnimation(LandAnimation, PlayRate, 1, StartTime))
	{
		Abort();
	}
}

void UPlayerAirNetDropComponent::RestoreMovement()
{
	if (!bMovementOverridden)
		return;

	bMovementOverridden = false;

	if (UCharacterMovementComponent* Move = GetOwnerMovement())
	{
		Move->GravityScale = SavedGravityScale;
		Move->AirControl = SavedAirControl;
	}
}

void UPlayerAirNetDropComponent::End()
{
	RestoreMovement();

	if (Phase == EAirNetDropPhase::None)
		return;

	Phase = EAirNetDropPhase::None;
	PhaseElapsed = 0.0f;
	DiveElapsed = 0.0f;

	// 中断時（被弾・Stage終了など）は再生中のAnimationを止める。完了済みなら何もしない。
	UAnimMontage* Playing = Montage;
	ClearMontageDelegate();
	Montage = nullptr;
	UAnimInstance* AnimInstance = GetOwnerAnimInstance();
	if (AnimInstance && Playing && AnimInstance->Montage_IsPlaying(Playing))
	{
		AnimInstance->Montage_Stop(BlendTime, Playing);
	}
}

void UPlayerAirNetDropComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	End();
	Super::EndPlay(EndPlayReason);
}

bool UPlayerAirNetDropComponent::PlayAnimation(UAnimSequenceBase* Animation, float PlayRate, int32 LoopCount, float StartTime)
{
	UAnimInstance* AnimInstance = GetOwnerAnimInstance();
	if (AnimInstance == nullptr || Animation == nullptr)
		return false;

	// 前段階のMontageは次の再生で割り込み終了するため、中断扱いにならないよう先に通知を外す。
	ClearMontageDelegate();
	Montage = AnimInstance->PlaySlotAnimationAsDynamicMontage(Animation, SlotName,
		BlendTime, BlendTime, PlayRate, LoopCount, -1.0f, StartTime);

	if (Montage == nullptr)
		return false;

	FOnMontageEnded EndedDelegate;
	EndedDelegate.BindUObject(this, &UPlayerAirNetDropComponent::OnMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndedDelegate, Montage);
	return true;
}

void UPlayerAirNetDropComponent::ClearMontageDelegate()
{
	UAnimInstance* AnimInstance = GetOwnerAnimInstance();

	// ブレンドアウト中のインスタンスにも届くよう、再生中かどうかに関わらず外す。
	if (AnimInstance && Montage)
	{
		FOnMontageEnded Unbound;
		AnimInstance->Montage_SetEndDelegate(Unbound, Montage);
	}
}

void UPlayerAirNetDropComponent::OnMontageEnded(UAnimMontage* EndedMontage, bool bInterrupted)
{
	if (EndedMontage != Montage || Phase == EAirNetDropPhase::None)
		return;

	Montage = nullptr;

	if (bInterrupted)
	{
		// GameOver・Clear演出など外部のMontageに割り込まれた場合は中断終了する。
		Abort();
		return;
	}

	switch (Phase)
	{
	case EAirNetDropPhase::Anticipation:
		// 通常はTick側が先に切り替えるが、低FPSでAnimationが先に終わった場合もここで進める。
		BeginDive();

		if (!EnterPhase(EAirNetDropPhase::Swing))
			Abort();

		break;
	case EAirNetDropPhase::Swing:
		if (!EnterPhase(EAirNetDropPhase::Drop))
			Abort();

		break;
	case EAirNetDropPhase::Drop:
		BeginRecovery();
		break;
	default:
		// 引き戻し・着地の完了で空中アミ捕獲を終える。
		OnFinished.ExecuteIfBound(false);
		break;
	}
}

void UPlayerAirNetDropComponent::Abort()
{
	OnFinished.ExecuteIfBound(true);
}
