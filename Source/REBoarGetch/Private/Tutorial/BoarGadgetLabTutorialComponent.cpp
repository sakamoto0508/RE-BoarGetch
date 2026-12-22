#include "Tutorial/BoarGadgetLabTutorialComponent.h"

#include "REBoarGetch.h"
#include "Boar/BoarBase.h"
#include "Core/BoarFacilityGameMode.h"
#include "Core/BoarGadgetTrialGameMode.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/BoarRadarGadget.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "Gadget/GadgetDataAsset.h"
#include "Components/BoxComponent.h"
#include "Interaction/BoarInteractable.h"
#include "Misc/PackageName.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Save/BoarSaveGame.h"
#include "Stage/BoarLevelDestination.h"
#include "Stage/HubPortal.h"
#include "Stage/NetPracticeBoar.h"
#include "Stage/StageConfig.h"
#include "Tutorial/BoarTutorialCatalog.h"
#include "Tutorial/BoarTutorialPresenterComponent.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Gameplay/BoarHUDPresenterComponent.h"
#include "TimerManager.h"
#include "UObject/Package.h"

UBoarGadgetLabTutorialComponent::UBoarGadgetLabTutorialComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ABoarPlayerController* UBoarGadgetLabTutorialComponent::GetController() const
{
	return Cast<ABoarPlayerController>(GetOwner());
}

UBoarTutorialComponent* UBoarGadgetLabTutorialComponent::GetTutorial() const
{
	const ABoarPlayerController* PC = GetController();
	return PC ? PC->Tutorial.Get() : nullptr;
}

UBoarGameInstance* UBoarGadgetLabTutorialComponent::GetBoarGameInstance() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameInstance<UBoarGameInstance>() : nullptr;
}

UBoarGadgetSubsystem* UBoarGadgetLabTutorialComponent::GetGadgetSubsystem() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance ? Instance->GetSubsystem<UBoarGadgetSubsystem>() : nullptr;
}

UGadgetComponent* UBoarGadgetLabTutorialComponent::GetGadgets() const
{
	const ABoarPlayerController* PC = GetController();
	const auto* Character = PC ? Cast<ABoarPlayerCharacter>(PC->GetPawn()) : nullptr;
	return Character ? Character->GetGadgetComponent() : nullptr;
}

bool UBoarGadgetLabTutorialComponent::IsAcknowledged(FName TutorialId) const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && Instance->IsTutorialAcknowledged(TutorialId);
}

bool UBoarGadgetLabTutorialComponent::IsCompleted(FName TutorialId) const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && Instance->IsTutorialCompleted(TutorialId);
}

FName UBoarGadgetLabTutorialComponent::GetGadgetId(const AGadgetBase* Gadget)
{
	const UGadgetDataAsset* Definition = Gadget ? Gadget->GetGadgetDefinition() : nullptr;
	return Definition ? Definition->GadgetId : NAME_None;
}

FName UBoarGadgetLabTutorialComponent::GetGadgetId(TSubclassOf<AGadgetBase> Class)
{
	return Class ? GetGadgetId(Class.GetDefaultObject()) : NAME_None;
}

bool UBoarGadgetLabTutorialComponent::IsWorldLevel(const TSoftObjectPtr<UWorld>& Level) const
{
	const UWorld* World = GetWorld();
	return World && UBoarTutorialComponent::IsLevelPackage(World->GetOutermost()->GetName(), Level);
}

FName UBoarGadgetLabTutorialComponent::GetRequestedLoadoutMode() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	if (!Instance || !Instance->IsAutoTutorialEnabled() || !bLabActive)
		return NAME_None;

	// EvaluateStandingRequestsの要求と同じ順・同じ条件。開いたタブの案内（項目の強調）がそのまま出る。
	if (NeedsRadarUnlock())
		return BoarTutorialFocusTarget::LabModeUnlock;
	if (NeedsRadarEquip())
		return BoarTutorialFocusTarget::LabModeEquip;
	if (NeedsRadarTestSelection())
		return BoarTutorialFocusTarget::LabModeTest;
	return NAME_None;
}

