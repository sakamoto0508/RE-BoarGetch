#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GadgetComponent.generated.h"

class AGadgetBase;
class APawn;
class UBoarGadgetSubsystem;
enum class EGadgetUseStyle : uint8;

/** 現在の装備枠を読み直せるよう、装備内容を反映した後に通知する。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGadgetLoadoutChanged);
/** 手に持つガジェットActorが入れ替わった（装備・解除）ことを通知する。装備枠を書き換えない一時装備でも届く。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCurrentGadgetChanged, AGadgetBase* /*NewGadget*/);

// プレイヤーが所持するガジェットを管理するComponentです。
// 主に以下の処理を担当します。
// ・ガジェットの生成と装備
// ・現在のガジェットの破棄
// ・ガジェット使用の開始と終了
// ・最大4つのガジェットスロットの管理
// ・指定スロットへの装備切り替え
// ・ゲーム開始時の初期ガジェット装備 *
// ガジェットに関する処理をPlayerCharacterから分離することで、
// プレイヤー本体の責務が増えすぎないようにしています。
/** プレイヤーの装備枠と、ガジェットの装備・使用を管理する。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UGadgetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Tickを使用しないガジェット管理Componentの初期状態を構築します。 */
	UGadgetComponent();
    /** 最初の装備より前に、初期化側が解決済みのスロットと保存方針を渡す。 */
    bool InitializeResolvedLoadout(const TArray<TSubclassOf<AGadgetBase>>& Slots, UBoarGadgetSubsystem* Progress, bool bTemporary);
    const TArray<TSubclassOf<AGadgetBase>>& GetDefaultGadgetSlots() const { return DefaultGadgetSlots; }
    bool IsLoadoutInitialized() const { return bStageInitialized; }
    bool IsTemporaryLoadout() const { return bTemporaryLoadout; }

private:
	/** ステージ用の装備初期化を済ませたか。 */
	bool bStageInitialized = false;
    /** 施設の試用装備を一時構成として扱うか。 */
    bool bTemporaryLoadout = false;

    /** ガジェット解放・保存済み装備を取得する進行管理の参照。 */
    UPROPERTY(Transient)
    TObjectPtr<UBoarGadgetSubsystem> GadgetProgress;

