#include "Capture/BoarCaptureConfirmationOwner.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"

IBoarCaptureConfirmationOwner* IBoarCaptureConfirmationOwner::Find(const UWorld* World)
{
	// 確定待ちの正本はWorldのGameModeだけが持つ。Actorを走査して別の所有者を探さない。
	AGameModeBase* Mode = World ? World->GetAuthGameMode() : nullptr;
	// Level破棄中（EndPlay後）のGameModeへは通知しない。
	return IsValid(Mode) ? Cast<IBoarCaptureConfirmationOwner>(Mode) : nullptr;
}