bool UBoarGadgetLabTutorialComponent::NeedsRadarUnlock() const
{
	// 解放できるかは保存済みのギアチップ数と解放済みIDから決める（未保存の取得は含めない）。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem();
	return Instance && Gadgets && !RadarGadgetId.IsNone() && !Instance->IsGadgetUnlocked(RadarGadgetId)
		&& Gadgets->CanUnlockGadget(RadarGadgetId);
}

bool UBoarGadgetLabTutorialComponent::NeedsRadarEquip() const
{
	// 装備の関数の戻り値は「変更できた」だけで保存の証明にならない。保存に成功した進行に入っていることを正とする。
	// 一度装備した後に外した・試用まで済んだ場合は、本人の選択なので装備の案内へ戻らない。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && Instance->IsGadgetUnlocked(RadarGadgetId) && !IsRadarInSavedLoadout()
		&& !IsCompleted(BoarGadgetLabTutorial::RadarEquipped) && !IsRadarTrialCompleted();
}

bool UBoarGadgetLabTutorialComponent::IsRadarInSavedLoadout() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	return Progress && !RadarGadgetId.IsNone() && Progress->GadgetLoadout.Contains(RadarGadgetId);
}

void UBoarGadgetLabTutorialComponent::RecordRadarEquipped()
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bInLoadout = IsRadarInSavedLoadout();
	const bool bChanged = bInLoadout != bLastRadarInLoadout;
	bLastRadarInLoadout = bInLoadout;

	// 装備した・外した（＝装備していた）保存の直後だけ記録する。読み込んだだけの古いセーブは書き換えない。
	// 進行の初期化で装備が消えたときは、レーダーも未解放に戻っているので記録しない。
	if (bChanged && Instance && Instance->IsGadgetUnlocked(RadarGadgetId) && !IsCompleted(BoarGadgetLabTutorial::RadarEquipped))
		if (UBoarTutorialComponent* Tutorial = GetTutorial())
			Tutorial->ReportPracticeCompleted(BoarGadgetLabTutorial::RadarEquipped);
}

FBoarObjectiveGuideState UBoarGadgetLabTutorialComponent::GetObjectiveGuideState() const
{
	FBoarObjectiveGuideState State;
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarSaveGame* Progress = Instance ? Instance->GetProgress() : nullptr;
	if (!Progress)
		return State;

	State.bFirstStageCleared = Progress->ClearedStageIds.Contains(FirstStageId);
	for (const UStageConfig* Config : UBoarGameInstance::GetStageCatalog(this))
		if (Config && !FirstStageId.IsNone() && Config->UnlockCondition.RequiredClearedStageId == FirstStageId)
			State.bNextStageReached |= Progress->ClearedStageIds.Contains(Config->StageId) || Progress->LastAttemptedStageId == Config->StageId;

	const UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem();
	State.bRadarAvailable = Gadgets && Gadgets->FindGadgetClass(RadarGadgetId);
	State.bRadarUnlocked = Instance->IsGadgetUnlocked(RadarGadgetId);
	State.bRadarUnlockable = NeedsRadarUnlock();
	State.bInGadgetLab = bLabActive;
	State.bRadarEquipDone = IsRadarInSavedLoadout() || IsCompleted(BoarGadgetLabTutorial::RadarEquipped);
	State.bRadarTestSelected = IsRadarTestSelected();
	State.bRadarTrialCompleted = IsRadarTrialCompleted();
	return State;
}

