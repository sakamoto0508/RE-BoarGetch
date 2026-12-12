#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Title/BoarTitleFlow.h"
#include "BoarTitlePlayerController.generated.h"

class ALevelSequenceActor;
class ULevelSequence;
class ULevelSequencePlayer;
class UMovieSceneSequencePlayer;
class UBoarTitleWidget;
class USoundBase;

/**
 * タイトル画面の進行（イントロ→ロゴ→PRESS START→Lobby遷移）と開始入力を担当する。
 * 状態の判定はFBoarTitleFlow、表示とUI AnimationはUBoarTitleWidget、カメラ・キャラクターの演出はMapに置いたLevel Sequence、
 * Level遷移の演出はUBoarLevelTransitionLibrary（ACF）、音はUBoarAudioManagerSubsystemへ委ねる。
 * Pawnを持たず、本編のInput Mapping Context・HUD・Gameplay入力は一切登録しない。
 */
UCLASS()
class REBOARGETCH_API ABoarTitlePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABoarTitlePlayerController();

	/** 決定キーを押した瞬間だけをタイトルの進行へ渡し、決定キーの入力はすべてここで消費する。他のキーは親へ渡す。 */
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/** 現在の進行段階（検証・デバッグ表示用。進行の判断には使わない）。 */
	UFUNCTION(BlueprintPure, Category = "Title")
	EBoarTitleState GetTitleState() const { return Flow.GetState(); }

protected:
	/**
	 * Widget生成・Sequence Actorの特定・購読を行い、イントロ開始を次のTickへ予約する。
	 * 開始の瞬間を読み込み直後の重いフレームからずらし、Sequenceの先頭が飛ばないようにする。
	 */
	virtual void BeginPlay() override;

	/** Timer・Sequence・Widgetの購読を解除する。Sequence Actor自体はLevelと一緒に破棄される。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 開始入力を受け付けるWidget Blueprint（WBP_Title）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title")
	TSubclassOf<UBoarTitleWidget> TitleWidgetClass;

	/** 起動時に1回だけ再生するイントロ。Mapに置いたLevelSequenceActorのうち、このSequenceを持つものを使う。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title|Sequence")
	TSoftObjectPtr<ULevelSequence> IntroSequence;

	/** タイトル表示中に繰り返す背景ループ。ループ回数はLevelSequenceActorの再生設定に従う。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title|Sequence")
	TSoftObjectPtr<ULevelSequence> BackgroundLoopSequence;

	/** イントロ内でロゴ登場を始める位置を示すMarked Frameのラベル。見つからなければイントロ終了時に登場させる。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title|Sequence")
	FString LogoMarkerLabel = TEXT("LogoIn");

	/** 開始入力で遷移する研究所Lobby。GameDefaultMapはタイトル自身なので代替に使わない。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title")
	TSoftObjectPtr<UWorld> LobbyLevel;

	/** 決定キー（BoarUIInput）に加えて開始入力として扱うキー。ゲームパッドのSTART（OPTIONS）ボタンなど。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title|Input")
	TArray<FKey> AdditionalStartKeys;

	/** ロゴ登場時のSE（任意）。未設定なら鳴らさない。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title|Audio")
	TObjectPtr<USoundBase> LogoEntranceSound;

	/** 起動直後に黒で覆った画面を、イントロの最初の描画から明けるまでの時間（秒、Real Timeではなくゲーム時間）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Title", meta = (ClampMin = "0.0", Units = "s"))
	float StartupFadeInSeconds = 0.3f;

	/** 表示中のタイトルWidget。このControllerが生成し、EndPlayで外す。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarTitleWidget> TitleWidget;

	/** イントロを再生するMap上のActor。Levelが所有し、Controllerは参照だけを持つ。 */
	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> IntroActor;

	/** 背景ループを再生するMap上のActor。Levelが所有し、Controllerは参照だけを持つ。 */
	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> BackgroundLoopActor;

	/** 進行段階と、各処理を1回だけ許可する判定。 */
	FBoarTitleFlow Flow;

	/** イントロ開始（次のTick）の予約。EndPlayで解除する。 */
	FTimerHandle IntroStartTimer;

	/** イントロのフレーム更新の購読。ロゴ位置の検出と起動時のフェード解除に使い、不要になったら解除する。 */
	FDelegateHandle IntroUpdateHandle;

	/** ロゴ登場Marked Frameのイントロ上の位置（Playerの入力Frame Rate）。見つからなければ未設定。 */
	TOptional<FFrameTime> LogoMarkerTime;

	/** 起動時の黒い覆いを外したか。 */
	bool bStartupCoverRemoved = false;

	/** Mapに置いたLevelSequenceActorからイントロと背景ループを探す（BeginPlayで1回だけ）。 */
	void ResolveSequenceActors();

	/** Loading→Intro。イントロを先頭から再生する。イントロが無ければタイトル表示へ直接進む。 */
	void StartIntro();

	/** イントロのフレーム更新。ロゴ位置への到達と、最初の描画での覆い解除を検出する。 */
	void HandleIntroUpdated(const UMovieSceneSequencePlayer& SequencePlayer, FFrameTime CurrentTime, FFrameTime PreviousTime);

	/** イントロが最後まで再生された（Pause At Endで最終フレームに留まる）。 */
	UFUNCTION()
	void HandleIntroFinished();

	/**
	 * イントロの自然終了・スキップの共通処理。背景ループを開始し、ロゴが未表示なら登場させる。
	 * 終了とスキップが重なっても、背景ループ開始・ロゴ登場は1回だけ行われる。
	 */
	void RevealTitle();

	/**
	 * イントロを最終フレームへ移してから止め、同じフレームで背景ループを先頭から再生する。
	 * イントロを止めずに残すと、同じActorを2つのSequenceが動かして値が平均される
	 * （イントロの最終フレームと背景ループの先頭は同じ絵になるよう作られている）。
	 */
	void StartBackgroundLoop();

	/** ロゴ登場を開始する（1回だけ）。 */
	void StartLogoEntrance();

	/** ロゴ登場Animationの完了通知。 */
	void HandleLogoEntranceFinished();

	/** 背景ループとロゴがそろったら入力待ちへ進め、PRESS STARTを表示する。 */
	void TryEnterWaitingForInput();

	/** 決定入力を進行段階に応じて処理する。 */
	void HandleConfirmPressed();

	/**
	 * 決定SE・PRESS STARTの決定表示の後、既存のメニュー遷移（ACF）でLobbyを開く。
	 * 遷移先が無効なら遷移せず入力待ちへ戻し、操作不能のまま止まらないようにする。
	 */
	void BeginLobbyTransition();

	/** 起動時の黒い覆いを外す（1回だけ）。 */
	void RemoveStartupCover();

	/** イントロのフレーム更新の購読を解除する。 */
	void UnbindIntroUpdate();

	/** 開始入力として扱うキーか。 */
	bool IsStartKey(const FKey& Key) const;
};
