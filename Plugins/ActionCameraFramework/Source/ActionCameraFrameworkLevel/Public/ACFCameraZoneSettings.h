#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ACFCameraZoneSettings.generated.h"

/** Project Settings > Plugins > Action Camera Framework Zones（README のカメラゾーンの章）。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Action Camera Framework Zones"))
class ACTIONCAMERAFRAMEWORKLEVEL_API UACFCameraZoneSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UACFCameraZoneSettings();

	/**
	 * 全てのゾーンのカメラの要求の優先度（各ローカルプレイヤーは最大1つ持ち、ゾーン同士はゾーンの間で決める）。
	 * 約束: ゲームの探索用のカメラはこの値より下（推奨は 0）、ゾーンより勝たなければならないカメラは上
	 * （Lock-On・エイム・シーケンス。サンプルは 10 と 1000）。同じ優先度のゲームの要求は、ゾーンと「一番新しいものが勝つ」で
	 * 競合する。ゾーンのサブシステムはそれを見つけると、プレイヤーごとに1回警告を出す。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Requests")
	int32 ZoneRequestPriority = 5;

	/**
	 * プレイヤーがゾーンにいる間に消えたゾーンの要求（ゲームが解放した、Instigator を失った）を、この待ち時間（秒、実時間）の後で
	 * 要求し直す。さらに失うたびに Max Retry Delay まで倍にする。ゾーンを出るか、要求が Max Retry Delay の間生き続けたら
	 * 元に戻す。0.1 秒より短くはしない。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Requests", meta = (ClampMin = "0.1", Units = s))
	float RequestRetryDelay = 1.f;

	/** やり直しの待ち時間の上限（秒、実時間）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Requests", meta = (ClampMin = "0.1", Units = s))
	float RequestRetryMaxDelay = 8.f;

	/**
	 * 2回のゾーンの更新（1フレーム）の間にこれより遠くへ動いた Pawn はテレポートしたとみなす。ゾーンをすぐに決め直し
	 * （Enter / Exit Delay と Exit Margin なし）、ゾーンのカメラはカットで変わる。プレイヤーの ACF のカメラへのゲームの
	 * NotifyTeleport と、新しい Pawn もテレポートとみなす。
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Selection", meta = (ClampMin = "1.0", Units = cm))
	float TeleportDistance = 1000.f;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