void UBoarGadgetLabTutorialComponent::RefreshObjectiveGuide()
{
	// 目的を出すのはLobbyとGadget Labだけ。図鑑・Test LevelのHUDには触れない。
	ABoarPlayerController* PC = GetController();
	if (!PC || !PC->HUDPresenter || bObjectiveHeld || (!bLobbyActive && !bLabActive))
		return;

	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const UBoarTutorialComponent* Tutorial = GetTutorial();
	const UBoarTutorialCatalog* Catalog = Tutorial ? Tutorial->GetCatalog() : nullptr;
	ObjectiveGuide = Instance && Instance->IsAutoTutorialEnabled()
		? BoarObjectiveGuide::Evaluate(GetObjectiveGuideState()) : EBoarObjectiveGuide::None;

	const FBoarObjectiveGuideText* Text = Catalog ? Catalog->FindObjectiveGuide(ObjectiveGuide) : nullptr;
	if (!Text)
	{
		PC->HUDPresenter->SetObjective(FText::GetEmpty(), FText::GetEmpty());
		return;
	}

	// 必要数はガジェットの定義、所持数は保存済みのギアチップが正本。
	const UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem();
	const TSubclassOf<AGadgetBase> RadarClass = Gadgets ? Gadgets->FindGadgetClass(RadarGadgetId) : nullptr;
	const UGadgetDataAsset* Definition = RadarClass ? RadarClass.GetDefaultObject()->GetGadgetDefinition() : nullptr;
	FFormatNamedArguments Args;
	Args.Add(TEXT("Current"), Gadgets ? Gadgets->GetSpecialCoinCount() : 0);
	Args.Add(TEXT("Required"), Definition ? FMath::Max(0, Definition->RequiredSpecialCoinCount) : 0);
	PC->HUDPresenter->SetObjective(Text->Title, FText::Format(Text->Hint, Args));
}

void UBoarGadgetLabTutorialComponent::ReleaseObjectiveGuide()
{
	if (!bObjectiveHeld)
		return;
	bObjectiveHeld = false;
	RefreshObjectiveGuide();
}

bool UBoarGadgetLabTutorialComponent::IsRadarTestSelected() const
{
	const UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem();
	return Gadgets && !RadarGadgetId.IsNone() && Gadgets->GetSelectedTestGadget() == RadarGadgetId;
}

bool UBoarGadgetLabTutorialComponent::IsRadarTrialCompleted() const
{
	return IsCompleted(TrialCompletedId);
}

bool UBoarGadgetLabTutorialComponent::NeedsRadarTestSelection() const
{
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	return Instance && Instance->IsGadgetUnlocked(RadarGadgetId) && !IsRadarTestSelected() && !IsRadarTrialCompleted();
}

bool UBoarGadgetLabTutorialComponent::IsNearInteractable() const
{
	const ABoarPlayerController* PC = GetController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || PC->IsLevelTransitionRequested())
		return false;

	// Interactの候補選びと同じく、重なっている施設のうち今受け付ける対象だけを数える。Portalは操作範囲（Trigger）の中だけ。
	TArray<AActor*> Nearby;
	Pawn->GetOverlappingActors(Nearby);
	for (const AActor* Actor : Nearby)
	{
		const auto* Candidate = IsValid(Actor) ? Cast<IBoarInteractable>(Actor) : nullptr;
		if (!Candidate || !Candidate->CanInteract(PC))
			continue;

		const auto* Portal = Cast<AHubPortal>(Actor);
		if (!Portal || (Portal->Trigger && Portal->Trigger->IsOverlappingActor(Pawn)))
			return true;
	}
	return false;
}

bool UBoarGadgetLabTutorialComponent::IsRadarNearBoar(float MaxDistance) const
{
	const UGadgetComponent* Gadgets = GetGadgets();
	const ABoarPlayerController* PC = GetController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const UWorld* World = GetWorld();
	if (!Gadgets || !Pawn || !World || GetGadgetId(Gadgets->GetCurrentGadget()) != RadarGadgetId)
		return false;

	// 練習用Dummyは試用の捕獲対象ではないので数えない。
	for (TActorIterator<ABoarBase> It(World); It; ++It)
		if (IsValid(*It) && !It->IsCaptured() && !It->IsA<ANetPracticeBoar>()
			&& FVector::DistSquared(It->GetActorLocation(), Pawn->GetActorLocation()) <= FMath::Square(MaxDistance))
			return true;

	return false;
}

