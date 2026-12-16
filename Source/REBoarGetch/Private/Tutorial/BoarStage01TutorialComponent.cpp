#include "Tutorial/BoarStage01TutorialComponent.h"

#include "REBoarGetch.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "Core/BoarFacilityGameMode.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "Gadget/GadgetDataAsset.h"
#include "Item/HealPickup.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Save/BoarSaveGame.h"
#include "Stage/StageConfig.h"
#include "TimerManager.h"
#include "Tutorial/BoarTutorialComponent.h"

UBoarStage01TutorialComponent::UBoarStage01TutorialComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ABoarPlayerController* UBoarStage01TutorialComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

UBoarTutorialComponent* UBoarStage01TutorialComponent::GetTutorial() const
{
	const ABoarPlayerController* PC = GetController();
	return PC ? PC->Tutorial.Get() : nullptr;
}

UBoarGameInstance* UBoarStage01TutorialComponent::GetBoarGameInstance() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameInstance<UBoarGameInstance>() : nullptr;
}

UGadgetComponent* UBoarStage01TutorialComponent::GetGadgets() const
{
	const ABoarPlayerController* PC = GetController();
	const auto* Character = PC ? Cast<ABoarPlayerCharacter>(PC->GetPawn()) : nullptr;
	return Character ? Character->GetGadgetComponent() : nullptr;
}

bool UBoarStage01TutorialComponent::IsAcknowledged(FName TutorialId) const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && Instance->IsTutorialAcknowledged(TutorialId);
}

bool UBoarStage01TutorialComponent::HasGadgetInSlots(const UGadgetComponent* Gadgets) const
{
	if (!Gadgets || NetGadgetId.IsNone())
		return false;

	for (int32 Index = 0; Index < UGadgetComponent::GetGadgetSlotCount(); ++Index)
	{
		const TSubclassOf<AGadgetBase> Class = Gadgets->GetGadgetSlotClass(Index);
		const UGadgetDataAsset* Definition = Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
		if (Definition && Definition->GadgetId == NetGadgetId)
			return true;
	}

	return false;
}

bool UBoarStage01TutorialComponent::IsNetEquipped() const
{
	return HasGadgetInSlots(GetGadgets());
}

bool UBoarStage01TutorialComponent::IsNetEquippedAndSaved() const
{
	// 装備の関数の戻り値は「変更できた」だけで保存の証明にならない。保存に成功した進行（Progress）に入っていることを正とする。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	return IsNetEquipped() && Progress && Progress->GadgetLoadout.Contains(NetGadgetId);
}

bool UBoarStage01TutorialComponent::HasSavedClearReward() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	if (!Progress || !Progress->ClearedStageIds.Contains(StageId))
		return false;

	// 報酬IDはStageConfigが正本。説明用に別の「受け取った」印は持たない。
	for (const UStageConfig* Config : UBoarGameInstance::GetStageCatalog(this))
		if (Config && Config->StageId == StageId)
			return !Config->FirstClearRewardSpecialCoinId.IsNone() && Progress->SpecialCoinIds.Contains(Config->FirstClearRewardSpecialCoinId);

	return false;
}

bool UBoarStage01TutorialComponent::IsPauseGuideNeeded() const
{
	// Pauseから装備する説明（EquipNet）を確認済みの古いセーブは、Pauseの開き方を知っているとみなして繰り返さない。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && !Instance->IsTutorialCompleted(BoarStage01Tutorial::OpenPause)
		&& !Instance->IsTutorialAcknowledged(BoarStage01Tutorial::EquipNet);
}

bool UBoarStage01TutorialComponent::IsCoinUsageKnown() const
{
	// 3つの説明はどれも「コインを集めると研究所で新しいガチャメカを解放できる」を伝える。どれかを見ていれば繰り返さない。
	return IsAcknowledged(BoarStage01Tutorial::CoinUsage) || IsAcknowledged(BoarStage01Tutorial::CoinReward)
		|| IsAcknowledged(BoarStage01Tutorial::LabGuide);
}

