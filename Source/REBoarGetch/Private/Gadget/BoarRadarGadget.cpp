#include "Gadget/BoarRadarGadget.h"
#include "REBoarGetch.h"
#include "Boar/BoarBase.h"
#include "Cage/Cage.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadget/GadgetComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/BoarPlayerCharacter.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
namespace BoarRadarDebug
{
	static int32 Enabled = 0;
	static FAutoConsoleVariableRef CVarEnabled(
		TEXT("boar.Radar.Debug"),
		Enabled,
		TEXT("1でボアレーダーの探知範囲・正面・対象・強度の内訳を開発用に表示します（プレイヤー向けHUDには出しません）。"));

	/** 検証用BPの既定パスです。引数でClassのパスを渡すと、そちらを使います。 */
	static const TCHAR* DefaultRadarClassPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C");

	static FAutoConsoleCommandWithWorldAndArgs CmdEquip(
		TEXT("boar.Radar.DebugEquip"),
		TEXT("開発用：ボアレーダーを今だけ手に持たせます。装備Slot・SaveDataは変更せず、Slotを切り替えると元の装備に戻ります。")
		TEXT(" 引数でガジェットClassのパスを指定できます。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const ABoarPlayerCharacter* Player = PC ? Cast<ABoarPlayerCharacter>(PC->GetPawn()) : nullptr;
			UGadgetComponent* Gadgets = Player ? Player->GetGadgetComponent() : nullptr;
			if (!Gadgets)
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Radar] DebugEquip: 操作中のPlayerが見つかりません"));
				return;
			}

			const FString Path = Args.Num() > 0 ? Args[0] : FString(DefaultRadarClassPath);
			TSubclassOf<AGadgetBase> RadarClass = LoadClass<AGadgetBase>(nullptr, *Path);
			if (!RadarClass)
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Radar] DebugEquip: '%s' を読み込めないため、C++のABoarRadarGadgetを使います"), *Path);
				RadarClass = ABoarRadarGadget::StaticClass();
			}

			// 装備枠を書き換えず、手に持つActorだけを差し替える（保存処理を通さない）。
			const bool bEquipped = Gadgets->EquipGadget(RadarClass);
			UE_LOG(LogREBoarGetch, Log, TEXT("[Radar] DebugEquip: %s %s"), *GetNameSafe(RadarClass.Get()), bEquipped ? TEXT("success") : TEXT("failed"));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdHold(
		TEXT("boar.Radar.DebugHold"),
		TEXT("開発用：手に持っているガジェットの使用ボタンを押したまま（1）・離した（0）状態にします。")
		TEXT(" 反応演出をボタンを押さずに確認するためのもので、通常の使用開始・終了と同じ経路を通ります。"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			ABoarPlayerCharacter* Player = PC ? Cast<ABoarPlayerCharacter>(PC->GetPawn()) : nullptr;
			if (!Player)
			{
				UE_LOG(LogREBoarGetch, Warning, TEXT("[Radar] DebugHold: 操作中のPlayerが見つかりません"));
				return;
			}

			const bool bHold = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
			if (bHold)
				Player->StartGadgetUse();
			else
				Player->StopGadgetUse();
			UE_LOG(LogREBoarGetch, Log, TEXT("[Radar] DebugHold: %s (使用中=%s)"), bHold ? TEXT("press") : TEXT("release"),
				Player->IsGadgetInUse() ? TEXT("true") : TEXT("false"));
		}));
}
#endif

ABoarRadarGadget::ABoarRadarGadget()
{
	// 押している間だけ探知し、離すとすぐ再使用できる。構えたまま歩行・ダッシュ・ジャンプできる。
	UseStyle = EGadgetUseStyle::Hold;
	CooldownSeconds = 0.0f;
	bCanMoveWhileUsing = true;
}

void ABoarRadarGadget::BeginUse_Implementation(AActor* TargetActor)
{
	const bool bWasUsing = bIsUsing;
	Super::BeginUse_Implementation(TargetActor);

	// 入力押下ではなく、使用開始が受理された時だけ探知を始める（毎フレームのBeginUseはしない）。
	if (!bWasUsing && bIsUsing)
		StartScanning();
}

void ABoarRadarGadget::EndUse_Implementation(AActor* TargetActor)
{
	Super::EndUse_Implementation(TargetActor);

	// 終了経路（入力解放・切替・Stun・Stage終了など）が重なっても、停止処理は一度だけ行う。
	if (!bIsUsing)
		StopScanning();
}

void ABoarRadarGadget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bIsUsing = false;
	StopScanning();
	Super::EndPlay(EndPlayReason);
}

namespace
{
	bool IsDetectableAmong(const ABoarBase* Boar, TConstArrayView<const ACage*> Cages)
	{
		// 破棄済み・破棄中の個体と、位置を追えない（非表示の）演出中の個体は追跡しない。
		if (!IsValid(Boar) || Boar->IsActorBeingDestroyed() || Boar->IsHidden())
			return false;

		// 捕獲済みかどうかではなく、檻への収容状態を基準に除外する。捕獲演出中の個体と、檻の破壊で解放された個体は対象に残る。
		return !Cages.ContainsByPredicate([Boar](const ACage* Cage) { return IsValid(Cage) && Cage->IsBoarHoused(Boar); });
	}

	void CollectCages(UWorld* World, TArray<const ACage*, TInlineAllocator<4>>& Out)
	{
		for (TActorIterator<ACage> It(World); It; ++It)
			Out.Add(*It);
	}
}

