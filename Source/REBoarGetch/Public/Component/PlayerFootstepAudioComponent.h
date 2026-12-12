#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Components/ActorComponent.h"
#include "Math/RandomStream.h"
#include "PlayerFootstepAudioComponent.generated.h"

class ABoarPlayerCharacter;
class USoundBase;
struct FBoarFootstepSurfaceSound;
struct FBoarPlayerAudioSettings;

/** 足元の接地面をどこから決めたかです。Traceの失敗と材質未設定を区別してログ・テストで確認します。 */
enum class EPlayerFootstepSurfaceSource : uint8
{
	/** 足元のTraceが当たり、Physical MaterialからSurface Typeを得た。 */
	PhysicalMaterial,
	/** 足元のTraceは当たったが、Physical Material未設定（またはSurface TypeがDefault）だった。 */
	NoPhysicalMaterial,
	/** 足元のTraceが地面に届かなかった（段差の縁など）。 */
	TraceMissed
};

/** 足元の接地面を調べた結果です。 */
struct FPlayerFootstepSurface
{
	/** 足音の選択に使うSurface Type。Physical Materialから得られなければSurfaceType_Default。 */
	EPhysicalSurface Surface = SurfaceType_Default;
	/** Surfaceをどこから決めたか。 */
	EPlayerFootstepSurfaceSource Source = EPlayerFootstepSurfaceSource::TraceMissed;
};

// Playerの足音を、接地した足元の地面のSurface Typeに応じて選んで鳴らす演出専用Componentです。
// - 接地タイミングはAnimNotify_BoarFootstep（Animationの接地フレーム）が通知し、このComponentは毎Tickの処理を持ちません。
// - 足元へ1本だけLine Traceし、当たった面のPhysical MaterialからSurface Typeを得ます（複数Materialの地形は面ごとのMaterial）。
// - 音源・音量・揺らぎ・Trace設定はPlayerのPlayer Audio（FBoarPlayerAudioSettings）を正本として参照し、ここには持ちません。
// - 再生はBoarAudioManagerSubsystemへ要求し、SE音量設定・距離減衰は既存の経路に従います。
// - 空中・停止中・Stage進行停止後・同じ足の短時間の重複通知では鳴らしません。Gameplay・移動には関与しません。
/** Playerの足音を接地面に応じて選び、再生を要求する。 */
UCLASS(ClassGroup=(Presentation), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UPlayerFootstepAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerFootstepAudioComponent();

	/**
	 * AnimNotify_BoarFootstepから接地ごとに呼ばれ、条件を満たせば足音を1回鳴らします。
	 * 接地中かどうかはNotify側で確認済みである前提です。FootLocationはWorld座標（cm）の足の位置です。
	 * 所有者がABoarPlayerCharacterでない・ゲームWorldでない場合は何もしません。
	 */
	void HandleFootstep(FName FootBone, const FVector& FootLocation, float NotifyVolumeMultiplier);

	/** FootLocation（World座標、cm）の真下の接地面を調べます。所有者自身と、所有者に取り付いたActor（装備中のGadget等）は無視します。 */
	FPlayerFootstepSurface ResolveSurfaceAt(const FVector& FootLocation) const;

	/**
	 * 接地面に対応する足音の設定を返します。登録が無い、またはSoundsに有効な音源が無い場合はnullptrです（既定の足音を使う）。
	 * SurfaceType_Defaultには常にnullptrを返します。
	 */
	static const FBoarFootstepSurfaceSound* FindSurfaceSound(const FBoarPlayerAudioSettings& Settings, EPhysicalSurface Surface);

	/**
	 * NumCandidates個の候補から1つ選びます。候補が2つ以上なら直前の番号（PreviousIndex）は選びません。
	 * 候補が0ならINDEX_NONEを返します。Streamは選択の乱数源で、呼び出しごとに状態が進みます。
	 */
	static int32 PickVariationIndex(int32 NumCandidates, int32 PreviousIndex, FRandomStream& Stream);

	/** 足音の再生を要求した回数です（テスト・デバッグ用）。 */
	int32 GetPlayedFootstepCount() const { return PlayedFootstepCount; }

	/** 直前に足音を鳴らしたときの接地面です（テスト・デバッグ用）。 */
	const FPlayerFootstepSurface& GetLastSurface() const { return LastSurface; }

protected:
	virtual void BeginPlay() override;

private:
	/** 所有者のPlayerを返します。Player以外に付けられた場合はnullptrです。 */
	const ABoarPlayerCharacter* GetOwnerPlayer() const;

	/** 接地面の音源から今回鳴らす1つを選びます。設定が無ければ既定の足音（未設定ならnullptr）です。 */
	USoundBase* SelectSound(const FBoarPlayerAudioSettings& Settings, const FBoarFootstepSurfaceSound* SurfaceSound, EPhysicalSurface Surface);

	/** 足ごとの最後に足音を鳴らした時刻（秒、Game Time）。BlendSpaceの重複通知を1回にまとめるために使う。 */
	TMap<FName, double> LastFootstepTimeByFoot;

	/** 接地面ごとに直前に選んだ音源の番号。同じ音の連続再生を避けるために使い、Surfaceが変わっても保持する。 */
	TMap<uint8, int32> LastVariationBySurface;

	/** 音源の選択と音量・ピッチの揺らぎに使う乱数。BeginPlayで種を決め、Player 1体ごとに独立する。 */
	FRandomStream VariationStream;

	/** 直前に足音を鳴らしたときの接地面。 */
	FPlayerFootstepSurface LastSurface;

	/** 足音の再生を要求した累計回数。 */
	int32 PlayedFootstepCount = 0;
};
