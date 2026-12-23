#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Tutorial/BoarTutorialComponent.h"
#include "BoarGadgetLabTutorialComponent.generated.h"

class ABoarBase;
class ABoarGadgetTrialGameMode;
class ABoarPlayerController;
class AGadgetBase;
class UBoarGadgetSubsystem;
class UBoarGameInstance;
class UBoarLevelDestination;
class UGadgetComponent;

/** Gadget Lab・ボアレーダー試用の初見チュートリアルのTutorialId。保存済みの確認情報と結び付くため、変更しないでください。 */
namespace BoarGadgetLabTutorial
{
	/** Gadget Labに初めて入ったときの施設の目的の説明（非停止型・時間経過）。 */
	inline const FName LabEnter(TEXT("Tutorial.Lab.Enter"));
	/** 施設で初めてInteractできる対象に近づいたときの操作ガイド。実際のInteractの受理で完了します（どの施設でも共通）。 */
	inline const FName Interact(TEXT("Tutorial.Facility.Interact"));
	/** 装備画面で「解放」モードへの切り替えを強調します。 */
	inline const FName UnlockMode(TEXT("Tutorial.Lab.UnlockMode"));
	/** 「解放」モードでレーダーの項目（必要ギアチップ数を含む行）を強調します。解放の保存成功で役目を終えます。 */
	inline const FName UnlockRadar(TEXT("Tutorial.Lab.UnlockRadar"));
	/** 装備画面で「装備」モードへの切り替えを強調します。 */
	inline const FName EquipMode(TEXT("Tutorial.Lab.EquipMode"));
	/** 「装備」モードでレーダーの項目を強調します。装備の保存成功で役目を終えます。 */
	inline const FName EquipRadar(TEXT("Tutorial.Lab.EquipRadar"));
	/** レーダーを選んで装備先を待つ間、スロットの一覧を強調します（空きSlotへ、アミは外さない）。 */
	inline const FName EquipRadarSlot(TEXT("Tutorial.Lab.EquipRadarSlot"));
	/** 装備画面で「Test対象」モードへの切り替えを強調します。 */
	inline const FName TestMode(TEXT("Tutorial.Lab.TestMode"));
	/** 「Test対象」モードでレーダーの項目を強調します。Test対象の選択（Runtime）で役目を終えます。 */
	inline const FName SelectRadarTest(TEXT("Tutorial.Lab.SelectRadarTest"));
	/** Test対象を選んだ後、開いたTest Portalへ向かうよう伝える通信（非停止型・時間経過）。 */
	inline const FName TestPortal(TEXT("Tutorial.Lab.TestPortal"));
	/** 専用Test Levelの入場時：使用ボタンの長押しでレーダーを使う説明（停止型・確認）。 */
	inline const FName UseRadar(TEXT("Tutorial.Radar.UseRadar"));
	/** 初めてレーダーのHoldが成立したとき：向きで反応が変わる説明（非停止型・時間経過）。 */
	inline const FName RadarReaction(TEXT("Tutorial.Radar.Reaction"));
	/** レーダーを持ったままイノシシへ近づいたとき：アミへの切り替えの操作ガイド。実際の切り替えで完了します。 */
	inline const FName SwitchToNet(TEXT("Tutorial.Radar.SwitchToNet"));
	/**
	 * レーダーを一度でも装備構成へ保存したことの記録（完了済みID。表示の定義は持たない）。
	 * 後から外しても装備の案内へ戻らないために、装備の保存が変わった時点だけで記録します（起動時の一括保存はしない）。
	 */
	inline const FName RadarEquipped(TEXT("Tutorial.Lab.RadarEquipped"));
}

/**
 * Gadget Lab（解放 → 装備 → Test対象の選択 → Test Portal）と、ボアレーダーの専用Test Level（使い方 → 反応 → アミへの切り替え）の
 * 初見チュートリアルを、既存のGameplay・UIの通知へ結び付ける接続役です。Lobbyでは研究所入口の目印だけを点けます。
 * どの説明を要求するかだけを決め、表示待ち・優先度・確認済みの保存はUBoarTutorialComponent、表示・停止はPresenterが持ちます。
 * 進行状態は持たず、解放・装備は保存済みの進行（GameInstance）、Test対象は既存のRuntime状態（UBoarGadgetSubsystem）、
 * 試用完了・確認済みは保存済みのTutorialIdから毎回判定します（途中退出・再起動・旧Saveでも同じ結果）。
 * LobbyとGadget Labでは、左上のHUDに出す「今の目的」も同じ状態から決めます（文言はCatalog、表示はHUD）。
 * Tutorial OFFでも解放・装備・試用・帰還の操作には何も影響しません。
 */