bool UBoarStage01TutorialComponent::HasUnlockableGadget() const
{
	// 解放できるかは保存済みのコイン数と解放済みIDから決める（今回の挑戦の未保存のコインは含めない）。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const auto* Gadgets = Instance ? Instance->GetSubsystem<UBoarGadgetSubsystem>() : nullptr;
	if (!Gadgets)
		return false;

	for (const TSubclassOf<AGadgetBase>& Class : Gadgets->GetCatalog())
	{
		const UGadgetDataAsset* Definition = Class ? Class.GetDefaultObject()->GetGadgetDefinition() : nullptr;
		if (Definition && Gadgets->CanUnlockGadget(Definition->GadgetId))
			return true;
	}

	return false;
}

bool UBoarStage01TutorialComponent::IsLabGuideAvailable() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	return Progress && Progress->ClearedStageIds.Contains(StageId) && HasUnlockableGadget()
		&& !IsAcknowledged(BoarStage01Tutorial::LabGuide);
}

void UBoarStage01TutorialComponent::BeginPlay()
{
	Super::BeginPlay();

	ABoarPlayerController* PC = GetController();
	UWorld* World = GetWorld();
	if (!PC || !PC->IsLocalController() || !World)
		return;

	// 他のStage・Gadget Lab・図鑑では何もしない。Lobbyではコインの説明だけを扱う。
	ABoarGameMode* Mode = World->GetAuthGameMode<ABoarGameMode>();
	const UStageConfig* Config = Mode ? Mode->GetStageConfig() : nullptr;
	bStageActive = Config && !StageId.IsNone() && Config->StageId == StageId;

	// Lobbyの判定は施設のときだけ（Stageで復帰先の設定不足を報告させない）。図鑑・Gadget試用の施設は除く。
	const auto* Facility = World->GetAuthGameMode<ABoarFacilityGameMode>();
	if (Facility && !Facility->bArchive && !Facility->bGadgetTest)
	{
		const TSoftObjectPtr<UWorld> Lobby = PC->GetLobbyLevel();
		bLobbyActive = !Lobby.IsNull() && World->GetMapName() == Lobby.ToSoftObjectPath().GetAssetName();
	}

	if (!bStageActive && !bLobbyActive)
		return;

	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		ProgressChangedHandle = Instance->OnProgressChanged.AddUObject(this, &UBoarStage01TutorialComponent::HandleProgressChanged);
		AutoTutorialChangedHandle = Instance->OnAutoTutorialEnabledChanged.AddUObject(this, &UBoarStage01TutorialComponent::HandleAutoTutorialChanged);
	}

	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		PresentationEndedHandle = Tutorial->OnPresentationEnded.AddUObject(this, &UBoarStage01TutorialComponent::HandlePresentationEnded);

	if (bStageActive)
	{
		PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &UBoarStage01TutorialComponent::HandlePossessedPawnChanged);
		BindPawn(PC->GetPawn());

		BoundMode = Mode;
		LastHousedCount = Mode->GetCapturedBoarCount();
		Mode->OnCapturedBoarCountChanged.AddUniqueDynamic(this, &UBoarStage01TutorialComponent::HandleHousedCountChanged);

		for (TActorIterator<ACage> It(World); It; ++It)
			BindCage(*It);

		// フィールドのコインは取得の成立（Runへの記録）で知る。接触・出現・取得の要求だけでは説明しない。
		SpecialCoinRecordedHandle = Mode->OnSpecialCoinRecorded.AddUObject(this, &UBoarStage01TutorialComponent::HandleSpecialCoinRecorded);

		// 回復アイテムは捕獲の処理の中で静的に生成されるため、出す側を変えずにWorldの生成通知で知る。
		ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
			FOnActorSpawned::FDelegate::CreateUObject(this, &UBoarStage01TutorialComponent::HandleActorSpawned));
	}

	// 開始演出の間は表示側が待たせる（演出のスキップ・失敗時の代替経路でも、Playingになれば出る）。
	EvaluateStandingRequests();
}

