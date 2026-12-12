#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Engine/EngineTypes.h"
#include "BoarAudioTypes.generated.h"

class USoundBase;
class USoundAttenuation;

/**
 * UI共通SEの論理名です。音源はProject Settings > Game > REBoarGetch Audioで設定します。
 * 画面ごとに音源参照をコピーせず、BoarAudioManagerSubsystem::PlayUISoundから鳴らします。
 */
UENUM(BlueprintType)
enum class EBoarUISound : uint8
{
	/** 選択項目の変更（Stage Selectの左右切替など）。 */
	Select,
	/** 決定が受理されたとき。 */
	Confirm,
	/** 戻る・キャンセルが成立したとき。 */
	Cancel,
	/** 未解放Stageなど、操作が拒否されたとき。 */
	Reject,
	/** 画面・メニューを開いたとき。 */
	Open,
	/** 画面・メニューを閉じたとき。 */
	Close
};

/** Lobby系Portal / Stage Entranceの共通SEです。 */
UENUM(BlueprintType)
enum class EBoarPortalSound : uint8
{
	/** Interact入力が受理され、PortalがUIを開く・起動処理へ進んだとき。 */
	InteractAccepted,
	/** Level遷移演出を開始したとき（遷移確定）。 */
	Activate,
	/** 遷移先が無効などで操作を受け付けなかったとき。 */
	Reject,
	/** ステージ・施設からLobbyへ戻るLevel遷移を開始したとき。 */
	ReturnToLobby
};

/**
 * 環境音の種類です。Customは各Emitter / Componentに直接設定した音源だけを使います。
 * それ以外はProject Settingsの共通音源を使うため、同じ種類の音源を一か所で差し替えられます。
 */
UENUM(BlueprintType)
enum class EBoarAmbienceType : uint8
{
	Custom,
	Water,
	Forest,
	Wind,
	Windmill,
	Facility,
	Hologram,
	Ranch,
	/** Portal・Stage Entranceの待機音。 */
	PortalIdle
};

