#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACFSequencerTypes.h"
#include "ACFSequencerTestListener.generated.h"

class ALevelSequenceActor;
class ULevelSequencePlayer;
class APlayerController;

/**
 * テスト専用: Sequencer 連携のイベント（Dynamic Delegate）を数える。UHT はビルド構成ごとにクラスを除外できないので、
 * テスト以外のビルドにもこの小さなクラスは存在する（クラス選択には出ない）。
 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UACFSequencerTestListener : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void HandleStarted(APlayerController* PlayerController, ALevelSequenceActor* SequenceActor)
	{
		++NumStarted;
		LastStartedController = PlayerController;
		Record(true, PlayerController, SequenceActor);
		if (OnStarted)
		{
			OnStarted(PlayerController, SequenceActor);
		}
	}

	UFUNCTION()
	void HandleEnded(APlayerController* PlayerController, ALevelSequenceActor* SequenceActor, EACFSequencerReturnKind ReturnKind)
	{
		++NumEnded;
		LastEndedController = PlayerController;
		LastReturnKind = ReturnKind;
		ReturnKinds.Add(ReturnKind);
		Record(false, PlayerController, SequenceActor);
		if (OnEnded)
		{
			OnEnded(PlayerController, SequenceActor);
		}
	}

	/** 全ての配信（順番どおり）。フレームと、それが（テスト用の PCM の）カメラ更新の中で起きたかを持つ。 */
	struct FEvent
	{
		/** 開始の通知か（false なら終了）。 */
		bool bStarted = false;
		/** 配信された Engine のフレーム。 */
		uint64 Frame = 0;
		/** カメラ更新の中で配信されたか。 */
		bool bDuringCameraUpdate = false;
		/** 通知の PlayerController。寿命は延ばさない。 */
		TWeakObjectPtr<APlayerController> Controller;
		/** 通知の Level Sequence Actor。寿命は延ばさない。 */
		TWeakObjectPtr<ALevelSequenceActor> Sequence;
	};
	/** 受け取った全ての配信。 */
	TArray<FEvent> Events;
	/** ハンドラの中で動く、Blueprint のような反応（SetViewTarget、Stop、要求の解放など）。開始の通知のとき。 */
	TFunction<void(APlayerController*, ALevelSequenceActor*)> OnStarted;
	/** ハンドラの中で動く反応。終了の通知のとき。 */
	TFunction<void(APlayerController*, ALevelSequenceActor*)> OnEnded;
	/** カメラ更新の中で受け取った配信の数（0 でなければならない）。 */
	int32 DeliveriesDuringCameraUpdate = 0;

	void Record(bool bStarted, APlayerController* PlayerController, ALevelSequenceActor* SequenceActor);

	/** OnFinished に結び付けて「終了と同じフレームに次の Sequence を再生する」ケースを作る。 */
	UFUNCTION()
	void PlayNext();

	/** 終了と同じフレームに再生する、次の Sequence の Player。 */
	TWeakObjectPtr<ULevelSequencePlayer> Next;
	/** 次の Sequence を再生した Engine のフレーム。 */
	uint64 NextPlayedFrame = 0;

	/** 受け取った開始の通知の数。 */
	int32 NumStarted = 0;
	/** 受け取った終了の通知の数。 */
	int32 NumEnded = 0;
	/** 最後の終了の通知の戻り方。 */
	EACFSequencerReturnKind LastReturnKind = EACFSequencerReturnKind::Cut;
	/** 終了の通知の戻り方（順番どおり）。 */
	TArray<EACFSequencerReturnKind> ReturnKinds;
	/** 最後の開始の通知の PlayerController。 */
	TWeakObjectPtr<APlayerController> LastStartedController;
	/** 最後の終了の通知の PlayerController。 */
	TWeakObjectPtr<APlayerController> LastEndedController;
};
