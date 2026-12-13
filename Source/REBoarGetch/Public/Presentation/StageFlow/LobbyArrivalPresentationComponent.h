#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/BoarPresentationComponentBase.h"
#include "Presentation/StageFlow/LobbyArrivalTypes.h"
#include "LobbyArrivalPresentationComponent.generated.h"

class ABoarPlayerController;
class ALobbyArrivalPresentationDirector;

// ロビー到着演出の進行制御です（演出の内容はDirectorとそのBP）。
// ステージ進行を持つGameMode（ABoarGameMode）が無いLevelで、遷移オプション "BoarArrival=Title|Stage" があるときだけ動きます
// （施設ポータルからの帰還・直接のMap起動では何もしません）。
// 開始時にPlayerControllerの到着演出用の入力ロックで移動・視点・Gadget入力を止め、Directorの完了・タイムアウト・中断の
// いずれでも同じ経路で解除します。ロビーにはGameplay進行が無いため、演出の失敗で止まるのは操作の開始だけです。
/** ロビー到着時の転送演出の開始・入力ロック・タイムアウト・中断を管理する。 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class REBOARGETCH_API ULobbyArrivalPresentationComponent : public UBoarPresentationComponentBase
{
	GENERATED_BODY()

public:
	ULobbyArrivalPresentationComponent();

	/** 演出の再生中か（Directorの生成から完了・中断まで）。 */
	UFUNCTION(BlueprintPure, Category = "Lobby Arrival")
	bool IsPresentationActive() const { return bActive; }

	/** OFFの場合は演出を行わず、従来どおりすぐ操作できます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby Arrival")
	bool bEnabled = true;

	/** 演出の内容（VFX・Material・SE・経路ごとの長さ）を持つBP。未設定なら演出なしで開始します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby Arrival")
	TSubclassOf<ALobbyArrivalPresentationDirector> DirectorClass;

	/** 完了が届かないときに演出を打ち切って操作を解放するまでの時間（秒、ゲーム時間）。遷移の画面効果の時間を含みます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby Arrival", meta = (ClampMin = "1", Units = "s"))
	float TimeoutSeconds = 6.f;

protected:
	virtual void BeginPlay() override;
	virtual void CancelPresentation() override;

private:
	friend class FBoarPresentationLifecycleTest;
	/** 現在のLevelの遷移オプションから到着経路を求めます。ステージ進行のあるLevelでは常にNoneです。 */
	ELobbyArrivalSource ResolveSource() const;
	/**
	 * Directorを生成して演出を始め、入力をロックします。1つのLevelで1回だけ動きます。
	 * PlayerControllerのBeginPlayが入力状態を初期化した後に呼ぶ必要があります（BeginPlayの次のTickから呼ぶ）。
	 */
	void StartPresentation();
	/** Directorの完了報告。現在のDirectorからのものだけを受理します。 */
	void FinishFromDirector(TWeakObjectPtr<ALobbyArrivalPresentationDirector> Source);
	/** タイムアウト。Directorを破棄して（見た目はDirectorのEndPlayで戻る）操作を解放します。 */
	void HandleTimeout();
	/** 入力ロックとTimerを解除し、再生状態を終えます。何度呼んでもよい。 */
	void EndPresentation();

	/** 所有Controller（Owner）。 */
	ABoarPlayerController* GetController() const;

	/** 今回のLevelの到着経路（BeginPlayで決定）。 */
	ELobbyArrivalSource Source = ELobbyArrivalSource::None;
	/** 再生中か。 */
	bool bActive = false;
	/** このLevelで開始を試みたか（再開始の防止）。 */
	bool bStartAttempted = false;
	/** 入力をロックしたか（解除の対象を自分のロックに限るため）。 */
	bool bInputLocked = false;
	/** BeginPlayの次のTickで開始するTimer。EndPlayで解除する。 */
	FTimerHandle StartTimer;
	/** 完了待ちのタイムアウト。完了・中断で解除する。 */
	FTimerHandle TimeoutTimer;

	/** 再生中のDirector。完了でDirector自身が、中断でこのComponentが破棄する。 */
	UPROPERTY(Transient)
	TObjectPtr<ALobbyArrivalPresentationDirector> Director;
};