public:
	/** スロット仕様値の唯一の取得元です。保存済み4枠の仕様は変更しません。 */
	static constexpr int32 GetGadgetSlotCount() { return MaxGadgetSlots; }

	/**
	 * ガチャメカを装備します。
	 * 成功ならtrue,失敗ならfalseを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool EquipGadget(TSubclassOf<AGadgetBase> GadgetClass);

	/**
	 * 現在のガチャメカを外します。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	void UnequipGadget();

	/**
	 * 現在装備中のガジェット使用を開始します。
	 * Hold系はこの開始状態を維持します。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool BeginUseCurrentGadget();

	/**
	 * 現在装備中のガジェット使用を終了します。
	 * OneShotは通常ほぼ何もしません。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool EndUseCurrentGadget();

	/**
	 * ガチャメカを切り替えます。
	 * 成功ならtrue,失敗ならfalseを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool SwitchGadget(TSubclassOf<AGadgetBase> NewGadgetClass);

	/**
	 * 指定枠（0～3）へ設定し、同じガジェットの旧枠は空にする。nullptrは解除。
	 * 手ぶらで新たに設定した場合はその枠を装備し、変更後は保存を試みてから変更を通知する。
	 * 同じ値の再指定では保存だけを再試行する。trueは設定の成功を示し、保存に失敗しても変更は残る。
	 * trueの場合の保存結果はWasLastLoadoutSaveSuccessfulで確認する。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool SetGadgetSlot(int32 SlotIndex, TSubclassOf<AGadgetBase> GadgetClass);
	/** UIが実行時の変更成功と永続保存成功を区別するための結果です。 */
	bool WasLastLoadoutSaveSuccessful() const { return bLastLoadoutSaveSuccessful; }

	/**
	 * 指定スロット(0-3)のガジェットへ切り替えます。
	 */
	UFUNCTION(BlueprintCallable, Category = "Gadget")
	bool SwitchGadgetBySlot(int32 SlotIndex);

	/**
	 * SwitchGadgetBySlotで現在の装備が入れ替わるかを返します。副作用はありません。
	 * 範囲外、または装備済みの同じスロットならfalseです（使用中のHoldを無駄に終了させないための事前判定）。
	 */
	bool WouldSwitchChangeGadget(int32 SlotIndex) const;

	/**
	 * 指定スロットを選べるかを返します。通常の装備では空のスロットも選べます（素手になる）。
	 * 施設の試用（一時装備）は試す対象だけを並べた固定構成なので、空のスロットは選べません。
	 */
	bool IsSlotSelectable(int32 SlotIndex) const;

	/** スロット内容または選択中スロットが変わったときに通知します。 */
	UPROPERTY(BlueprintAssignable, Category = "Gadget")
	FOnGadgetLoadoutChanged OnGadgetLoadoutChanged;

	/** 手に持つガジェットActorが入れ替わったときに通知します（解除のみならnullptr）。演出側が使用中の通知を購読し直すのに使います。 */
	FOnCurrentGadgetChanged OnCurrentGadgetChanged;

	/**
	 * 現在のガチャメカを返します。
	 * CurrentGadget を TObjectPtr で保持して、Getter を AGadgetBase で返すのは、所有と公開を分けるため。
	 */
	UFUNCTION(BlueprintPure, Category = "Gadget")
	AGadgetBase* GetCurrentGadget() const { return CurrentGadget; }

	/** 現在選択中のガジェットスロット番号を返します。未選択時はINDEX_NONEです。 */
	UFUNCTION(BlueprintPure, Category = "Gadget")
	int32 GetCurrentGadgetSlotIndex() const { return CurrentGadgetSlotIndex; }

	/** 指定スロットに設定されているガジェットClassを返します。空または範囲外ならnullです。 */
	UFUNCTION(BlueprintPure, Category = "Gadget")
	TSubclassOf<AGadgetBase> GetGadgetSlotClass(int32 SlotIndex) const;

	/**
	 * 現在ガジェットの使用タイプを返します。
	 * 未装備時は OneShot 扱いを返します。
	 */
	UFUNCTION(BlueprintPure, Category = "Gadget")
	EGadgetUseStyle GetCurrentGadgetUseStyle() const;

	/**
	 * Cooldownの正本です。Gadget Actorはスロット切替・装備変更のたびに作り直されるため、
	 * 状態はActorではなくこのComponentがガジェットのID（GadgetId）単位で持ちます。
	 * Timerはゲーム時間で進むので、通常のPause中は止まります。Stage停止はSetCooldownsStoppedで止めます。
	 */
	bool IsGadgetOnCooldown(const AGadgetBase* Gadget) const;
	/** 指定ガジェットのCooldownを開始します（すでにCooldown中なら残り時間をSecondsで置き換えます）。0以下なら何もしません。 */
	void StartGadgetCooldown(const AGadgetBase* Gadget, float Seconds);
	/** Clear・GameOver等でStageが停止している間、すべてのCooldownを止めます。停止中に始まったCooldownも止まった状態で始まります。 */
	void SetCooldownsStopped(bool bStopped);

private:
	/** CooldownのKeyです。GadgetDefinitionのGadgetIdを使い、未設定ならClass名で代用します。 */
	static FName GetCooldownKey(const AGadgetBase* Gadget);
	/** GadgetIdごとのCooldown Timerです。Timerが終われば（TimerExistsがfalse）使用可能です。 */
	TMap<FName, FTimerHandle> CooldownTimers;
	/** Stage停止中かどうかです。停止中に始まったCooldownもこの状態に合わせて止めます。 */
	bool bCooldownsStopped = false;

	bool SaveCurrentLoadout();
	/** 直近の装備保存が成功したか。 */
	bool bLastLoadoutSaveSuccessful = false;
	/** プレイヤーが使用できるガジェットスロットの最大数です。 */
	static constexpr int32 MaxGadgetSlots = 4;

	/** 指令された番号が有効なスロット範囲か確認します。*/
	bool IsValidSlotIndex(int32 SlotIndex) const;
	/** ガジェットが登録されている最初のスロットを検索しています。 */
	int32 FindFirstValidSlot() const;

	/** 初期装備スロットです。最大4件までを使用します。 */
	UPROPERTY(EditDefaultsOnly, Category = "Gadget")
	TArray<TSubclassOf<AGadgetBase>> DefaultGadgetSlots;

	/** 現在装備スロット(0-3)です。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Gadget", meta = (AllowPrivateAccess = "true"))
	TArray<TSubclassOf<AGadgetBase>> EquippedGadgetSlots;

	/** 現在アクティブなスロット番号です。未選択時はINDEX_NONE。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Gadget", meta = (AllowPrivateAccess = "true"))
	int32 CurrentGadgetSlotIndex = INDEX_NONE;

	/** 現在の装備です。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Gadget", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AGadgetBase> CurrentGadget;

	/** 所有者です。プレイヤーキャラに紐づけて使います。 */
	TObjectPtr<APawn> OwningPawn;
};
