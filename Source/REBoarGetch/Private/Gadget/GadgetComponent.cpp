#include "Gadget/GadgetComponent.h"
#include "REBoarGetch.h"
#include "Gadget/BoarGadgetSubsystem.h"

#include "Engine/World.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetDataAsset.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Player/BoarPlayerCharacter.h"
#include "Sound/SoundBase.h"

UGadgetComponent::UGadgetComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// ゲーム開始前からスロット数を固定しておく。
	// 実際の装備内容は所有者がInitializeResolvedLoadoutへ渡す。
	EquippedGadgetSlots.SetNum(MaxGadgetSlots);
}

bool UGadgetComponent::InitializeResolvedLoadout(const TArray<TSubclassOf<AGadgetBase>>& Slots,
                                                 UBoarGadgetSubsystem* Progress, bool bTemporary)
{
	// 成功後の再呼び出しは装備を作り直さず、失敗時だけ原因修正後の再試行を許可する。
	if (bStageInitialized)
		return true;
	if (Slots.Num() != MaxGadgetSlots || !Cast<APawn>(GetOwner()))
		return false;

	GadgetProgress = Progress;
	bTemporaryLoadout = bTemporary;
	OwningPawn = Cast<APawn>(GetOwner());
	EquippedGadgetSlots = Slots;

	// スロット0から順番に確認し最初にガジェットが登録されているスロットを初期装備にする。
	const int32 FirstSlot = FindFirstValidSlot();
	if (FirstSlot != INDEX_NONE)
	{
		const bool bEquipped = SwitchGadgetBySlot(FirstSlot);
		UE_LOG(LogREBoarGetch, Log, TEXT("[Gadget] 初期スロット %d の装備: %s"),
			FirstSlot, bEquipped ? TEXT("success") : TEXT("failed"));
		if (!bEquipped)
			return false;
	}
	else
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 有効なガジェットスロットが設定されていません"));
	}

	bStageInitialized = true;
	return true;
}

/** ガジェットを装備します。 */
bool UGadgetComponent::EquipGadget(TSubclassOf<AGadgetBase> GadgetClass)
{
	if (GadgetClass == nullptr || !IsValid(OwningPawn))
		return false;

	UWorld* World = GetWorld();

	if (World == nullptr)
		return false;

	FActorSpawnParameters SpawnParams;

	// Spawnされたガジェットの所有者をプレイヤーPawnに設定する。
	SpawnParams.Owner = OwningPawn;
	SpawnParams.Instigator = OwningPawn->GetInstigator();

	// 装備用ガジェットは衝突によってSpawnに失敗してほしくないため周囲のCollision状態にかかわらず必ず生成する。
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AGadgetBase* NewGadget = World->SpawnActor<AGadgetBase>
		(GadgetClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);

	if (NewGadget == nullptr)
		return false;

	// ガジェットはCharacterのSkeletalMeshにあるSocketへ装備するため、所有者PawnをACharacterへ変換してMeshを取得する。
	ACharacter* OwningCharacter = Cast<ACharacter>(OwningPawn.Get());
	USkeletalMeshComponent* CharacterMesh = OwningCharacter ? OwningCharacter->GetMesh() : nullptr;

	// 装備先のSocket名はガジェット側に持たせる。これにより、ガジェットごとに異なるSocketへ装備できる。
	const FName EquipSocketName = NewGadget->GetEquipSocketName();

	// CharacterのMesh、Socket名、実際のSocketの存在を確認する。
	if (CharacterMesh == nullptr || EquipSocketName.IsNone() || !CharacterMesh->DoesSocketExist(EquipSocketName))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 装備に失敗: Socket '%s' が '%s' に見つかりません"),
			*EquipSocketName.ToString(), *GetNameSafe(CharacterMesh));
		NewGadget->Destroy();
		return false;
	}

	if (!NewGadget->AttachToComponent(CharacterMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		EquipSocketName))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 装備に失敗: '%s' を Socket '%s' へ取り付けられません"),
			*GetNameSafe(NewGadget), *EquipSocketName.ToString());
		NewGadget->Destroy();
		return false;
	}

	// Spawn に失敗した場合も現在の装備を失わないよう、新しい Actor の生成後に入れ替える。
	UnequipGadget();
	CurrentGadget = NewGadget;
	OnCurrentGadgetChanged.Broadcast(NewGadget);
	return true;
}

/**
 * 現在のガチャメカを外します。
 */
void UGadgetComponent::UnequipGadget()
{
	const bool bHadGadget = CurrentGadget != nullptr;
	if (IsValid(CurrentGadget))
	{
		if (ABoarPlayerCharacter* Player = Cast<ABoarPlayerCharacter>(OwningPawn))
			Player->InterruptGadgetUse();

		CurrentGadget->EndUse(OwningPawn);
		CurrentGadget->Destroy();
	}

	CurrentGadget = nullptr;
	CurrentGadgetSlotIndex = INDEX_NONE;
	if (bHadGadget)
		OnCurrentGadgetChanged.Broadcast(nullptr);
}