void UBoarStage01TutorialComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// GameInstanceはLevelをまたいで残るので、破棄されるComponentへの通知を残さない。
	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		Instance->OnProgressChanged.Remove(ProgressChangedHandle);
		Instance->OnAutoTutorialEnabledChanged.Remove(AutoTutorialChangedHandle);
	}

	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->OnPresentationEnded.Remove(PresentationEndedHandle);

	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
		World->GetTimerManager().ClearTimer(ApproachTimer);
		World->GetTimerManager().ClearTimer(CoinUsageTimer);
	}

	if (ABoarGameMode* Mode = BoundMode.Get())
	{
		Mode->OnCapturedBoarCountChanged.RemoveDynamic(this, &UBoarStage01TutorialComponent::HandleHousedCountChanged);
		Mode->OnSpecialCoinRecorded.Remove(SpecialCoinRecordedHandle);
	}
	SpecialCoinRecordedHandle.Reset();

	for (const TPair<TWeakObjectPtr<ACage>, float>& Cage : LastCageHp)
		if (ACage* Bound = Cage.Key.Get())
			Bound->OnHealthChanged.RemoveDynamic(this, &UBoarStage01TutorialComponent::HandleCageHealthChanged);
	LastCageHp.Reset();

	BindPawn(nullptr);
	if (ABoarPlayerController* PC = GetController())
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &UBoarStage01TutorialComponent::HandlePossessedPawnChanged);

	ProgressChangedHandle.Reset();
	AutoTutorialChangedHandle.Reset();
	PresentationEndedHandle.Reset();
	ActorSpawnedHandle.Reset();
	bStageActive = false;
	bLobbyActive = false;
	Super::EndPlay(EndPlayReason);
}

void UBoarStage01TutorialComponent::BindPawn(APawn* Pawn)
{
	if (UGadgetComponent* Old = BoundGadgets.Get())
		Old->OnGadgetLoadoutChanged.RemoveDynamic(this, &UBoarStage01TutorialComponent::HandleLoadoutChanged);
	BoundGadgets.Reset();

	const auto* Character = Cast<ABoarPlayerCharacter>(Pawn);
	UGadgetComponent* Gadgets = Character ? Character->GetGadgetComponent() : nullptr;
	if (!Gadgets)
		return;

	BoundGadgets = Gadgets;
	Gadgets->OnGadgetLoadoutChanged.AddUniqueDynamic(this, &UBoarStage01TutorialComponent::HandleLoadoutChanged);
}

void UBoarStage01TutorialComponent::BindCage(ACage* Cage)
{
	if (!IsValid(Cage) || LastCageHp.Contains(Cage))
		return;

	LastCageHp.Add(Cage, Cage->GetHP());
	Cage->OnHealthChanged.AddUniqueDynamic(this, &UBoarStage01TutorialComponent::HandleCageHealthChanged);
}