ABoarGadgetTrialGameMode* UBoarGadgetLabTutorialComponent::GetTrialMode() const
{
	return bRadarTestActive ? BoundTrialMode.Get() : nullptr;
}

void UBoarGadgetLabTutorialComponent::BeginPlay()
{
	Super::BeginPlay();

	ABoarPlayerController* PC = GetController();
	UWorld* World = GetWorld();
	if (!PC || !PC->IsLocalController() || !World)
		return;

	// 装備の変化はPauseからStage中にも起きるので、進行の通知だけはどのLevelでも受ける（装備した事実の記録のため）。
	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		bLastRadarUnlocked = Instance->IsGadgetUnlocked(RadarGadgetId);
		bLastRadarInLoadout = IsRadarInSavedLoadout();
		ProgressChangedHandle = Instance->OnProgressChanged.AddUObject(this, &UBoarGadgetLabTutorialComponent::HandleProgressChanged);
	}

	// Stage・Titleでは説明を扱わない。Lobbyと、施設のうちGadget Lab・レーダーを一時装備するTest Levelを見分ける。
	// Lobbyは施設用のGameModeを使わないので、GameModeの型ではなくLevelで判定する。
	const auto* Facility = World->GetAuthGameMode<ABoarFacilityGameMode>();
	bLobbyActive = PC->IsInLobbyLevel();
	if (!Facility && !bLobbyActive)
		return;

	bFacilityActive = true;
	const TSoftObjectPtr<UWorld> LabLevel = GadgetLabDestination ? GadgetLabDestination->Level : TSoftObjectPtr<UWorld>();
	if (!GadgetLabDestination)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] %s: GadgetLabDestination が未設定のため、Gadget Labの説明と研究所入口の目印を扱いません。"),
			*GetNameSafe(GetOwner()));

	bLabActive = !bLobbyActive && Facility && !Facility->bArchive && !Facility->bGadgetTest && IsWorldLevel(LabLevel);

	if (auto* Trial = World->GetAuthGameMode<ABoarGadgetTrialGameMode>())
	{
		// 一時装備にレーダーを含む試用施設だけを、レーダーの試用として扱う（アミ単体の試用施設では説明しない）。
		for (const TSubclassOf<AGadgetBase>& Class : Trial->TestGadgetSlots)
			bRadarTestActive |= !RadarGadgetId.IsNone() && GetGadgetId(Class) == RadarGadgetId;
		if (bRadarTestActive)
		{
			BoundTrialMode = Trial;
			TrialCompletedHandle = Trial->OnTrialCompleted.AddUObject(this, &UBoarGadgetLabTutorialComponent::HandleTrialCompleted);
		}
	}

	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		AutoTutorialChangedHandle = Instance->OnAutoTutorialEnabledChanged.AddUObject(this, &UBoarGadgetLabTutorialComponent::HandleAutoTutorialChanged);
	}

	if (UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem())
		Gadgets->OnTestGadgetChanged.AddUniqueDynamic(this, &UBoarGadgetLabTutorialComponent::HandleTestGadgetChanged);

	// Interactの受理は施設をまたいで1回覚えれば十分（先にLobby・図鑑で操作した場合はLabで繰り返さない）。
	InteractionAcceptedHandle = PC->OnFacilityInteractionAccepted.AddUObject(this, &UBoarGadgetLabTutorialComponent::HandleFacilityInteractionAccepted);

	PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePossessedPawnChanged);
	BindPawn(PC->GetPawn());

	RefreshLabEntranceGuide();
	RefreshObjectiveGuide();
	// 到着演出の間は表示側が待たせる（演出のスキップ・失敗時の代替経路でも、操作できるようになれば出る）。
	EvaluateStandingRequests();
}

void UBoarGadgetLabTutorialComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// GameInstance・Subsystemは Levelをまたいで残るので、破棄されるComponentへの通知を残さない。
	if (UBoarGameInstance* Instance = GetBoarGameInstance())
	{
		Instance->OnProgressChanged.Remove(ProgressChangedHandle);
		Instance->OnAutoTutorialEnabledChanged.Remove(AutoTutorialChangedHandle);
	}

	if (UBoarGadgetSubsystem* Gadgets = GetGadgetSubsystem())
		Gadgets->OnTestGadgetChanged.RemoveDynamic(this, &UBoarGadgetLabTutorialComponent::HandleTestGadgetChanged);

	if (ABoarGadgetTrialGameMode* Trial = BoundTrialMode.Get())
		Trial->OnTrialCompleted.Remove(TrialCompletedHandle);

	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(ApproachTimer);

	BindPawn(nullptr);
	if (ABoarPlayerController* PC = GetController())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePossessedPawnChanged);
		PC->OnFacilityInteractionAccepted.Remove(InteractionAcceptedHandle);
		// Levelを移る・終了するときに、破棄される施設を指したまま残さない。
		if (PC->HUDPresenter)
			PC->HUDPresenter->SetDestinationMarker(nullptr, FText::GetEmpty());
	}

	ProgressChangedHandle.Reset();
	AutoTutorialChangedHandle.Reset();
	InteractionAcceptedHandle.Reset();
	TrialCompletedHandle.Reset();
	BoundTrialMode.Reset();
	bLobbyActive = bLabActive = bRadarTestActive = bFacilityActive = false;
	Super::EndPlay(EndPlayReason);
}

void UBoarGadgetLabTutorialComponent::BindPawn(APawn* Pawn)
{
	if (APawn* Old = BoundPawn.Get())
	{
		Old->OnActorBeginOverlap.RemoveDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePawnBeginOverlap);
		Old->OnActorEndOverlap.RemoveDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePawnEndOverlap);
	}
	if (UGadgetComponent* OldGadgets = BoundGadgets.Get())
		OldGadgets->OnCurrentGadgetChanged.Remove(CurrentGadgetChangedHandle);
	BoundPawn.Reset();
	BoundGadgets.Reset();
	CurrentGadgetChangedHandle.Reset();
	BindRadar(nullptr);

	if (!Pawn || !bFacilityActive)
		return;

	// Interactの対象へ近づいた・離れたことは、Pawnの重なりの通知で知る（毎フレームの走査をしない）。
	BoundPawn = Pawn;
	Pawn->OnActorBeginOverlap.AddUniqueDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePawnBeginOverlap);
	Pawn->OnActorEndOverlap.AddUniqueDynamic(this, &UBoarGadgetLabTutorialComponent::HandlePawnEndOverlap);

	if (!bRadarTestActive)
		return;

	const auto* Character = Cast<ABoarPlayerCharacter>(Pawn);
	UGadgetComponent* Gadgets = Character ? Character->GetGadgetComponent() : nullptr;
	if (!Gadgets)
		return;

	BoundGadgets = Gadgets;
	CurrentGadgetChangedHandle = Gadgets->OnCurrentGadgetChanged.AddUObject(this, &UBoarGadgetLabTutorialComponent::HandleCurrentGadgetChanged);
	BindRadar(Gadgets->GetCurrentGadget());
}

void UBoarGadgetLabTutorialComponent::BindRadar(AGadgetBase* Gadget)
{
	if (auto* Old = Cast<ABoarRadarGadget>(BoundRadar.Get()))
		Old->OnRadarActiveChanged.RemoveDynamic(this, &UBoarGadgetLabTutorialComponent::HandleRadarActiveChanged);
	BoundRadar.Reset();

	// Holdの成立はレーダー自身の通知で知る。入力・音・HUDの処理には割り込まない。
	if (auto* Radar = Cast<ABoarRadarGadget>(Gadget))
	{
		BoundRadar = Radar;
		Radar->OnRadarActiveChanged.AddUniqueDynamic(this, &UBoarGadgetLabTutorialComponent::HandleRadarActiveChanged);
	}
}

