#pragma once

#include "CoreMinimal.h"
#include "PlayerActionRules.generated.h"

/** アニメーションや入力可否の判断に使用するプレイヤーの行動状態です。 */
UENUM(BlueprintType)
enum class EPlayerActionState : uint8
{
	/** 地上で入力がなく待機している状態です。 */
	Idle,
	/** 通常速度で地上移動している状態です。 */
	Walk,
	/** ダッシュ速度で地上移動している状態です。 */
	Run,
	/** 1回目のジャンプで上昇している状態です。 */
	Jump,
	/** 2回目のジャンプで上昇している状態です。 */
	DoubleJump,
	/** 空中を落下している状態です。 */
	Fall,
	/** 被弾によって操作不能になっている状態です。 */
	Stun,
	/** ガジェットを使用している状態です。 */
	UseGadget,
	/** 捕獲処理を実行している状態です。 */
	Capture,
	/** ポーズ中の表示状態。中断前の実行状態は保持します。 */
	Menu,
	/** HP0でダウンした状態。GameOver演出のダウンアニメを再生し、通常状態へ戻りません。 */
	Down
};

/** 行動の可否と行動状態を決めるための、その時点のPlayerの状態です。値はCharacterが集めて渡します。 */
struct FPlayerActionStatus
{
	/** Stageの進行が許可されているか（Stage開始前・停止中・Clear/GameOver後はfalse）。 */
	bool bStageProgressAllowed = true;
	/** 被弾Stun中か。 */
	bool bStunned = false;
	/** HP0でダウンしているか。 */
	bool bDowned = false;
	/** ガジェット使用中か。 */
	bool bGadgetInUse = false;
	/** 使用開始時に確定した、使用中の移動可否です。 */
	bool bGadgetUseAllowsMovement = false;
	/** 使用中のガジェットがHold型か（OneShot型ならfalse）。 */
	bool bGadgetUseIsHold = false;
	/** 空中アミ捕獲を実行中か。 */
	bool bAirNetDropActive = false;
	/** 使用を途中で打ち切り、ダッシュ・ジャンプ・Slot切替へ移れる区間か（剣の攻撃の後半）。 */
	bool bGadgetUseCancelable = false;
	/** CharacterMovementが空中（Falling）か。 */
	bool bFalling = false;
	/** Dash速度を適用中か。 */
	bool bDashing = false;
};

/**
 * Playerの行動の可否と、地上・空中の行動状態の決め方です。WorldもActorも持ちません。
 * 状態の適用（SetPlayerActionState）・入力の処理はCharacterが行います。
 */
struct REBOARGETCH_API FPlayerActionRules
{
	/**
	 * 通常のGameplay行動を止める条件です（Stage停止・Stun・Downed）。
	 * 視点入力や空中アミ専用の操舵など、個別の契約を持つ操作には専用の判定を使います。
	 */
	static bool IsGameplayBlocked(const FPlayerActionStatus& Status);

	/** 移動・ジャンプ・ダッシュを受け付けられるか。使用中は開始時に保存した移動可否に従います。 */
	static bool CanUseMovement(const FPlayerActionStatus& Status);

	/**
	 * 水平移動入力を受け取れるか。空中アミ専用の操舵が有効なら、Stun・Downed以外では
	 * 通常の移動可否に関わらず許可します。Controllerの入力ロックは実際の入力適用時に従います。
	 */
	static bool CanApplyMovementInput(const FPlayerActionStatus& Status, bool bAirSteering);

	/** 進行中の接触被弾を状態上受けられるか。接触相手の有効性・攻撃窓・HP処理は呼び出し側が扱います。 */
	static bool CanReceiveBoarContact(const FPlayerActionStatus& Status, bool bInvincible);

	/** ダッシュ・ジャンプ・Slot切替のために、今のガジェットの使用を打ち切れるか。 */
	static bool CanCancelGadgetUse(const FPlayerActionStatus& Status);

	/** プレイ中のクイックSlot切替を受け付けられるか。Hold使用中と打ち切れる区間は可、それ以外のOneShot使用中（アミ・空中アミ）は不可です。 */
	static bool CanSwitchGadgetSlot(const FPlayerActionStatus& Status);

	/**
	 * 移動可能なHold型ガジェット（ボアレーダー等）を構えて静止している間、カメラの左右へ身体を旋回させるか。
	 * 移動入力がある・まだ動いている間は移動方向への向きを優先するためfalseです。移動を止める使用（アミ）は対象外です。
	 */
	static bool ShouldTurnTowardCameraWhileHolding(const FPlayerActionStatus& Status, bool bHasMoveInput, bool bStationary);

	/** Gadget使用開始・捕獲など、Gadget使用中は受け付けない行動入力を止める状態か。 */
	static bool IsActionLocked(const FPlayerActionStatus& Status);

	/**
	 * 地上での行動状態を決めます（使用中はUseGadget、入力なしはIdle、入力ありはDashに応じてRun/Walk）。
	 * 行動が止まっている・空中にいるときは変えないため、未設定を返します。
	 */
	static TOptional<EPlayerActionState> ResolveGroundState(const FPlayerActionStatus& Status, bool bHasMoveInput);

	/**
	 * 移動モードが変わったときの行動状態を決めます。空中なら二段ジャンプ後はDoubleJump、それ以外はFall、地上ならResolveGroundStateに従います。
	 * Stun・Downed・捕獲中（CurrentStateがCapture）は変えないため、未設定を返します。空中アミ捕獲中はCharacterが先に扱います。
	 */
	static TOptional<EPlayerActionState> ResolveMovementModeState(
		const FPlayerActionStatus& Status, EPlayerActionState CurrentState, int32 JumpCount, bool bHasMoveInput);
};