void UBoarStage01TutorialComponent::EvaluateStandingRequests()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	if (!Tutorial || !Instance || !Instance->IsAutoTutorialEnabled())
		return;

	TWeakObjectPtr<UBoarStage01TutorialComponent> WeakThis(this);
	if (bLobbyActive)
	{
		// 研究所への案内は、Clearの保存と、保存済みのコインで実際に解放できるガチャメカがそろったときだけ（解放できると誤認させない）。
		// 用途の説明も含むので、案内を出すときは用途の説明を重ねない。Lobby到着演出の間は表示側が待たせる。
		Tutorial->RequestTutorial(BoarStage01Tutorial::LabGuide, FBoarTutorialCondition::CreateWeakLambda(this,
			[WeakThis] { return WeakThis.IsValid() && WeakThis->IsLabGuideAvailable(); }));

		// 解放できるものが無い間は、報酬コインの用途だけを説明する（Clearの確定と報酬コインの保存が両方そろってから）。
		// フィールドで用途の説明を見ていれば繰り返さない。
		Tutorial->RequestTutorial(BoarStage01Tutorial::CoinReward, FBoarTutorialCondition::CreateWeakLambda(this,
			[WeakThis] { return WeakThis.IsValid() && WeakThis->HasSavedClearReward() && !WeakThis->IsCoinUsageKnown()
				&& !WeakThis->IsLabGuideAvailable(); }));
		return;
	}

	if (!bStageActive)
		return;

	if (!IsNetEquippedAndSaved())
	{
		if (IsPauseGuideNeeded())
		{
			// 初見：Pauseの開き方から教える（手元にアミがあっても、保存済みの装備に無ければ装備画面まで案内する）。
			// 実際のPause入力でPause Menuが開いたら完了し、そのまま装備画面の強調へ進む。
			Tutorial->RequestTutorial(BoarStage01Tutorial::OpenPause, FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && !WeakThis->IsNetEquippedAndSaved() && WeakThis->IsPauseGuideNeeded(); }));
		}
		else
		{
			// Pauseの開き方は知っている：すでに手元にアミがあれば「装備しよう」は不要（古いセーブ・既定装備）。
			Tutorial->RequestTutorial(BoarStage01Tutorial::EquipNet, FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && !WeakThis->IsNetEquipped(); }));
		}
		// 装備画面の強調は保存の成功まで続ける。

		// Menu強調はPause・装備画面が開いている間だけ出る（開いていなければ表示待ちのまま、Gameplayを止めない）。
		const FBoarTutorialCondition NeedsSave = FBoarTutorialCondition::CreateWeakLambda(this,
			[WeakThis] { return WeakThis.IsValid() && !WeakThis->IsNetEquippedAndSaved(); });
		Tutorial->RequestTutorial(BoarStage01Tutorial::LoadoutFocus, NeedsSave);
		Tutorial->RequestTutorial(BoarStage01Tutorial::LoadoutFocusNet, NeedsSave);
		// アミを選んで装備先を待つ間だけ、装備できるスロットの一覧が強調対象になる（装備先は固定しない）。
		Tutorial->RequestTutorial(BoarStage01Tutorial::LoadoutFocusSlot, NeedsSave);
	}

	// アミの使い方は装備が手元にそろってから。Pauseを閉じた同じフレームで出し、Gameplayを挟まない（表示側がMenuの閉鎖で再開する）。
	if (IsNetEquipped())
		Tutorial->RequestTutorial(BoarStage01Tutorial::UseNet, FBoarTutorialCondition::CreateWeakLambda(this,
			[WeakThis] { return WeakThis.IsValid() && WeakThis->IsNetEquipped(); }));

	// 操作一覧の案内はアミの使い方の後（前回その直後に終了していた場合も、確認済みから組み立て直す）。
	if (IsAcknowledged(BoarStage01Tutorial::UseNet))
		Tutorial->RequestTutorial(BoarStage01Tutorial::Controls);

	UpdateApproachTimer();
}

void UBoarStage01TutorialComponent::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindPawn(NewPawn);
	EvaluateStandingRequests();
}

void UBoarStage01TutorialComponent::HandleLoadoutChanged()
{
	// 装備が保存まで済んだら装備の説明・強調は役目を終える（条件を満たさなくなった要求として下げる。別の完了印は保存しない）。
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	EvaluateStandingRequests();
}

void UBoarStage01TutorialComponent::HandleProgressChanged()
{
	// 同じ候補の再選択（保存の再試行）は装備の変更通知を出さない。保存の成功通知でも同じ判定をする。
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	EvaluateStandingRequests();
}

void UBoarStage01TutorialComponent::HandleAutoTutorialChanged(bool bEnabled)
{
	// ONへ戻したら今の状況（未装備・近くのイノシシ）だけ評価し直す。過ぎた出来事（捕獲・被弾・出現）は再生しない。
	if (bEnabled)
		EvaluateStandingRequests();
	else
		UpdateApproachTimer();
}

