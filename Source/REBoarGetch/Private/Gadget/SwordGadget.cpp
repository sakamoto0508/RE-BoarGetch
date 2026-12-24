#include "Gadget/SwordGadget.h"
#include "REBoarGetch.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Gadget/GadgetComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Player/BoarPlayerCharacter.h"

#if !UE_BUILD_SHIPPING
namespace SwordDebug
{
	/** 検証用BPの既定パスです。 */
	static const TCHAR* DefaultSwordClassPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_SwordGadget.BP_SwordGadget_C");

	/** 次に手持ちが変わったとき、ジャンプ回数の上限を元へ戻します。 */
	static void RestoreJumpCountOnGadgetChange(ABoarPlayerCharacter* Player, UGadgetComponent* Gadgets, int32 PreviousJumpCount)
	{
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = Gadgets->OnCurrentGadgetChanged.AddWeakLambda(Player,
			[Player, WeakGadgets = TWeakObjectPtr<UGadgetComponent>(Gadgets), PreviousJumpCount, Handle](AGadgetBase*)
			{
				Player->SetJumpCountLimit(PreviousJumpCount);
				// 登録の解除でこのLambda自身が破棄されるため、必要な値を先に手元へ移し、最後に解除する。
				const FDelegateHandle HandleToRemove = *Handle;
				if (UGadgetComponent* Component = WeakGadgets.Get())
					Component->OnCurrentGadgetChanged.Remove(HandleToRemove);
			});
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdEquip(
		TEXT("boar.Sword.DebugEquip"),
		TEXT("開発用：剣を今だけ手に持たせます。装備Slot・SaveDataは変更せず、Slotを切り替えると元の装備に戻ります。")
		TEXT(" 持っている間は、場所によるジャンプ回数の制限も外します。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			ABoarPlayerCharacter* Player = PC ? Cast<ABoarPlayerCharacter>(PC->GetPawn()) : nullptr;
			UGadgetComponent* Gadgets = Player ? Player->GetGadgetComponent() : nullptr;
			if (!Gadgets)
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Sword] DebugEquip: 操作中のPlayerが見つかりません"));
				return;
			}

			const FString Path = Args.Num() > 0 ? Args[0] : FString(DefaultSwordClassPath);
			const TSubclassOf<ASwordGadget> SwordClass = LoadClass<ASwordGadget>(nullptr, *Path);
			if (!SwordClass)
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Sword] DebugEquip: '%s' を剣として読み込めません"), *Path);
				return;
			}

			// 装備枠を書き換えず、手に持つActorだけを差し替える（保存処理を通さない）。
			// 続けて実行しても、前回の登録が装備の入れ替えで上限を戻した後の値を覚える。
			if (!Gadgets->EquipGadget(SwordClass))
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Sword] DebugEquip: 装備できませんでした"));
				return;
			}
			RestoreJumpCountOnGadgetChange(Player, Gadgets, Player->JumpMaxCount);
			Player->SetJumpCountLimit(0);
			UE_LOG(LogREBoarGetch, Log, TEXT("[Sword] DebugEquip: %s"), *GetNameSafe(SwordClass.Get()));
		}));
}
#endif

ASwordGadget::ASwordGadget()
{
	// 連打の間隔は攻撃の長さだけで決める。攻撃中の前進はCharacterが動かすので、通常の移動入力は受けない。
	UseStyle = EGadgetUseStyle::OneShot;
	CooldownSeconds = 0.0f;
	bCanMoveWhileUsing = false;
}

void ASwordGadget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopAttack();
	Super::EndPlay(EndPlayReason);
}

bool ASwordGadget::CanPlayAttack(ESwordAttack Attack) const
{
	const FSwordAttackSettings* Settings = AttackData ? AttackData->Find(Attack) : nullptr;
	return Settings && Settings->Montage && GetOwnerAnimInstance();
}

bool ASwordGadget::PlayAttack(ESwordAttack Attack)
{
	if (!CanPlayAttack(Attack))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Sword] %s を再生できません。AttackDataとMontageを確認してください"), *UEnum::GetValueAsString(Attack));
		return false;
	}

	const FSwordAttackSettings& Settings = *AttackData->Find(Attack);
	UAnimInstance* AnimInstance = GetOwnerAnimInstance();

	// 混ぜる時間もPIE中に調整できるよう、Montage側の値ではなくDataAssetの値を使う。
	const FMontageBlendSettings BlendIn(Settings.BlendInTime);
	if (AnimInstance->Montage_PlayWithBlendSettings(Settings.Montage, BlendIn, Settings.StartupPlayRate) <= 0.0f)
		return false;

	const FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Settings.Montage);
	PlayingAttack = Attack;
	AttackMontageInstanceID = Instance ? Instance->GetInstanceID() : INDEX_NONE;
	UE_LOG(LogREBoarGetch, Verbose, TEXT("[Sword] Play: %s"), *UEnum::GetValueAsString(Attack));
	return Instance != nullptr;
}

void ASwordGadget::UpdateAttackPlayRate()
{
	FAnimMontageInstance* Instance = GetAttackInstance();
	const FSwordAttackSettings* Settings = AttackData ? AttackData->Find(PlayingAttack) : nullptr;
	if (Instance && Settings)
		Instance->SetPlayRate(Instance->GetPosition() < Settings->StartupTime ? Settings->StartupPlayRate : Settings->PlayRate);
}

void ASwordGadget::StopAttack()
{
	if (FAnimMontageInstance* Instance = GetAttackInstance())
		Instance->Stop(FAlphaBlend(AttackData ? AttackData->StopBlendOutTime : 0.0f));

	PlayingAttack = ESwordAttack::None;
	AttackMontageInstanceID = INDEX_NONE;
}

TOptional<float> ASwordGadget::GetAttackPosition() const
{
	const FAnimMontageInstance* Instance = GetAttackInstance();
	return Instance ? TOptional<float>(Instance->GetPosition()) : TOptional<float>();
}

UAnimInstance* ASwordGadget::GetOwnerAnimInstance() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

FAnimMontageInstance* ASwordGadget::GetAttackInstance() const
{
	UAnimInstance* AnimInstance = AttackMontageInstanceID != INDEX_NONE ? GetOwnerAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(AttackMontageInstanceID) : nullptr;
	return Instance && Instance->IsActive() ? Instance : nullptr;
}