void UBoarGadgetLabTutorialComponent::EvaluateStandingRequests()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	if (!Tutorial || !Instance || !Instance->IsAutoTutorialEnabled() || !bFacilityActive)
	{
		UpdateApproachTimer();
		return;
	}

	TWeakObjectPtr<UBoarGadgetLabTutorialComponent> WeakThis(this);

	// どの施設でも、Interactできる対象の範囲に入っている間だけ操作ガイドを出す（実際のInteractの受理で完了）。
	if (!IsCompleted(BoarGadgetLabTutorial::Interact) && IsNearInteractable())
		Tutorial->RequestTutorial(BoarGadgetLabTutorial::Interact, FBoarTutorialCondition::CreateWeakLambda(this,
			[WeakThis] { return WeakThis.IsValid() && WeakThis->IsNearInteractable(); }));

	if (bLabActive)
	{
		Tutorial->RequestTutorial(BoarGadgetLabTutorial::LabEnter);

		// 解放 → 装備 → Test対象の選択の順に、保存済みの進行とRuntimeのTest対象から必要なものだけを要求する。
		// Menu強調は装備画面が開いていて対象の項目がある間だけ出る（開くまでは表示待ちのまま、Gameplayを止めない）。
		// 同じ画面に複数の対象があるときは優先度（解放 > 装備 > Test対象）で1つだけ出る。
		if (NeedsRadarUnlock())
		{
			const FBoarTutorialCondition NeedsUnlock = FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && WeakThis->NeedsRadarUnlock(); });
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::UnlockMode, NeedsUnlock);
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::UnlockRadar, NeedsUnlock);
		}

		// 空きSlotが無くても自動では置き換えない。どれを外すかはプレイヤーが決める（強調はSlot一覧全体）。
		if (NeedsRadarEquip())
		{
			const FBoarTutorialCondition NeedsEquip = FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && WeakThis->NeedsRadarEquip(); });
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::EquipMode, NeedsEquip);
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::EquipRadar, NeedsEquip);
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::EquipRadarSlot, NeedsEquip);
		}

		if (NeedsRadarTestSelection())
		{
			const FBoarTutorialCondition NeedsSelection = FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && WeakThis->NeedsRadarTestSelection(); });
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::TestMode, NeedsSelection);
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::SelectRadarTest, NeedsSelection);
		}

		// Test対象に選んだら、開いたTest Portalへ向かうよう伝える。装備画面を閉じてGameplayに戻ってから出る。
		if (IsRadarTestSelected() && !IsRadarTrialCompleted())
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::TestPortal, FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && WeakThis->IsRadarTestSelected() && !WeakThis->IsRadarTrialCompleted(); }));
	}

	if (bRadarTestActive)
	{
		// 入場時の使い方。転送演出が終わって操作できるようになってから表示側が出す（停止型・確認で閉じる）。
		const ABoarGadgetTrialGameMode* Trial = GetTrialMode();
		if (Trial && !Trial->IsTrialCompleted())
			Tutorial->RequestTutorial(BoarGadgetLabTutorial::UseRadar, FBoarTutorialCondition::CreateWeakLambda(this,
				[WeakThis] { return WeakThis.IsValid() && WeakThis->GetTrialMode() && !WeakThis->GetTrialMode()->IsTrialCompleted(); }));
	}

	UpdateApproachTimer();
}