void UBoarStage01TutorialComponent::HandlePresentationEnded(FName TutorialId, int32 PresentationHandle, EBoarTutorialEndReason Reason)
{
	if (Reason != EBoarTutorialEndReason::Finished || TutorialId != BoarStage01Tutorial::UseNet)
		return;

	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RequestTutorial(BoarStage01Tutorial::Controls);
}

void UBoarStage01TutorialComponent::RequestAfterEvent(FName TutorialId, FBoarTutorialCondition Condition)
{
	UWorld* World = GetWorld();
	if (!World || IsAcknowledged(TutorialId))
		return;

	// 通知の途中（命中音・VFX・収容の再集計とClear判定・アクタ生成の最中）で停止を挟まないよう、通知元の処理が終わってから要求する。
	TWeakObjectPtr<UBoarStage01TutorialComponent> WeakThis(this);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [WeakThis, TutorialId, Condition]() mutable
	{
		if (!WeakThis.IsValid() || !WeakThis->bStageActive)
			return;
		if (UBoarTutorialComponent* Tutorial = WeakThis->GetTutorial())
			Tutorial->RequestTutorial(TutorialId, MoveTemp(Condition));
	}));
}

void UBoarStage01TutorialComponent::HandleHousedCountChanged(int32 Current, int32 Target)
{
	// 檻の破壊・解放で減る通知もある。増えたとき（収容の確定）だけが捕獲の成功。
	const bool bIncreased = Current > LastHousedCount;
	LastHousedCount = Current;
	if (!bIncreased)
		return;

	bCaptureSucceeded = true;
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	UpdateApproachTimer();
	RequestHousedCapture();
}

void UBoarStage01TutorialComponent::RequestHousedCapture()
{
	// 収容は捕獲演出の後に確定する。演出・HitStop・カメラが残る間は表示側が待たせ、複数同時の捕獲でも同じIDは1件だけ積まれる。
	RequestAfterEvent(BoarStage01Tutorial::FirstCapture, FBoarTutorialCondition());
}

void UBoarStage01TutorialComponent::HandleCageHealthChanged(float CurrentHp, float MaxHp)
{
	// 通知は檻を名乗らないので、記録と比べて減った檻を探す。回復・再出現（満タンへ戻す）・初期化は増加なので数えない。
	for (TPair<TWeakObjectPtr<ACage>, float>& Entry : LastCageHp)
	{
		ACage* Cage = Entry.Key.Get();
		if (!Cage)
			continue;

		const float Previous = Entry.Value;
		Entry.Value = Cage->GetHP();
		if (Entry.Value < Previous)
			RequestCageDamage(Cage);
	}
}

void UBoarStage01TutorialComponent::RequestCageDamage(TWeakObjectPtr<ACage> Cage)
{
	// 最初の被弾で出す（破壊まで待たない）。命中音・警告音・衝撃波は檻側がこの通知の後に出すため、次のTickで要求する。
	RequestAfterEvent(BoarStage01Tutorial::CageDamage, FBoarTutorialCondition::CreateWeakLambda(this,
		[Cage] { return Cage.IsValid(); }));
}

void UBoarStage01TutorialComponent::HandleActorSpawned(AActor* Actor)
{
	if (auto* Pickup = Cast<AHealPickup>(Actor))
		RequestHealPickup(Pickup);
	else if (auto* Cage = Cast<ACage>(Actor))
		BindCage(Cage);
}

void UBoarStage01TutorialComponent::RequestHealPickup(TWeakObjectPtr<AHealPickup> Pickup)
{
	// 出現に成功したアイテムだけ。表示待ちの間に拾われた・消えたら、その説明は取り下げる。
	RequestAfterEvent(BoarStage01Tutorial::HealPickup, FBoarTutorialCondition::CreateWeakLambda(this,
		[Pickup] { return Pickup.IsValid() && !Pickup->IsPickupCollected(); }));
}

