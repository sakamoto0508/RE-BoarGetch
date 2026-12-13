#pragma once

#include "CoreMinimal.h"
#include "Audio/BoarAudioTypes.h"

class APlayerController;
class UBoxComponent;

namespace BoarFacilityInteraction
{
	/** 施設の既存BoxをPawn検知専用にします。寸法とNavigation設定は各施設が決めます。 */
	void ConfigurePawnTrigger(UBoxComponent& Trigger);

	/** 自動進入の通知元がローカルプレイヤーのPawnなら、そのControllerを返します。 */
	APlayerController* GetLocalPlayer(const AActor* Other);

	/** 入力時点でローカルプレイヤーの現在のPawnが指定のTrigger内にいるか確認します。 */
	bool IsLocalPlayerInRange(const APlayerController* Controller, const UBoxComponent* Trigger);

	/** 施設が決定した操作音を、施設のWorldに属する既存の音声管理へ渡します。 */
	void PlayPortalSound(AActor& Facility, EBoarPortalSound Sound);
}
