#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"

class AActor;
class UACFCameraDirector;
class UACFCameraSubsystem;
class UACFCameraZoneComponent;

/** FACFCameraZoneRequestState::Update が何をしたか（ログ・テスト用）。 */
enum class EACFCameraZoneRequestEvent : uint8
{
	None,
	/** 前はゾーンが無かった: ゾーンのカメラを要求した。 */
	Requested,
	/** ゾーンからゾーンへ: 新しいゾーンのカメラを要求し、古い要求を解放した（新しい Blend In でブレンドする）。 */
	Switched,
	/** ゾーンからゾーン無しへ: 要求を解放した（画面に出ていれば Blend Out で）。 */
	Released,
	/** ゾーンを選んだまま要求が消えた（やり直しを予定した）。 */
	Lost,
	/** 失った要求を要求し直した。 */
	Retried,
	/** ゾーンのカメラを要求できなかった（プリセットが無い）: 選択が変わるまでやり直さない。 */
	Failed,
};

/** FACFCameraZoneRequestState がプレイヤーから必要とするもの全て（ゾーンのサブシステムが埋める。テストは手で埋める）。 */
struct FACFCameraZoneRequestContext
{
	/** プレイヤーの Director。必須。 */
	UACFCameraDirector* Director = nullptr;

	/** プレイヤーのカメラのサブシステム。設定されていれば要求はこれを通す（出力の Modifier を付けてくれる）。 */
	UACFCameraSubsystem* Camera = nullptr;

	/** 要求の追従の対象（Pawn）。 */
	FACFCameraTarget FollowTarget;

	/** 画面の視点（回転の引き継ぎ用）。 */
	bool bHasViewRotation = false;
	/** 画面の視点の回転。 */
	FRotator ViewRotation = FRotator::ZeroRotator;

	/** プレイヤーの Control Rotation を設定する（Control Rotation で動くカメラへの回転の引き継ぎ）。任意。 */
	TFunction<void(const FRotator&)> SetControlRotation;

	/**
	 * 選択がテレポート（または新しい Pawn）で変わった: 画面ではカットになる（新しいゾーンのカメラは画面を握るときにカットで
	 * 入り、離れるときもカットで戻る）。ゾーンの上の Lock-On / Finisher は自分のブレンドを保つ。
	 */
	bool bCut = false;

	/** やり直しの待ち時間に使う秒数（実時間）。 */
	double Time = 0.0;

	/** ゾーンのカメラの要求の優先度。 */
	int32 Priority = 5;
	/** 最初のやり直しまでの待ち時間（秒、実時間）。 */
	float RetryDelay = 1.f;
	/** やり直しの待ち時間の上限（秒、実時間）。 */
	float RetryMaxDelay = 8.f;
};

/**
 * ローカルプレイヤー 1 人分のゾーンのカメラの要求（README のカメラゾーンの章）。プレイヤーが選んでいるゾーン（Resolver による）と
 * Director の再生中の要求は別のもの。このオブジェクトは、最後に扱ったゾーン（Active Zone）の要求のハンドルを最大1つ持ち、
 * Update のたびに、選んでいるゾーンに合わせる。
 *
 * - ゾーン A → ゾーン B: B を要求し（B の Blend In でブレンドする）、その後 A を普通に解放する。
 * - ゾーン → ゾーン無しで、ゾーンのカメラが画面に出ている: その Blend Out で解放する。下の要求が引き継ぐときは「戻りブレンド付き」
 *   （ReleaseCameraWithReturnBlend: 探索用のカメラ）、UE のカメラが引き継ぐときは「ブレンド付き」（ReleaseCameraWithBlend）。
 * - ゾーン → ゾーン無しで、ゾーンのカメラが隠れている（上に Lock-On / Finisher がある）: 普通に解放する。画面は変わらない。
 * - 回転の引き継ぎ（KeepView）は、ゾーンの要求そのものか、それが画面に出ている間に引き継ぐ要求にだけ行う。
 *   SetAllOrbitRotations は使わず、ゾーンより上の要求にも行わない。
 * - ゾーンを選んだまま要求が消えたら、失うたびに倍になる待ち時間の後で要求し直す（毎フレームではない）。
 *   プリセットの無いゾーンは何も要求せず、やり直さない。
 */
class ACTIONCAMERAFRAMEWORKLEVEL_API FACFCameraZoneRequestState
{
public:
	/** やり直しの待ち時間の下限（秒）。設定の値に関係なくこれより短くしない。 */
	static const double MinRetryDelay;

	/** 要求を Selected に合わせる（null ならゾーン無し）。 */
	EACFCameraZoneRequestEvent Update(const FACFCameraZoneRequestContext& Context, UACFCameraZoneComponent* Selected);

	/** ブレンドの上書きも回転の変更もせずに要求を解放し（World の終了、プレイヤーの消滅）、ゾーンを忘れる。 */
	void Release(UACFCameraDirector* Director);

	UACFCameraZoneComponent* GetActiveZone() const { return ActiveZone.Get(); }
	FACFCameraRequestHandle GetHandle() const { return Handle; }
	/** ゾーンを選んでから（または要求が Retry Max Delay の間生き続けてから）失った回数。 */
	int32 GetNumLost() const { return NumLost; }
	bool IsWaitingForRetry() const { return bWaitingForRetry; }
	double GetNextRetryTime() const { return NextRetryTime; }
	/** ゾーンのカメラを要求できなかったか（プリセットが無い）。 */
	bool HasFailed() const { return bFailed; }
	/** 隠れている間に要求した Keep View のゾーンのカメラが、最初に表示されるまで画面の視点に追従しているか。 */
	bool IsTrackingView() const { return bTrackViewUntilShown; }

private:
	bool Request(const FACFCameraZoneRequestContext& Context, UACFCameraZoneComponent& Zone);
	void Leave(const FACFCameraZoneRequestContext& Context, FACFCameraRequestHandle Old, const UACFCameraZoneComponent* OldZone);
	void WarnSamePriority(const FACFCameraZoneRequestContext& Context);
	void TrackViewWhileHidden(const FACFCameraZoneRequestContext& Context);
	static void HandOffRotation(const FACFCameraZoneRequestContext& Context, FACFCameraRequestHandle Target);

	/** 最後に扱ったゾーン（Active Zone）。寿命は延ばさない。 */
	TWeakObjectPtr<UACFCameraZoneComponent> ActiveZone;
	/** Active Zone があるか（ゾーンが破棄されても、要求を片付けるまで true のまま）。 */
	bool bHasActiveZone = false;
	/** Active Zone の要求のハンドル（無ければ無効）。 */
	FACFCameraRequestHandle Handle;
	/** 要求の追従の対象。Pawn が変わったら差し替える。 */
	FACFCameraTarget FollowTarget;
	/** 要求した時刻（実時間・秒）。 */
	double RequestTime = 0.0;
	/** 次にやり直す時刻（実時間・秒）。 */
	double NextRetryTime = 0.0;
	/** ゾーンを選んでから要求を失った回数（待ち時間の倍化に使う）。 */
	int32 NumLost = 0;
	/** やり直しを待っているか。 */
	bool bWaitingForRetry = false;
	/** ゾーンのカメラを要求できなかったか（プリセットが無い）。 */
	bool bFailed = false;
	/** 同じ優先度のゲームの要求があるという警告を出したか（プレイヤーごとに1回だけ出すため）。 */
	bool bWarnedSamePriority = false;
	/** 最初に表示されるまで、画面の視点に追従するか。 */
	bool bTrackViewUntilShown = false;
};
