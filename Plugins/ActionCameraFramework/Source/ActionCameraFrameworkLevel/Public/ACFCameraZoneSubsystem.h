#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ACFCameraZoneRequests.h"
#include "ACFCameraZoneSubsystem.generated.h"

class UACFCameraZoneComponent;
class ULocalPlayer;
class UACFCameraSubsystem;
class AActor;
class APlayerController;

/** （Blueprint）ローカルプレイヤーが選んでいるゾーンが変わった。どちらのゾーンも null（ゾーン無し）のことがある。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FACFCameraZoneChangedSignature, APlayerController*, PlayerController, UACFCameraZoneComponent*, PreviousZone, UACFCameraZoneComponent*, NewZone);

#if !UE_BUILD_SHIPPING
/** ResetCost からのゾーンの更新の負荷（計測用。Development ビルドのみで、既定はオフ）。 */
struct FACFCameraZoneCost
{
	/** 登録されたゾーンの点判定（FindCandidate のループ）。 */
	uint64 GeometryCycles = 0;
	/** 候補に対する ACFCameraZoneResolver::Resolve。 */
	uint64 ResolverCycles = 0;
	/** プレイヤーのゾーンの要求（FACFCameraZoneRequestState::Update と、その Director の呼び出し）。 */
	uint64 RequestCycles = 0;
	/** 計測したプレイヤーの更新の回数。 */
	int32 Updates = 0;
	/** 点判定したゾーンの数。 */
	int32 ZonesTested = 0;
	/** Resolver に渡した候補の数。 */
	int32 Candidates = 0;
};
#endif

/** Debugger 用の、ゾーンのサブシステムが1人のプレイヤーについて知っていること（読み取り専用のコピー）。 */
struct FACFCameraZonePlayerDebug
{
	/** 選んでいるゾーン（Resolver と待ち時間による）。無ければ null。 */
	TWeakObjectPtr<UACFCameraZoneComponent> Selected;
	/** 待ち時間を待っている候補（bHasPending でゾーンが null なら、ゾーン無しへ離れるのを待っている）。 */
	bool bHasPending = false;
	/** 待っている候補のゾーン。 */
	TWeakObjectPtr<UACFCameraZoneComponent> Pending;
	/** 候補を待ち始めてからの秒数（ゲーム時間）。 */
	float PendingElapsed = 0.f;
	/** 待っている変化に必要な待ち時間: max(選んでいるゾーンの Exit Delay, 候補の Enter Delay)。 */
	float PendingRequired = 0.f;
	/** このプレイヤーで見つけたテレポートと Pawn の変化の回数。 */
	int32 NumTeleports = 0;
	/** このサブシステムがプレイヤーのために持つ、ゾーンのカメラの要求（FACFCameraZoneRequestState）。 */
	TWeakObjectPtr<UACFCameraZoneComponent> RequestZone;
	/** ゾーンのカメラの要求のハンドル（無ければ無効）。 */
	FACFCameraRequestHandle ZoneRequest;
	/** ゾーンのカメラを要求できなかったか（プリセットが無い）。 */
	bool bRequestFailed = false;
	/** 失った要求のやり直しを待っているか。 */
	bool bWaitingForRetry = false;
	/** ゾーンを選んでから要求を失った回数。 */
	int32 NumLost = 0;
	/** やり直しまでの秒数（実時間。待っているときだけ）。 */
	double RetryIn = 0.0;
	/** 最初に表示されるまで、画面の視点に追従しているか。 */
	bool bTrackingView = false;
	/** ゾーンの要求を止めているか（Suppress Zone Requests）: 選択は続くが、要求は持たない。 */
	bool bRequestsSuppressed = false;
};

/** プレイヤーのゾーンの1回分の更新（フレーム処理が全て埋める。直接の呼び出しは Location だけ設定してもよい）。 */
struct FACFCameraZonePlayerUpdate
{
	/** ゾーンと判定する点（Pawn の位置）。null なら Pawn が無く、すぐにゾーンを離れる。 */
	const FVector* Location = nullptr;

	/** 前回の更新からのゲーム時間（Enter / Exit Delay 用）。0 なら時間は進まない。 */
	float DeltaTime = 0.f;