/**
 * 現在装備中のガジェット使用を開始します。
 */
bool UGadgetComponent::BeginUseCurrentGadget()
{
	if (!IsValid(CurrentGadget))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 使用開始に失敗: CurrentGadget が null です"));
		return false;
	}

	// Playerが演出や操作制限を始める前に、地上・空中共通の使用拒否を返す。
	// BeginUseはOneShotでは直ちにIsUsingを戻すため、開始後の値を成功判定には使わない。
	if (!CurrentGadget->CanUse() || CurrentGadget->IsUsing())
		return false;

	UE_LOG(LogREBoarGetch, Log, TEXT("[Gadget] BeginUse: %s"), *GetNameSafe(CurrentGadget.Get()));
	CurrentGadget->BeginUse(OwningPawn.Get());

	// 使用が受理された入力だけSEを鳴らす（地上・空中共通）。
	if (const auto* Player = Cast<ABoarPlayerCharacter>(OwningPawn.Get()))
		Player->PlayPlayerSound(CurrentGadget->GetUseSound(), CurrentGadget->GetUseSoundVolume());
	return true;
}

/**
 * 現在装備中のガジェット使用を終了します。
 */
bool UGadgetComponent::EndUseCurrentGadget()
{
	if (!IsValid(CurrentGadget))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 使用終了に失敗: CurrentGadget が null です"));
		return false;
	}

	UE_LOG(LogREBoarGetch, Log, TEXT("[Gadget] EndUse: %s"), *GetNameSafe(CurrentGadget.Get()));
	CurrentGadget->EndUse(OwningPawn.Get());
	return true;
}

/**
 * ガチャメカを切り替えます。
 */
bool UGadgetComponent::SwitchGadget(TSubclassOf<AGadgetBase> NewGadgetClass)
{
	if (NewGadgetClass == nullptr)
		return false;

	return EquipGadget(NewGadgetClass);
}

bool UGadgetComponent::SetGadgetSlot(int32 SlotIndex, TSubclassOf<AGadgetBase> GadgetClass)
{
	// 固定4枠の外側へ書き込まないよう、配列アクセス前に番号を検証する。
	if (!IsValidSlotIndex(SlotIndex))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 無効なスロット番号です: %d"), SlotIndex);
		return false;
	}

	if (EquippedGadgetSlots[SlotIndex] == GadgetClass)
	{
		// 保存失敗後も同じ候補の再選択で保存を再試行できます。
		bLastLoadoutSaveSuccessful = SaveCurrentLoadout();
		return true;
	}

	if (GadgetProgress && !GadgetProgress->CanEquipGadgetClass(GadgetClass))
		return false;

	TArray<TSubclassOf<AGadgetBase>> NewSlots = EquippedGadgetSlots;

	// 同じガジェットを選ぶと元の枠を空にして移動します。
	for (int32 Index = 0; Index < MaxGadgetSlots; ++Index)
		if (GadgetClass && NewSlots[Index] == GadgetClass)
			NewSlots[Index] = nullptr;

	NewSlots[SlotIndex] = GadgetClass;
	const int32 PreviousSlot = CurrentGadgetSlotIndex;
	if (!IsValid(CurrentGadget) && GadgetClass)
	{
		// 手ぶらのときは持ち替える枠が無いため、装備した枠をそのまま手に持たせる。
		if (!EquipGadget(GadgetClass))
			return false;

		CurrentGadgetSlotIndex = SlotIndex;
	}
	else if (IsValidSlotIndex(PreviousSlot) && NewSlots[PreviousSlot] != EquippedGadgetSlots[PreviousSlot])
	{
		if (NewSlots[PreviousSlot])
		{
			if (!EquipGadget(NewSlots[PreviousSlot]))
				return false;

			CurrentGadgetSlotIndex = PreviousSlot;
		}
		else
		{
			UnequipGadget();
			CurrentGadgetSlotIndex = PreviousSlot;
		}
	}

	EquippedGadgetSlots = NewSlots;
	bLastLoadoutSaveSuccessful = SaveCurrentLoadout();
	if (!bLastLoadoutSaveSuccessful)
		UE_LOG(LogREBoarGetch, Error, TEXT("[Gadget] 装備構成は変更されましたが保存されていません。GadgetId・カタログ・セーブ状態を確認してください。"));

	OnGadgetLoadoutChanged.Broadcast();
	return true;
}

bool UGadgetComponent::SaveCurrentLoadout()
{
	return bTemporaryLoadout || (GadgetProgress && GadgetProgress->SaveLoadoutClasses(EquippedGadgetSlots));
}