UCLASS(ClassGroup = (Tutorial), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API UBoarGadgetLabTutorialComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoarGadgetLabTutorialComponent();

	/** Gadget Labの行き先（Portalと共通のアセット）。このLevelをGadget Labとして扱い、Lobbyではここへ向かうPortalに目印を点けます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab")
	TObjectPtr<UBoarLevelDestination> GadgetLabDestination;

	/** 解放・装備・試用を案内するガジェットのGadgetId（ボアレーダー）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab")
	FName RadarGadgetId = TEXT("BoarRadar");

	/** 捕獲に使うガジェットのGadgetId（アミ）。Test Levelで切り替えを案内します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab")
	FName NetGadgetId = TEXT("Net");

	/** 試用完了で保存される完了済みID（試用GameModeと同じ値）。試用済みならLabのTest案内を省きます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab")
	FName TrialCompletedId = TEXT("Tutorial.Radar.TestCompleted");

	/** 左上の目的で「最初のStage」として扱うStageId。次のStageは、これのクリアを解放条件に持つStageConfigから決めます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab")
	FName FirstStageId = TEXT("Stage01");

	/** Test Levelでレーダーを持ったままイノシシへこの距離まで近づいたら、アミへの切り替えを案内します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab", meta = (ClampMin = "100.0", Units = "cm"))
	float SwitchToNetDistance = 800.f;

	/** 表示待ち・表示中に離れたら案内を取り下げる距離（SwitchToNetDistanceに対する倍率）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab", meta = (ClampMin = "1.0"))
	float SwitchToNetKeepDistanceScale = 1.5f;

	/** 接近の確認間隔。毎フレームの全Boar走査を避け、案内が要らなくなったら確認自体を止めます。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|GadgetLab", meta = (ClampMin = "0.05", Units = "s"))
	float ApproachCheckInterval = 0.25f;

	/**
	 * Gadget Labの装備画面を開くとき、Tutorialの目的に合うタブのモード名（BoarTutorialFocusTarget::LabModeUnlock など）。
	 * 解放 → 装備 → Test対象の選択の順で、今必要な案内のタブを返します。自動Tutorialが無効・Lab以外・案内が無ければNone。
	 */
	FName GetRequestedLoadoutMode() const;
	/** レーダーが保存済みの進行で未解放、かつ保存済みのギアチップで今すぐ解放できるか。 */
	bool NeedsRadarUnlock() const;
	/** レーダーが解放済みで、まだ一度も装備構成へ保存していないか（後から外した・試用まで済んだ場合は含めない）。 */
	bool NeedsRadarEquip() const;
	/** レーダーが解放済み・未試用で、Test対象に選ばれていないか。 */
	bool NeedsRadarTestSelection() const;
	/** レーダーが今のTest対象か（Runtime状態。保存しません）。 */
	bool IsRadarTestSelected() const;
	/** レーダーの試用を完了済みか（保存済みの完了済みID）。 */
	bool IsRadarTrialCompleted() const;
	/** 操作中のPawnが、今Interactできる施設の範囲内にいるか。 */
	bool IsNearInteractable() const;
	/** 今の装備がレーダーで、捕獲できるイノシシがMaxDistance以内にいるか。 */
	bool IsRadarNearBoar(float MaxDistance) const;

	bool IsLabActive() const { return bLabActive; }
	bool IsLobbyActive() const { return bLobbyActive; }
	bool IsRadarTestActive() const { return bRadarTestActive; }

	/** 左上の目的の判定に使う、今の進行の事実を集めます。 */
	FBoarObjectiveGuideState GetObjectiveGuideState() const;
	/** 今示している目的（LobbyとGadget Lab以外・Tutorial OFFではNone）。 */
	EBoarObjectiveGuide GetObjectiveGuide() const { return ObjectiveGuide; }
	/** 今の進行から目的を決め直してHUDへ渡します。解放演出の間は保留します。 */
	void RefreshObjectiveGuide();
	/** 保留していた目的の更新を反映します（解放演出を閉じた・Menuを閉じた）。保留が無ければ何もしません。 */
	void ReleaseObjectiveGuide();

	/** 状況から出すべき説明を要求し直します。一度きりの出来事（Holdの成立）は再生しません。 */
	void EvaluateStandingRequests();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FBoarObjectiveGuideTest;
	friend class FBoarLobbyDetectionTest;

	/** 保存済みの装備構成にレーダーが入っているか。 */
	bool IsRadarInSavedLoadout() const;
	/** 装備の保存が変わった時点で、レーダーを装備したことがある事実を1回だけ記録します。 */
	void RecordRadarEquipped();

	ABoarPlayerController* GetController() const;
	UBoarTutorialComponent* GetTutorial() const;
	UBoarGameInstance* GetBoarGameInstance() const;
	UBoarGadgetSubsystem* GetGadgetSubsystem() const;
	UGadgetComponent* GetGadgets() const;
	bool IsAcknowledged(FName TutorialId) const;
	bool IsCompleted(FName TutorialId) const;
	/** ガジェットのGadgetId（定義が無ければNone）。 */
	static FName GetGadgetId(const AGadgetBase* Gadget);
	static FName GetGadgetId(TSubclassOf<AGadgetBase> Class);
	/** このWorldがLevelのものか（PIEの接頭辞を除いて比較）。 */
	bool IsWorldLevel(const TSoftObjectPtr<UWorld>& Level) const;

	void BindPawn(APawn* Pawn);
	void BindRadar(AGadgetBase* Gadget);
	/** Lobbyで研究所入口の目印を、レーダーの解放待ちの間だけ点けます。 */
	void RefreshLabEntranceGuide();
	void UpdateApproachTimer();
	void CheckApproach();
	/** Test Levelの試用GameMode（レーダーを一時装備する施設のときだけ）。 */
	ABoarGadgetTrialGameMode* GetTrialMode() const;

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION()
	void HandlePawnBeginOverlap(AActor* OverlappedActor, AActor* OtherActor);
	UFUNCTION()
	void HandlePawnEndOverlap(AActor* OverlappedActor, AActor* OtherActor);
	UFUNCTION()
	void HandleTestGadgetChanged();
	UFUNCTION()
	void HandleRadarActiveChanged(bool bActive);
	void HandleCurrentGadgetChanged(AGadgetBase* NewGadget);
	void HandleProgressChanged();
	void HandleAutoTutorialChanged(bool bEnabled);
	void HandleFacilityInteractionAccepted();
	void HandleTrialCompleted();

	EBoarObjectiveGuide ObjectiveGuide = EBoarObjectiveGuide::None;
	/** 解放の保存から演出を閉じるまで、目的の更新を保留しているか。 */
	bool bObjectiveHeld = false;
	/** 前回の進行の通知の時点で、レーダーが解放済み・装備構成に入っていたか（変化した時点を知るため）。 */
	bool bLastRadarUnlocked = false;
	bool bLastRadarInLoadout = false;

	bool bLobbyActive = false;
	bool bLabActive = false;
	bool bRadarTestActive = false;
	/** 施設（Lobby・Lab・図鑑・Test Level）か。InteractのガイドはStageでは扱いません。 */
	bool bFacilityActive = false;

	TWeakObjectPtr<APawn> BoundPawn;
	TWeakObjectPtr<UGadgetComponent> BoundGadgets;
	TWeakObjectPtr<AGadgetBase> BoundRadar;
	TWeakObjectPtr<ABoarGadgetTrialGameMode> BoundTrialMode;
	FTimerHandle ApproachTimer;
	FDelegateHandle ProgressChangedHandle;
	FDelegateHandle AutoTutorialChangedHandle;
	FDelegateHandle InteractionAcceptedHandle;
	FDelegateHandle CurrentGadgetChangedHandle;
	FDelegateHandle TrialCompletedHandle;
};
