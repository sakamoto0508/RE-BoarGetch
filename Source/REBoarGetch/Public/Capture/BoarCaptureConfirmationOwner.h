#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BoarCaptureConfirmationOwner.generated.h"

class ABoarBase;
class UWorld;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBoarCaptureConfirmationOwner : public UInterface
{
	GENERATED_BODY()
};

/**
 * 捕獲の確定待ちを所有し、演出の完了・中断を受けて檻への収容を確定する側（WorldのGameMode）の窓口です。
 * 通常Stage（ABoarGameMode）とガジェット試用施設（ABoarGadgetTrialGameMode）が実装し、捕獲演出とBoarは
 * どちらのModeかを知らずに同じ順序（演出開始で確定待ち → 演出完了で確定）で通知します。
 * 実装の無いWorld（Lobby・Net練習場など）では演出だけを再生し、確定（収容・記録）は行いません。
 */
class REBOARGETCH_API IBoarCaptureConfirmationOwner
{
	GENERATED_BODY()

public:
	/** WorldのGameModeが確定待ちの所有者ならそれを返します。無ければnullptr。 */
	static IBoarCaptureConfirmationOwner* Find(const UWorld* World);

	/** 捕獲演出の開始時に、捕獲状態のBoarを確定待ちへ登録します（演出完了まで収容を保留）。 */
	virtual void RegisterPendingCapture(ABoarBase* Boar, bool bStartsNewCaptureUse = true) = 0;
	/** 確定待ちの捕獲を確定します。渡したBoarは確定できなかった場合も確定待ちから外し、確定できたBoarを返します。 */
	virtual TArray<ABoarBase*> CompletePendingCaptures(const TArray<TWeakObjectPtr<ABoarBase>>& Boars) = 0;
	/** 確定せずに確定待ちから外します（対象Destroy・Level破棄・見た目だけの片付け）。 */
	virtual void DiscardPendingCapture(const TWeakObjectPtr<ABoarBase>& Boar) = 0;
	/** 捕獲演出を再生できなかった捕獲を、その場で確定します。 */
	virtual void ConfirmCaptureWithoutPresentation(ABoarBase* Boar, bool bStartsNewCaptureUse) = 0;
};
