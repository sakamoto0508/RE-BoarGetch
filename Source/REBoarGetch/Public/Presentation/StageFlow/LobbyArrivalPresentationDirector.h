#pragma once

#include "CoreMinimal.h"
#include "Presentation/Common/BoarPresentationDirector.h"
#include "Presentation/StageFlow/LobbyArrivalTypes.h"
#include "Presentation/Transfer/PlayerMaterialization.h"
#include "LobbyArrivalPresentationDirector.generated.h"

class UBoarPlayerTransferProfile;

/** ロビー到着演出の段階。 */
UENUM(BlueprintType)
enum class ELobbyArrivalPhase : uint8
{
	/** Level遷移の画面効果が終わるのを待っています（Playerは隠したまま、時間は進めません）。 */
	WaitingTransition,
	/** 予兆→収束→フラッシュ・実体化。 */
	Transfer,
	/** 残留粒子と光が消える余韻。 */
	Settle,
	/** 完了を通知済みです。 */
	Finished
};

// ロビー到着（タイトル→ロビー、ステージ→ロビー）の転送・実体化の見た目を担当します。
// カメラは通常のTPSのまま変えず、PlayerのMeshと転送VFX・SEだけを操作します（ステージ開始演出の転送区間と同じ処理と設定）。
// 遷移の画面効果が開いてから実時間でTransfer→Settleを進め、終わりで見た目を戻してから1回だけFinishPresentationを呼び、自分を破棄します。
// 入力ロックと完了待ちのタイムアウトは所有Component（ULobbyArrivalPresentationComponent）の担当です。
// 中断（Level遷移・PIE終了・タイムアウト）ではEndPlayで見た目とVFXを戻すだけで、完了は通知しません。
/** ロビー到着時のプレイヤー転送・実体化演出を再生する。 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API ALobbyArrivalPresentationDirector : public ABoarPresentationDirector
{
	GENERATED_BODY()

public:
	ALobbyArrivalPresentationDirector();

	/** BeginPresentationの前に、所有Componentが到着経路を渡します。 */
	void SetArrivalSource(ELobbyArrivalSource InSource) { Source = InSource; }

	/** 現在の段階（遷移の画面効果待ち・転送・余韻・完了）。 */
	UFUNCTION(BlueprintPure, Category = "Lobby Arrival")
	ELobbyArrivalPhase GetArrivalPhase() const { return Phase; }

	/** 到着経路（タイトルから・ステージから）。経路ごとの長さの選択に使います。 */
	UFUNCTION(BlueprintPure, Category = "Lobby Arrival")
	ELobbyArrivalSource GetArrivalSource() const { return Source; }

	/** 転送VFX・ホログラム・発光・SE・区間の中の割合（DA_PlayerTransfer。ステージ開始演出と共有）。未設定ならPlayerを隠さず完了します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lobby Arrival")
	TObjectPtr<UBoarPlayerTransferProfile> TransferProfile;

	/** タイトルからの入場。第一印象として少し長めに見せます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lobby Arrival")
	FLobbyArrivalTiming FromTitleTiming;

	/** ステージからの帰還。周回で何度も見るため短めにします。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lobby Arrival")
	FLobbyArrivalTiming FromStageTiming;

protected:
	/** 段階が変わったときにBPへ通知します（BPで追加の演出を足すため）。順序や完了の判定には使いません。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Lobby Arrival")
	void OnArrivalPhaseChanged(ELobbyArrivalPhase NewPhase);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void NativePresentationStarted() override;
	virtual void TickPresentation(float RealDeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FLobbyArrivalDirectorCompletesTest;
	friend class FLobbyArrivalDirectorCancelTest;
#endif

	/** 経路に応じた長さ。 */
	const FLobbyArrivalTiming& GetTiming() const;
	/** Level遷移の画面効果がまだ画面を覆っているか。 */
	bool IsLevelTransitionActive() const;
	/** 段階を変え、BPへ通知します。 */
	void SetPhase(ELobbyArrivalPhase NewPhase);
	/** 見た目・VFXを戻し、完了を1回だけ通知して自分を破棄します。 */
	void CompleteArrival();

	/** 到着経路。 */
	ELobbyArrivalSource Source = ELobbyArrivalSource::Title;
	/** 現在の段階。 */
	ELobbyArrivalPhase Phase = ELobbyArrivalPhase::WaitingTransition;
	/** 遷移終了後に積算した演出時刻（秒、実時間）。 */
	float ArrivalTime = 0.f;
	/** VFXの基準にするプレイヤー足元のワールド座標（cm、演出開始時に固定）。 */
	FVector PlayerFoot = FVector::ZeroVector;

	/** Playerの隠し・ホログラム形成・実体化・転送VFX。完了・EndPlayで必ず元の見た目へ戻します。 */
	UPROPERTY(Transient)
	FBoarPlayerMaterialization Materialization;
};