void UBoarGadgetLabTutorialComponent::RefreshLabEntranceGuide()
{
	UWorld* World = GetWorld();
	if (!bLobbyActive || !World || !GadgetLabDestination)
		return;

	// 左上の目的が研究所を指す間だけ、入口の床の目印と画面のマーカーを出す（判定を二重に持たない）。解放の保存・Tutorial OFFで消す。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bGuide = Instance && Instance->IsAutoTutorialEnabled()
		&& BoarObjectiveGuide::Evaluate(GetObjectiveGuideState()) == EBoarObjectiveGuide::GoToGadgetLab;
	const AHubPortal* Entrance = nullptr;
	const FString LabName = GadgetLabDestination->Level.ToSoftObjectPath().GetAssetName();
	for (TActorIterator<AHubPortal> It(World); It; ++It)
		if (!LabName.IsEmpty() && It->GetTravelDestination().ToSoftObjectPath().GetAssetName() == LabName)
		{
			It->SetGuideHighlighted(bGuide);
			if (!Entrance)
				Entrance = *It;
		}

	ABoarPlayerController* PC = GetController();
	if (!PC || !PC->HUDPresenter)
		return;

	const bool bShowMarker = bGuide && Entrance;
	if (bGuide && !Entrance)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[Tutorial] 研究所へ遷移するPortalがLobbyに見つからないため、目的地マーカーを出せません。"));
	PC->HUDPresenter->SetDestinationMarker(bShowMarker ? Entrance->GetGuideMarkerAnchor() : nullptr,
		bShowMarker ? Entrance->GuideMarkerLabel : FText::GetEmpty());
}

void UBoarGadgetLabTutorialComponent::UpdateApproachTimer()
{
	UWorld* World = GetWorld();
	if (!World)
		return;

	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const ABoarGadgetTrialGameMode* Trial = GetTrialMode();
	const bool bNeeded = Trial && !Trial->IsTrialCompleted() && Instance && Instance->IsAutoTutorialEnabled()
		&& !IsCompleted(BoarGadgetLabTutorial::SwitchToNet);

	FTimerManager& Timers = World->GetTimerManager();
	if (bNeeded && !Timers.IsTimerActive(ApproachTimer))
		Timers.SetTimer(ApproachTimer, this, &UBoarGadgetLabTutorialComponent::CheckApproach, ApproachCheckInterval, true);
	else if (!bNeeded)
		Timers.ClearTimer(ApproachTimer);
}

void UBoarGadgetLabTutorialComponent::CheckApproach()
{
	UBoarTutorialComponent* Tutorial = GetTutorial();
	UpdateApproachTimer();
	if (!Tutorial || !ApproachTimer.IsValid())
		return;

	// 表示中・表示待ちなら重ねて探さない。レーダーを持っていて、実際に捕獲できるイノシシの近くにいるときだけ案内する。
	if (Tutorial->GetActiveTutorialId() == BoarGadgetLabTutorial::SwitchToNet
		|| Tutorial->GetQueuedTutorialIds().Contains(BoarGadgetLabTutorial::SwitchToNet)
		|| !IsRadarNearBoar(SwitchToNetDistance))
		return;

	TWeakObjectPtr<UBoarGadgetLabTutorialComponent> WeakThis(this);
	Tutorial->RequestTutorial(BoarGadgetLabTutorial::SwitchToNet, FBoarTutorialCondition::CreateWeakLambda(this, [WeakThis]
	{
		return WeakThis.IsValid() && WeakThis->GetTrialMode() && !WeakThis->GetTrialMode()->IsTrialCompleted()
			&& WeakThis->IsRadarNearBoar(WeakThis->SwitchToNetDistance * WeakThis->SwitchToNetKeepDistanceScale);
	}));
}

void UBoarGadgetLabTutorialComponent::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindPawn(NewPawn);
	EvaluateStandingRequests();
}

void UBoarGadgetLabTutorialComponent::HandlePawnBeginOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	if (Cast<IBoarInteractable>(OtherActor))
		EvaluateStandingRequests();
}

void UBoarGadgetLabTutorialComponent::HandlePawnEndOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	// 離れたら操作ガイドを下げる（条件を満たさなくなった要求として取り除く。完了にはしない）。
	if (Cast<IBoarInteractable>(OtherActor))
		if (UBoarTutorialComponent* Tutorial = GetTutorial())
			Tutorial->RevalidateRequests();
}

void UBoarGadgetLabTutorialComponent::HandleFacilityInteractionAccepted()
{
	// 実際のInteractの受理が完了の条件。表示中でなくても記録し、以降どの施設でも初回の補足を出さない。
	if (IsCompleted(BoarGadgetLabTutorial::Interact))
		return;
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->ReportPracticeCompleted(BoarGadgetLabTutorial::Interact);
}