/**
 * 1種類の接地面（Surface Type）で鳴らすPlayerの足音です。
 * Surface Typeの名前はProject Settings > Physics > Physical Surface、地面への割り当てはMaterialのPhys Materialで行います。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarFootstepSurfaceSound
{
	GENERATED_BODY()

	/** この設定を使う接地面です。SurfaceType_Defaultは「材質未設定」を表すため、ここには指定しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TEnumAsByte<EPhysicalSurface> Surface = SurfaceType_Default;

	/** この接地面の足音の候補です。複数あれば1歩ごとに選び直し、直前と同じ音は避けます。空ならPlayer AudioのFootstepを鳴らします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** この接地面の足音に掛ける音量倍率です（FootstepVolumeとAnimNotifyの倍率に乗算）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	/** この接地面の足音に掛けるピッチ倍率です（1 = 元の高さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.1"))
	float PitchMultiplier = 1.0f;
};

/** Playerの移動・動作SEです（BP_BoarPlayerCharacterのPlayer|Audioで設定）。未設定のSEは再生しません。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarPlayerAudioSettings
{
	GENERATED_BODY()

	/** 既定の足音です。SurfaceFootstepsに無い接地面、材質未設定の地面、足元のTraceが外れたときに鳴らします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> Footstep;

	/** プレイヤーの足音に掛ける音量倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0"))
	float FootstepVolume = 0.6f;

	/** 接地面ごとの足音です（UPlayerFootstepAudioComponentが参照）。同じSurfaceを複数登録した場合は先頭を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface", meta = (TitleProperty = "Surface"))
	TArray<FBoarFootstepSurfaceSound> SurfaceFootsteps;

	/**
	 * 1歩ごとにランダムで掛ける音量倍率の範囲です（Min〜Max、1 = 変化なし）。同じ音の連続による単調さを和らげます。
	 * 揺らぎを持つSound Cueを足音に使う場合は1〜1にして、音源側と二重に揺らさないようにします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface")
	FFloatInterval FootstepVolumeVariation = FFloatInterval(0.9f, 1.0f);

	/** 1歩ごとにランダムで掛けるピッチ倍率の範囲です（Min〜Max、1 = 変化なし）。Sound Cue側で揺らす場合は1〜1にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface")
	FFloatInterval FootstepPitchVariation = FFloatInterval(0.96f, 1.04f);

	/** 同じ足の足音を再び鳴らすまでの最短間隔（秒、Game Time）です。BlendSpaceの重なりで同じ接地が二重に通知されても1回にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface", meta = (ClampMin = "0.0", Units = "s"))
	float FootstepMinIntervalPerFoot = 0.1f;

	/** この水平速度（cm/s）未満では足音を鳴らしません。停止・急停止の直後に、ブレンドで残った歩行Animationの通知が鳴るのを防ぎます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface", meta = (ClampMin = "0.0", Units = "cm/s"))
	float FootstepMinSpeed = 30.0f;

	/** 足元の材質を調べるTraceの開始位置を、足のBoneから上へずらす距離（cm）です。Boneが地面へ少しめり込んでいても当たるようにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface", meta = (ClampMin = "0.0", Units = "cm"))
	float FootstepTraceStartOffset = 15.0f;

	/** 足元の材質を調べるTraceの、足のBoneから下への距離（cm）です。届かない場合は既定の足音にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface", meta = (ClampMin = "1.0", Units = "cm"))
	float FootstepTraceDistance = 40.0f;

	/** 足元のTraceで当てるObject Typeです。既定はWorldStatic・WorldDynamic（Boar等のPawnの上を地面と誤認しないためPawnは含めません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Footstep Surface")
	TArray<TEnumAsByte<EObjectTypeQuery>> FootstepTraceObjectTypes = { ObjectTypeQuery1, ObjectTypeQuery2 };

	/** 地上からのJump開始です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> Jump;

	/** 空中での二段ジャンプです。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> DoubleJump;

	/** 通常の着地です。HardLandと排他で、1回の着地で片方だけ鳴ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> Land;

	/** 高所からの強い着地です。未設定の場合はLandを鳴らします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> HardLand;

	/** 空中アミの急降下から地面へ叩き付けて着地したときの音です。落下速度に関係なく、Land・HardLandの代わりに鳴ります。未設定の場合はHardLand（それも未設定ならLand）を鳴らします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> AirNetSlamLand;

	/** この落下速度（cm/s）未満の着地は段差の降下とみなし、着地音を鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinLandSpeed = 250.f;

	/** この落下速度（cm/s）以上の着地をHardLandとして扱います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float HardLandSpeed = 1100.f;

	/**
	 * 通常の着地音（Land・HardLand）を、接地のこの秒数前に鳴らします。落下中に足元を先読みして判定します。
	 * 0で接地した瞬間に鳴らします。先読みで当たらなかった着地は、接地した瞬間に鳴らします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float LandSoundLeadTime = 0.1f;

	/**
	 * 空中アミの急降下からの叩き付け音（AirNetSlamLand）を、接地のこの秒数前に鳴らします。通常の着地より早めに鳴らすための専用値です。
	 * 0で接地した瞬間に鳴らします。急降下は通常の着地より速いため、同じ秒数でも手前の距離は長くなります（最高速1200cm/sで0.13秒 = 約16cm手前）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float AirNetSlamLandLeadTime = 0.13f;

	/** Dash開始です（スタミナ切れで拒否された入力では鳴りません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> DashStart;

	/** Player SEの距離減衰です。未設定ならProject SettingsのDefault World Attenuationを使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TObjectPtr<USoundAttenuation> Attenuation;
};

/** Boar種別ごとのSEです（DA_BoarDataAssetの種別ごとのAudio）。状態遷移・成立イベントでだけ鳴らし、毎フレームの状態確認では鳴らしません。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarArchetypeAudioSettings
{
	GENERATED_BODY()

	/** Playerを新たに認識した瞬間の警戒・鳴き声です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Perception")
	TObjectPtr<USoundBase> Alert;

	/** 警戒音の最短再生間隔です。見失い→再発見の繰り返しで鳴り続けないようにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Perception", meta = (ClampMin = "0.0", Units = "s"))
	float AlertCooldown = 4.f;

	/** 逃走状態へ入った瞬間です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Escape")
	TObjectPtr<USoundBase> EscapeStart;

	/** 逃走Stateを抜けてからこの秒数以内の再開（逃走先への到着→再選択など）は同じ逃走の継続とみなし、EscapeStartを鳴らしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Escape", meta = (ClampMin = "0.0", Units = "s"))
	float EscapeStartMinGap = 2.0f;

	/** 逃走中の大きな切り返し（踏ん張り→停止旋回）開始です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Escape")
	TObjectPtr<USoundBase> PivotStart;

	/** 突進・檻攻撃の予兆（ため）開始です。Redでは回避判断に使う重要音です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Attack")
	TObjectPtr<USoundBase> AttackTelegraph;

	/** 予兆音の音量倍率です。BGM・環境音に埋もれる場合に上げます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Attack", meta = (ClampMin = "0.0"))
	float AttackTelegraphVolume = 1.f;

	/** 予兆音を2D（距離減衰なし）で鳴らします。画面外からの突進も聞き逃さないようにする場合に使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Attack")
	bool bAttackTelegraphAs2D = false;

	/** 突進開始です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Attack")
	TObjectPtr<USoundBase> ChargeStart;

	/** 突進の終了（停止・衝突・後退開始）です。Player命中音はPlayerHitReactionの被弾音、檻命中音はCageのHit音を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Attack")
	TObjectPtr<USoundBase> ChargeEnd;

	/** スタミナが0になり、疲労停止が確定した瞬間です（Blueの捕獲チャンス）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Stamina")
	TObjectPtr<USoundBase> StaminaExhausted;

	/** 疲労停止中だけBoarに追従して鳴るループ音（息切れ等）です。回復・捕獲・Stage終了で停止します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Stamina")
	TObjectPtr<USoundBase> TiredLoop;

	/** スタミナが回復し、逃走を再開できる状態に戻った瞬間です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Stamina")
	TObjectPtr<USoundBase> StaminaRecovered;

	/** AnimNotify_BoarFootstepから鳴らす足音です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	TObjectPtr<USoundBase> Footstep;

	/** このBoar種別の足音に掛ける音量倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement", meta = (ClampMin = "0.0"))
	float FootstepVolume = 0.5f;

	/**
	 * 1歩ごとにランダムで掛けるピッチ倍率の範囲です（Min〜Max、1 = 変化なし）。同じ音源の繰り返しを歩きらしく聞かせます。
	 * 揺らぎを持つSound Cueを足音に使う場合は1〜1にして、音源側と二重に揺らさないようにします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	FFloatInterval FootstepPitchVariation = FFloatInterval(0.92f, 1.08f);

	/** 1歩ごとにランダムで掛ける音量倍率の範囲です（Min〜Max、1 = 変化なし）。FootstepVolumeとAnimNotifyの倍率に乗算します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio|Movement")
	FFloatInterval FootstepVolumeVariation = FFloatInterval(0.85f, 1.0f);

	/** Boar SEの距離減衰です。未設定ならProject SettingsのDefault World Attenuationを使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TObjectPtr<USoundAttenuation> Attenuation;
};