	/**
	 * 位置の持ち主の Pawn。前回の更新と違う Pawn（Possess、リスポーン）はテレポートのように決め直す。同じ Pawn が Teleport Distance
	 * より大きく飛んだときも同じ。null なら Pawn を追わない（直接の呼び出し）。
	 */
	const AActor* Pawn = nullptr;

	/** テレポート（ゲームの NotifyTeleport、または呼び出し元の指定）: 待ち時間も Exit Margin もなく、すぐにカットで決め直す。 */
	bool bTeleport = false;
};

/**
 * World のカメラゾーンと、各ローカルプレイヤーが選んでいるゾーン（README のカメラゾーンの章）。
 *
 * - ゾーンは BeginPlay から EndPlay（破棄・レベルストリーミング・プレイの終了）まで登録される。一覧は弱参照で持つ。
 * - 選択: World の全てのローカルプレイヤーについて、プレイヤーの Pawn の位置から1フレームに1回、登録された全てのゾーンに
 *   ACFCameraZoneResolver を掛ける。サブシステムは World の Tickable のオブジェクトと一緒に Tick し、Actor の後（Pawn は移動済み）、
 *   同じフレームのカメラ更新の前に動く。ACF に要求が無いときも動き（OnPreEvaluate は ACF の出力の Modifier が付いている間しか
 *   来ないため）、ゲームの Pause 中は動かない。ローカルプレイヤーごとに状態を持ち、Pawn の無いプレイヤーは何も選ばない。
 * - 登録を解除された・無効にされたゾーンはすぐに離れる。それを選んでいたプレイヤーは、次のフレームを待たずに最後の位置から
 *   決め直す（次のゾーン、または無し）。
 * - 別のゾーン（Pending Candidate）は、Enter / Exit Delay の間 Resolver の答えであり続けてから選択になる。候補が変わったら
 *   待ち直し、候補が選択に戻ったら待ちをやめる（待っている間は何も要求しない）。テレポート（距離、ゲームの NotifyTeleport）、
 *   新しい Pawn、Pawn の消滅、無効化・除去された選択中のゾーンは、すぐに選択を変える（テレポートは Exit Margin もなく、カットで）。
 * - 決め直すたびに、プレイヤーのゾーンのカメラの要求を選択に合わせる（FACFCameraZoneRequestState: プレイヤーごとに最大1つ、
 *   Priority は UACFCameraZoneSettings::ZoneRequestPriority）。要求は、ゾーンを出たとき、無効化・破棄・ストリーミングで除去
 *   されたとき、プレイヤーがこの World を出た・削除されたとき、World が終わったときに解放する。
 * - 通知と再入（README「通知と再入」の章）: 選択の変化は、それを起こした呼び出しが自分の処理を全て終えた後で受け取る側に伝える
 *   （変化ごとに OnZoneSelectionChanged、次に OnZoneChanged）。その時点で、触れた全てのプレイヤーの選択とゾーンの要求は最新で、
 *   プレイヤーの状態への参照は持っていない。変化はそれぞれ1回、起きた順に伝える。受け取る側はこのサブシステムのどの関数を
 *   呼んでもよい（どのプレイヤーの UpdatePlayer でも、RemovePlayer でも、ゾーンの有効化・無効化・破棄でも）。その呼び出しによる
 *   変化は、同じ配信の中で今の変化の後に伝える（入れ子の Broadcast はしない）。1回の配信で最大 1024 件（残りは次の呼び出しで）。
 *   World が終わった後は何も伝えない。
 */