bool ABoarRadarGadget::IsDetectableBoar(const ABoarBase* Boar)
{
	UWorld* World = IsValid(Boar) ? Boar->GetWorld() : nullptr;
	if (!World)
		return false;

	TArray<const ACage*, TInlineAllocator<4>> Cages;
	CollectCages(World, Cages);
	return IsDetectableAmong(Boar, Cages);
}

void ABoarRadarGadget::StartScanning()
{
	if (bScanning)
		return;

	bScanning = true;
	Selector.Reset();
	OnRadarActiveChanged.Broadcast(true);

	// 構えた瞬間の値をすぐ出すため、最初の探知はTimerを待たずに行う。
	ScanForTargets(0.0f);

	if (UWorld* World = GetWorld())
		World->GetTimerManager().SetTimer(ScanTimerHandle, this, &ABoarRadarGadget::HandleScanTimer, FMath::Max(ScanInterval, 0.02f), true);
}

void ABoarRadarGadget::StopScanning()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(ScanTimerHandle);
	ScanTimerHandle.Invalidate();

	if (!bScanning)
		return;

	bScanning = false;
	Selector.Reset();
	BroadcastSignalIfChanged();
	OnRadarActiveChanged.Broadcast(false);
}

void ABoarRadarGadget::HandleScanTimer()
{
	// Timerはゲーム時間で進むため、Pause中は呼ばれない。間隔をそのまま経過時間として使う。
	ScanForTargets(FMath::Max(ScanInterval, 0.02f));
}

void ABoarRadarGadget::GetScanOrigin(FVector& OutLocation, FVector& OutForward) const
{
	// 探知方向は常にプレイヤー自身の正面。カメラの正面は使わない。
	const AActor* Source = GetOwner() ? GetOwner() : this;
	OutLocation = Source->GetActorLocation();
	OutForward = Source->GetActorForwardVector();
}

void ABoarRadarGadget::ScanForTargets(float DeltaSeconds)
{
	if (!bScanning)
		return;

	UWorld* World = GetWorld();
	if (!World)
		return;

	FVector Origin;
	FVector Forward;
	GetScanOrigin(Origin, Forward);

	// 檻の一覧は探知1回につき1度だけ集める。候補は現在のステージ規模（数十体以下）を前提にActorを直接走査する。
	TArray<const ACage*, TInlineAllocator<4>> Cages;
	CollectCages(World, Cages);

	TArray<FBoarRadarCandidate, TInlineAllocator<16>> Candidates;
	for (TActorIterator<ABoarBase> It(World); It; ++It)
	{
		const ABoarBase* Boar = *It;
		if (!IsDetectableAmong(Boar, Cages))
			continue;

		FBoarRadarCandidate Candidate;
		Candidate.Actor = Boar;
		Candidate.Signal = FBoarRadarMath::ComputeSignal(Origin, Forward, Boar->GetActorLocation(), SignalSettings);
		if (Candidate.Signal.Strength > 0.0f)
			Candidates.Add(Candidate);
	}

	Selector.Update(Candidates, DeltaSeconds, SwitchSettings);
	BroadcastSignalIfChanged();

#if !UE_BUILD_SHIPPING
	if (BoarRadarDebug::Enabled != 0)
		DrawDebugState(Origin, Forward);
#endif
}

void ABoarRadarGadget::BroadcastSignalIfChanged()
{
	const float Strength = Selector.GetSignal().Strength;
	const bool bHasTarget = Selector.GetTarget() != nullptr;
	if (bHasTarget == bLastBroadcastHasTarget && FMath::IsNearlyEqual(Strength, LastBroadcastStrength, 1.0e-4f))
		return;

	LastBroadcastStrength = Strength;
	bLastBroadcastHasTarget = bHasTarget;
	OnRadarSignalChanged.Broadcast(Strength, bHasTarget);
}

void ABoarRadarGadget::DrawDebugState(const FVector& Origin, const FVector& Forward) const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* World = GetWorld();
	if (!World)
		return;

	// 次の探知まで残す。Pause中はTimerが止まるため、表示も次の更新まで残る。
	const float Life = FMath::Max(ScanInterval, 0.02f) * 1.1f;
	DrawDebugCircle(World, Origin, SignalSettings.MaxDetectionRange, 64, FColor::Cyan, false, Life, 0, 4.0f,
		FVector::ForwardVector, FVector::RightVector, false);
	const FVector ForwardXY = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal();
	DrawDebugDirectionalArrow(World, Origin, Origin + ForwardXY * 300.0f, 60.0f, FColor::Green, false, Life, 0, 4.0f);

	const FBoarRadarSignal& Signal = Selector.GetSignal();
	if (const AActor* Target = Selector.GetTarget())
		DrawDebugLine(World, Origin, Target->GetActorLocation(), FColor::MakeRedToGreenColorFromScalar(Signal.Strength), false, Life, 0, 3.0f);
	if (const AActor* Challenger = Selector.GetChallenger())
		DrawDebugLine(World, Origin, Challenger->GetActorLocation(), FColor::Orange, false, Life, 0, 1.0f);

	if (GEngine)
	{
		const FString Text = FString::Printf(
			TEXT("[Radar] Target=%s Dist=%.0fcm DistF=%.3f DirF=%.3f Strength=%.3f Held=%.2fs | Challenger=%s %.2fs"),
			*GetNameSafe(Selector.GetTarget()), Signal.Distance, Signal.DistanceFactor, Signal.DirectionFactor, Signal.Strength,
			Selector.GetTargetHeldTime(), *GetNameSafe(Selector.GetChallenger()), Selector.GetChallengerTime());
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), Life, FColor::Cyan, Text);
	}
#endif
}