void UBoarGadgetLabTutorialComponent::HandleTestGadgetChanged()
{
	// Test対象はRuntime状態。選択の成立で選択の強調を下げ、Test Portalの案内へ進める。
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	RefreshObjectiveGuide();
	EvaluateStandingRequests();
}

void UBoarGadgetLabTutorialComponent::HandleProgressChanged()
{
	RecordRadarEquipped();
	if (!bFacilityActive)
		return;

	// 解放した瞬間は、続けて出る解放演出を閉じるまで左上の目的を進めない（保存成功 → 演出 → 次の目的の順）。
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	const bool bUnlocked = Instance && Instance->IsGadgetUnlocked(RadarGadgetId);
	const ABoarPlayerController* PC = GetController();
	if (bUnlocked && !bLastRadarUnlocked && PC && PC->GetUIFlow() && PC->GetUIFlow()->HasOpenMenu())
		bObjectiveHeld = true;
	bLastRadarUnlocked = bUnlocked;

	// 解放・装備は保存の成功（進行の公開）で次の段階へ進む。押しただけ・保存失敗では進めない。
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	RefreshLabEntranceGuide();
	RefreshObjectiveGuide();
	EvaluateStandingRequests();
}

void UBoarGadgetLabTutorialComponent::HandleAutoTutorialChanged(bool bEnabled)
{
	// ONへ戻したら今の状況だけ評価し直す。過ぎた出来事（Holdの成立）は再生しない。表示中・表示待ちの破棄はTutorialComponentが行う。
	RefreshLabEntranceGuide();
	RefreshObjectiveGuide();
	if (bEnabled)
		EvaluateStandingRequests();
	else
		UpdateApproachTimer();
}

void UBoarGadgetLabTutorialComponent::HandleRadarActiveChanged(bool bActive)
{
	const ABoarGadgetTrialGameMode* Trial = GetTrialMode();
	const UBoarGameInstance* Instance = GetBoarGameInstance();
	UBoarTutorialComponent* Tutorial = GetTutorial();
	if (!bActive || !Trial || Trial->IsTrialCompleted() || !Tutorial || !Instance || !Instance->IsAutoTutorialEnabled()
		|| IsAcknowledged(BoarGadgetLabTutorial::RadarReaction))
		return;

	// 初めてHoldが成立したときの反応の説明。非停止型なので、Hold・探知音・波形HUD・発光はそのまま続く。
	TWeakObjectPtr<UBoarGadgetLabTutorialComponent> WeakThis(this);
	Tutorial->RequestTutorial(BoarGadgetLabTutorial::RadarReaction, FBoarTutorialCondition::CreateWeakLambda(this,
		[WeakThis] { return WeakThis.IsValid() && WeakThis->GetTrialMode() && !WeakThis->GetTrialMode()->IsTrialCompleted(); }));
}

void UBoarGadgetLabTutorialComponent::HandleCurrentGadgetChanged(AGadgetBase* NewGadget)
{
	BindRadar(NewGadget);

	// アミへの切り替えの成立が完了の条件。案内の表示中でなくても、自分で切り替えられた時点で以降は案内しない。
	if (GetTrialMode() && !NetGadgetId.IsNone() && GetGadgetId(NewGadget) == NetGadgetId
		&& !IsCompleted(BoarGadgetLabTutorial::SwitchToNet))
		if (UBoarTutorialComponent* Tutorial = GetTutorial())
			Tutorial->ReportPracticeCompleted(BoarGadgetLabTutorial::SwitchToNet);

	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	UpdateApproachTimer();
}

void UBoarGadgetLabTutorialComponent::HandleTrialCompleted()
{
	// 完了通知は試用GameModeが1回だけ出す。ここでは残っている案内（使い方・切り替え）を下げるだけ。
	if (UBoarTutorialComponent* Tutorial = GetTutorial())
		Tutorial->RevalidateRequests();
	UpdateApproachTimer();
}