UCLASS(BlueprintType)
class ACTIONCAMERAFRAMEWORKLEVEL_API UACFCameraZoneSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** C++ 用: （ローカルプレイヤー、前のゾーン、新しいゾーン）。どちらのゾーンも null のことがある。選択が変わったときに呼ぶ（いつかはクラスの
	 *  コメントを参照: 変化とそのゾーンの要求の後で、プレイヤーの状態を更新している最中には呼ばない）。 */
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnZoneSelectionChanged, ULocalPlayer*, UACFCameraZoneComponent*, UACFCameraZoneComponent*);
	/** 選択が変わったときの C++ 用の通知（OnZoneChanged より先に呼ぶ）。 */
	FOnZoneSelectionChanged OnZoneSelectionChanged;

	/** （Blueprint）ローカルプレイヤーが選んでいるゾーンが変わった（Enter / Exit Delay の後。テレポートならすぐ）。 */
	UPROPERTY(BlueprintAssignable, Category = "Action Camera|Zone", meta = (DisplayName = "On ACF Camera Zone Changed"))
	FACFCameraZoneChangedSignature OnZoneChanged;

	/** （Blueprint）プレイヤーがいるゾーン（選んでいるゾーン）。無ければ null。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Zone", meta = (DisplayName = "Get ACF Camera Zone"))
	UACFCameraZoneComponent* GetZoneOfPlayer(const APlayerController* PlayerController) const;

	/**
	 * 1つ以上の止め元が止めている間は、どのプレイヤーにもゾーンのカメラを要求しない（ゾーンの要求は今解放する。画面に出ていれば
	 * ゾーンの Blend Out で）。選択と待ち時間は続く。最後の止め元が解除される（または破棄される）と、ゾーンの中にいるプレイヤーは
	 * そのカメラを取り戻す。ゾーンのカメラを意図的に止めたいとき（カットシーン、メニュー）は、ゾーンの要求を解放するのではなく
	 * これを使う（解放しても、ゾーンのサブシステムが要求し直すため）。同じ止め元は1回だけ数える。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Zone", meta = (DefaultToSelf = "Source", DisplayName = "Suppress ACF Camera Zone Requests"))
	void SuppressZoneRequests(UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Action Camera|Zone", meta = (DefaultToSelf = "Source", DisplayName = "Release ACF Camera Zone Request Suppression"))
	bool ReleaseZoneRequestSuppression(UObject* Source);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Zone", meta = (DisplayName = "Are ACF Camera Zone Requests Suppressed"))
	bool AreZoneRequestsSuppressed() const;

#if !UE_BUILD_SHIPPING
	/** ゾーンの更新の負荷を計る（FACFCameraZoneCost）。既定はオフ。テスト・ACF.Zone.Profile 用。 */
	void SetCostRecording(bool bEnabled) { bRecordCost = bEnabled; Cost = FACFCameraZoneCost(); }
	/** ACF.Zone.Profile: 次の Frames 回のフレームの更新を計り、結果をログに出す。 */
	void StartProfile(int32 Frames);
	bool IsRecordingCost() const { return bRecordCost; }
	void ResetCost() { Cost = FACFCameraZoneCost(); }
	const FACFCameraZoneCost& GetCost() const { return Cost; }