void UBoarStage01TutorialComponent::HandleSpecialCoinRecorded(FName CoinId)
{
	UWorld* World = GetWorld();
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	if (!World || !bStageActive || !Instance || !Instance->IsAutoTutorialEnabled() || IsCoinUsageKnown())
		return;

	// 取得の発光・SE・数の表示を先に見せる。2枚目を続けて拾っても要求は1回（同じIDは多重に積まれない）。
	FTimerManager& Timers = World->GetTimerManager();
	if (Timers.IsTimerActive(CoinUsageTimer))
		return;

	if (CoinUsageDelay > 0.f)
		Timers.SetTimer(CoinUsageTimer, this, &UBoarStage01TutorialComponent::RequestCoinUsage, CoinUsageDelay, false);
	else
		CoinUsageTimer = Timers.SetTimerForNextTick(this, &UBoarStage01TutorialComponent::RequestCoinUsage);
}

void UBoarStage01TutorialComponent::RequestCoinUsage()
{
	// 取得は今回の挑戦の記録で、まだ保存されていない。説明の確認済みはコインの保存と別に記録する（未確定のコインを保存しない）。
	if (!bStageActive || IsCoinUsageKnown())
		return;
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RequestTutorial(BoarStage01Tutorial::CoinUsage);
}

void UBoarStage01TutorialComponent::UpdateApproachTimer()
{
	UWorld* World = GetWorld();
	if (!World)
		return;

	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bNeeded = bStageActive && !bCaptureSucceeded && Instance && Instance->IsAutoTutorialEnabled()
		&& !IsAcknowledged(BoarStage01Tutorial::ApproachBoar) && !IsAcknowledged(BoarStage01Tutorial::FirstCapture);

	FTimerManager& Timers = World->GetTimerManager();
	if (bNeeded && !Timers.IsTimerActive(ApproachTimer))
		Timers.SetTimer(ApproachTimer, this, &UBoarStage01TutorialComponent::CheckApproach, ApproachCheckInterval, true);
	else if (!bNeeded)
		Timers.ClearTimer(ApproachTimer);
}

bool UBoarStage01TutorialComponent::IsApproachTarget(const ABoarBase* Boar, float MaxDistance) const
{
	const ABoarPlayerController* PC = GetController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	return Pawn && IsValid(Boar) && !Boar->IsCaptured()
		&& FVector::DistSquared(Boar->GetActorLocation(), Pawn->GetActorLocation()) <= FMath::Square(MaxDistance);
}

void UBoarStage01TutorialComponent::CheckApproach()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	UWorld* World = GetWorld();
	UpdateApproachTimer();
	if (!Tutorial || !World || !ApproachTimer.IsValid() || !IsNetEquipped())
		return;

	// 表示中・表示待ちなら重ねて探さない（近くに何体いても1回）。
	if (Tutorial->GetActiveTutorialId() == BoarStage01Tutorial::ApproachBoar
		|| Tutorial->GetQueuedTutorialIds().Contains(BoarStage01Tutorial::ApproachBoar))
		return;

	for (TActorIterator<ABoarBase> It(World); It; ++It)
	{
		if (!IsApproachTarget(*It, ApproachDistance))
			continue;

		// 対象が捕獲された・消えた・離れた・別の個体で捕獲が成功したら取り下げ、次の確認で別の個体を探し直す。
		TWeakObjectPtr<ABoarBase> Target(*It);
		TWeakObjectPtr<UBoarStage01TutorialComponent> WeakThis(this);
		Tutorial->RequestTutorial(BoarStage01Tutorial::ApproachBoar, FBoarTutorialCondition::CreateWeakLambda(this, [WeakThis, Target]
		{
			return WeakThis.IsValid() && !WeakThis->bCaptureSucceeded && WeakThis->IsNetEquipped()
				&& WeakThis->IsApproachTarget(Target.Get(), WeakThis->ApproachDistance * WeakThis->ApproachKeepDistanceScale);
		}));
		return;
	}
}