bool UGadgetComponent::SwitchGadgetBySlot(int32 SlotIndex)
{
	// 切替に失敗した場合は現在装備を維持するため、先にスロットとクラスを検証する。
	if (!IsValidSlotIndex(SlotIndex))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 切替に失敗: 無効なスロット番号 %d"), SlotIndex);
		return false;
	}

	TSubclassOf<AGadgetBase> SlotClass = EquippedGadgetSlots[SlotIndex];

	if (!IsSlotSelectable(SlotIndex))
	{
		UE_LOG(LogREBoarGetch, Log, TEXT("[Gadget] 試用の一時装備では空のスロット %d を選べないため、現在の装備を維持します"), SlotIndex);
		return false;
	}

	if (CurrentGadgetSlotIndex == SlotIndex && IsValid(CurrentGadget))
		return true;
	if (SlotClass == nullptr)
	{
		UnequipGadget();
		CurrentGadgetSlotIndex = SlotIndex;
		OnGadgetLoadoutChanged.Broadcast();
		return true;
	}

	if (!EquipGadget(SlotClass))
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Gadget] 切替に失敗: スロット %d の装備でエラー"), SlotIndex);
		return false;
	}

	CurrentGadgetSlotIndex = SlotIndex;
	UE_LOG(LogREBoarGetch, Log, TEXT("[Gadget] Switched to slot %d (%s)"), SlotIndex, *GetNameSafe(SlotClass.Get()));
	OnGadgetLoadoutChanged.Broadcast();
	return true;
}

bool UGadgetComponent::WouldSwitchChangeGadget(int32 SlotIndex) const
{
	// SwitchGadgetBySlotの早期returnと同じ条件を使い、両者の判定がずれないようにする。
	return IsSlotSelectable(SlotIndex) && !(CurrentGadgetSlotIndex == SlotIndex && IsValid(CurrentGadget));
}

bool UGadgetComponent::IsSlotSelectable(int32 SlotIndex) const
{
	return IsValidSlotIndex(SlotIndex) && (!bTemporaryLoadout || EquippedGadgetSlots[SlotIndex] != nullptr);
}

TSubclassOf<AGadgetBase> UGadgetComponent::GetGadgetSlotClass(int32 SlotIndex) const
{
	return IsValidSlotIndex(SlotIndex) ? EquippedGadgetSlots[SlotIndex] : nullptr;
}

bool UGadgetComponent::IsValidSlotIndex(int32 SlotIndex) const
{
	// 定数上の最大数と、実際に確保済みの配列範囲の両方を満たす必要がある。
	return SlotIndex >= 0 && SlotIndex < MaxGadgetSlots && EquippedGadgetSlots.IsValidIndex(SlotIndex);
}

int32 UGadgetComponent::FindFirstValidSlot() const
{
	// 初期装備は番号の小さい有効スロットを優先する。
	for (int32 SlotIndex = 0; SlotIndex < EquippedGadgetSlots.Num(); ++SlotIndex)
	{
		if (EquippedGadgetSlots[SlotIndex] != nullptr)
		{
			return SlotIndex;
		}
	}

	return INDEX_NONE;
}

EGadgetUseStyle UGadgetComponent::GetCurrentGadgetUseStyle() const
{
	// 未装備時は押下終了処理を要求しない安全な既定値としてOneShotを返す。
	return CurrentGadget ? CurrentGadget->GetUseStyle() : EGadgetUseStyle::OneShot;
}

FName UGadgetComponent::GetCooldownKey(const AGadgetBase* Gadget)
{
	if (!Gadget)
		return NAME_None;

	// 同じガジェットを別スロットへ移しても、別ガジェット経由で戻しても同じKeyになるよう、保存用の固定IDを使う。
	const UGadgetDataAsset* Definition = Gadget->GetGadgetDefinition();
	return Definition && !Definition->GadgetId.IsNone() ? Definition->GadgetId : Gadget->GetClass()->GetFName();
}

bool UGadgetComponent::IsGadgetOnCooldown(const AGadgetBase* Gadget) const
{
	const UWorld* World = GetWorld();
	const FTimerHandle* Handle = CooldownTimers.Find(GetCooldownKey(Gadget));
	return World && Handle && World->GetTimerManager().TimerExists(*Handle);
}

void UGadgetComponent::StartGadgetCooldown(const AGadgetBase* Gadget, float Seconds)
{
	UWorld* World = GetWorld();
	const FName Key = GetCooldownKey(Gadget);
	if (!World || Key.IsNone() || Seconds <= 0.0f)
		return;

	FTimerManager& Timers = World->GetTimerManager();
	FTimerHandle& Handle = CooldownTimers.FindOrAdd(Key);
	Timers.ClearTimer(Handle);

	// 終了時にKeyを消すだけ。Componentが先に破棄された場合は呼ばれない（WeakLambda）。
	Timers.SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Key]
	{
		CooldownTimers.Remove(Key);
	}), Seconds, false);

	if (bCooldownsStopped)
		Timers.PauseTimer(Handle);
}

void UGadgetComponent::SetCooldownsStopped(bool bStopped)
{
	bCooldownsStopped = bStopped;

	UWorld* World = GetWorld();
	if (!World)
		return;

	FTimerManager& Timers = World->GetTimerManager();
	for (const TPair<FName, FTimerHandle>& Pair : CooldownTimers)
	{
		if (bStopped)
			Timers.PauseTimer(Pair.Value);
		else
			Timers.UnPauseTimer(Pair.Value);
	}
}