#endif

	//~ UWorldSubsystem
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** ゾーンから呼ばれる（BeginPlay / EndPlay / Set Zone Enabled）。 */
	void RegisterZone(UACFCameraZoneComponent* Zone);
	void UnregisterZone(UACFCameraZoneComponent* Zone);
	void NotifyZoneChanged(UACFCameraZoneComponent* Zone);

	/** 登録されていて、まだ存在するゾーン（登録順）。 */
	void GetZones(TArray<UACFCameraZoneComponent*>& Out) const;
	int32 GetNumZones() const;

	/**
	 * Location でのプレイヤーのゾーンを決めて覚える（Location が null なら Pawn が無く、何も選ばない）。フレーム処理は Pawn の位置で
	 * 呼ぶ。テストやツールは直接呼んでもよい。選ばれたゾーンを返す。
	 */
	UACFCameraZoneComponent* UpdatePlayer(ULocalPlayer* Player, const FVector* Location);

	/** 上と同じものを、ゲーム時間（Enter / Exit Delay）、Pawn（テレポート・Pawn の変化の検出）、テレポートの指定つきで行う。 */
	UACFCameraZoneComponent* UpdatePlayer(ULocalPlayer* Player, const FACFCameraZonePlayerUpdate& Update);

	/**
	 * プレイヤーの選択になるのを待っているゾーン（Enter / Exit Delay）。待っているものが無ければ false。OutZone が null で
	 * true なら、ゾーン無しへ離れるのを待っている。
	 */
	bool GetPendingZone(const ULocalPlayer* Player, UACFCameraZoneComponent*& OutZone, float& OutElapsed) const;

	/** プレイヤーで見つけたテレポート（距離、NotifyTeleport、指定）と Pawn の変化の回数。テスト・デバッグ用。 */
	int32 GetNumTeleports(const ULocalPlayer* Player) const;

	/** プレイヤーの選択・待っている変化・ゾーンの要求をまとめたコピー。プレイヤーが分からなければ false。 */
	bool GetPlayerDebug(const ULocalPlayer* Player, FACFCameraZonePlayerDebug& Out) const;

	/** プレイヤーが選んでいるゾーン。無ければ（またはプレイヤーが分からなければ）null。 */
	UACFCameraZoneComponent* GetSelectedZone(const ULocalPlayer* Player) const;

	/** 状態を持つローカルプレイヤーの数（消えたプレイヤーは次の更新で外れる）。 */
	int32 GetNumPlayerStates() const;

	/**
	 * プレイヤーのゾーンの要求を解放し、その状態を今すぐ捨てる（削除中のローカルプレイヤー、テストの素のローカルプレイヤー）。
	 * GameInstance のプレイヤーは、これを呼ばなくてもフレーム処理が外す。状態を持っていたら true。
	 */
	bool RemovePlayer(const ULocalPlayer* Player);

	/**
	 * 全てのプレイヤーのゾーンのカメラの要求を解放し（普通の解放）、選択を消す（World の終了時と同じ処理）。
	 * 次のフレームで、まだゾーンの中にいるプレイヤーは選び直して要求し直す。
	 */
	void ReleaseAllZoneRequests();

	/** プレイヤーのゾーンのカメラの要求（無ければ無効: ゾーン無し、プリセット無し、または失ってやり直しを待っている）。 */
	FACFCameraRequestHandle GetZoneRequest(const ULocalPlayer* Player) const;

	/** プレイヤーの要求の状態（プレイヤーが分からなければ null）。テスト・デバッグ用。 */
	const FACFCameraZoneRequestState* GetRequestState(const ULocalPlayer* Player) const;

private:
	/** ローカルプレイヤー1人分のゾーンの状態。 */
	struct FPlayerState
	{
		/** 状態の持ち主のローカルプレイヤー。寿命は延ばさない。 */
		TWeakObjectPtr<ULocalPlayer> Player;
		/** 選んでいるゾーン。無ければ null。 */
		TWeakObjectPtr<UACFCameraZoneComponent> Selected;
		/** 最後に判定した位置（ワールド座標）。 */
		FVector Location = FVector::ZeroVector;
		/** Location が有効か（Pawn がいたか）。 */
		bool bHasLocation = false;
		/** フレーム処理が更新するか（GameInstance のプレイヤー）。直接の UpdatePlayer の呼び出しだけで更新するのではない。 */
		bool bDrivenByTick = false;
		/** このプレイヤーのゾーンのカメラの要求。 */
		FACFCameraZoneRequestState Request;
		/** 待ち時間を待っている候補（bHasPending でゾーンが null なら、ゾーン無しへ離れるのを待っている）。 */
		TWeakObjectPtr<UACFCameraZoneComponent> Pending;
		/** 候補を待っているか。 */
		bool bHasPending = false;
		/** 候補を待ち始めてからの秒数（ゲーム時間）。 */
		float PendingElapsed = 0.f;
		/** 前回の更新の Pawn（Pawn の変化の検出用）。 */
		TWeakObjectPtr<const AActor> LastPawn;
		/** 前回のフレームの Director のテレポートの回数（NotifyTeleport の検出用）。 */
		uint32 LastTeleportCount = 0;
		/** LastTeleportCount が有効か。 */
		bool bHasTeleportCount = false;
		/** このプレイヤーで見つけたテレポートと Pawn の変化の回数。 */
		int32 NumTeleports = 0;
	};

	/** 決め直しで選択をどう変えてよいか。 */
	enum class EResolveMode : uint8
	{
		/** Pending Candidate とその待ち時間を通す。Exit Margin を使う。 */
		Normal,
		/** すぐに（待ち時間なしで）: 選んでいたゾーンが消えた・無効になった、または Pawn が無い。Exit Margin を使う。 */
		Immediate,
		/** すぐに、Exit Margin なしで、カメラはカットで変わる（テレポート、新しい Pawn）。 */
		Teleport,
	};

	FPlayerState& FindOrAddState(ULocalPlayer* Player);
	void Resolve(FPlayerState& State, EResolveMode Mode = EResolveMode::Normal, float DeltaTime = 0.f);
	/** プレイヤーの位置での Resolver の答え（bUseMargin なら、選んでいるゾーンには Exit Margin を使う）。 */
	UACFCameraZoneComponent* FindCandidate(const FPlayerState& State, const UACFCameraZoneComponent* Selected, bool bUseMargin) const;
	/** 登録されていて、有効で、形があるか。 */
	bool IsUsable(const UACFCameraZoneComponent* Zone) const;
	void ResolvePlayersOf(const UACFCameraZoneComponent* Zone);
	/** プレイヤーのゾーンのカメラの要求を、その選択に合わせる。 */
	void SyncRequest(FPlayerState& State, bool bCut = false);
	/** プレイヤーのゾーンの要求を解放し（ブレンドの上書きなし）、その選択を忘れる。 */
	void ReleasePlayer(FPlayerState& State);

	/** まだ生きている止め元（破棄されたものを外す。変わったら true）。 */
	bool PruneSuppressionSources();
	/** 全てのプレイヤーのゾーンの要求を合わせる（止め元が変わった後）。 */
	void SyncAllRequests();

	/** 伝えるのを待っている選択の変化（Players への参照は持たない。受け取る側がプレイヤーを追加・削除することがあるため）。 */
	struct FZoneNotification
	{
		/** 変化があったローカルプレイヤー。 */
		TWeakObjectPtr<ULocalPlayer> Player;
		/** 前のゾーン（null ならゾーン無し）。 */
		TWeakObjectPtr<UACFCameraZoneComponent> Previous;
		/** 新しいゾーン（null ならゾーン無し）。 */
		TWeakObjectPtr<UACFCameraZoneComponent> New;
	};

	/** 選択を変える公開の入口。一番外側のものが、終わったときに受け取る側へ伝える。 */
	struct FNotifyScope
	{
		explicit FNotifyScope(UACFCameraZoneSubsystem& InOwner) : Owner(InOwner) { ++Owner.NotifyDepth; }
		~FNotifyScope()
		{
			if (--Owner.NotifyDepth == 0)
			{
				Owner.DispatchNotifications();
			}
		}
		/** 深さを数える対象のサブシステム。 */
		UACFCameraZoneSubsystem& Owner;
	};

	/** 待っている変化を、先入れ先出しで伝える（再入した呼び出しはキューに入れるだけ）。 */
	void DispatchNotifications();

	/** 伝えるのを待っている変化。 */
	TArray<FZoneNotification> PendingNotifications;
	/** FNotifyScope の入れ子の深さ。 */
	int32 NotifyDepth = 0;
	/** 伝えている最中か（再入しても入れ子で伝えないため）。 */
	bool bNotifying = false;
	/** World が終わり、もう伝えないか。 */
	bool bNotificationsClosed = false;

	/** 登録されたゾーン（登録順）。寿命は延ばさない。 */
	TArray<TWeakObjectPtr<UACFCameraZoneComponent>> Zones;
	/** ローカルプレイヤーごとの状態。 */
	TArray<FPlayerState> Players;
	/** ゾーンの要求を止めている止め元。破棄されたものは外す。 */
	TArray<TWeakObjectPtr<UObject>> SuppressionSources;
#if !UE_BUILD_SHIPPING
	void ReportProfile();
	/** ゾーンの更新の負荷を計っているか。 */
	bool bRecordCost = false;
	/** 計った負荷。 */
	mutable FACFCameraZoneCost Cost;
	/** ACF.Zone.Profile の残りのフレーム数。 */
	int32 ProfileFramesLeft = 0;
	/** ACF.Zone.Profile で計ったフレームごとの CPU サイクル。 */
	TArray<uint64> ProfileTickCycles;
#endif
};
