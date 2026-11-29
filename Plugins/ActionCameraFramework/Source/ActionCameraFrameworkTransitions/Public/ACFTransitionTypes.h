#pragma once

#include "CoreMinimal.h"
#include "ACFTransitionTypes.generated.h"

class UCurveFloat;
class UMaterialInterface;
class USoundBase;
class UTexture;

ACTIONCAMERAFRAMEWORKTRANSITIONS_API DECLARE_LOG_CATEGORY_EXTERN(LogACFTransition, Log, All);

/**
 * 画面の遷移の演出（README の Transition の章）。数値は固定の ID で、番号を振り直してはいけない（プリセット・コンソールコマンド・
 * 保存された設定が使う）。どの ID も M_ACFTransition（Scripts/Transitions/ACFTransitionEffects.hlsl）で自分の模様を描く。
 * 名前・分類・既定値はカタログ（ACFTransitionCatalog.h）にある。
 */
UENUM(BlueprintType)
enum class EACFTransitionEffect : uint8
{
	None = 0 UMETA(Hidden),
	BlackFade = 1,
	WhiteFlash = 2,
	ColorFade = 3,
	CrossDissolve = 4,
	HorizontalWipe = 5,
	DiagonalWipe = 6,
	CircleIris = 7,
	IrisCloseOpen = 8 UMETA(DisplayName = "Iris Close / Open"),
	VerticalBlinds = 9,
	HorizontalShutter = 10,
	Scanlines = 11,
	DigitalGlitch = 12,
	PixelDisintegration = 13,
	MosaicTransition = 14,
	ZoomRush = 15,
	RotationSpin = 16,
	PortalRing = 17,
	CellDisintegration = 18,
	InkSpread = 19,
	SliceShift = 20,
	LightSweep = 21,
	FilmBurn = 22,
	SpatialDistortion = 23,
	LoadingCard = 24,
	NetSweep = 25,
	CageDoor = 26,
	CaptureBeam = 27,
	BoarFootprints = 28,
	HologramTransfer = 29,
	WireframeConversion = 30,
	DataCubes = 31,
	CRTPowerOff = 32 UMETA(DisplayName = "CRT Power Off"),
	LaboratoryAutoDoor = 33,
	StageCard = 34,
	MangaPanels = 35,
	SwordSlash = 36,
	FogSmoke = 37 UMETA(DisplayName = "Fog / Smoke"),
	Shockwave = 38,
	MatchCut = 39,
	WhipPan = 40,
	SpiralClose = 41,
	SpiralOpen = 42,
	FocusPull = 43,
	LumaDissolve = 44,
	PageTurn = 45,
	QuickCrossDissolve = 46,
	CrispWipe = 47,
	SoftWipe = 48,
	GlowWipe = 49,
	SubjectIris = 50,
};

/** Transition の再生の向き。Close は最初に画面が見え、最後に完全に覆われる。Open はその逆。 */
UENUM(BlueprintType)
enum class EACFTransitionPhase : uint8
{
	Close,
	Open,
};

UENUM(BlueprintType)
enum class EACFTransitionEasing : uint8
{
	Linear,
	EaseIn,
	EaseOut,
	EaseInOut,
	/** 設定の Curve（時間 0..1 → 値 0..1）。Curve が無ければ線形。 */
	Curve,
};

/** 別の Transition の再生中に要求されたときにどうするか（README「多重要求」の章）。 */
UENUM(BlueprintType)
enum class EACFTransitionConcurrency : uint8
{
	/** 再生中のものを Interrupted で終え、新しいものをすぐに始める。 */
	Interrupt,
	/** 再生中のもの（とその前のキュー）が終わるまで、新しいものを待たせる。 */
	Queue,
	/** 新しいものは始めない。そのハンドルはすぐに Failed を伝える。 */
	Reject,
};

/** ハンドルが終わったとき、Transition の Sound をどうするか（README「音」の章）。 */
UENUM(BlueprintType)
enum class EACFTransitionSoundStop : uint8
{
	/** Transition の終わり方に関係なく、音は最後まで鳴る（短い単発の音。既定で、従来どおり）。 */
	PlayToEnd,
	/** Transition が正常に終わらなかったとき（Cancelled、Interrupted、Failed。ClearScreen も）はフェードアウトする。 */
	StopIfAborted,
	/** Transition が終わったら、Finished でも必ずフェードアウトする（Transition に属するループや長い音）。 */
	StopWithTransition,
};

/** Transition のハンドル1つのイベント（起こりうる順）。 */
UENUM(BlueprintType)
enum class EACFTransitionEvent : uint8
{
	/** Transition の再生が始まった（キューにあったものは、キューを出たとき）。 */
	Started,
	/** Close が終わった。画面は完全に覆われ、覆ったフレームが表示された。ロードやカットをしてよい。 */
	Covered,
	/** レベル遷移で、マップのロードが始まった（PreLoadMap、または NotifyLoadStarted）。 */
	LoadStarted,
	/** レベル遷移で、新しい World の準備ができた（ロード済み・BeginPlay 済み・フレームの描画済み・ゲームの準備完了の合図あり）。 */
	LoadCompleted,
	/** Transition が最後まで終わった（Open なら画面が見える。Hold 付きの Close なら覆ったまま）。終了イベント。 */
	Finished,
	/** 拒否、ロードの失敗、遷移の失敗、時間切れ。Hold を指定していなければ画面を開く。終了イベント。 */
	Failed,
	/** Cancel() が呼ばれた。終了イベント。 */
	Cancelled,
	/** 別の Transition がこれを置き換えた（Interrupt の方針）。終了イベント。 */
	Interrupted,
};

/** Transition 1つの見た目（演出とそのパラメータ）。プリセット（UACFTransitionPreset）は段階ごとに1つずつ持つ。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionSettings
{
	GENERATED_BODY()

	/** フェード、ワイプなど画面を覆う演出の種類です。Look の値がどう効くかは選んだ演出によって異なります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	EACFTransitionEffect Effect = EACFTransitionEffect::BlackFade;

	/** このフェーズの再生時間（秒）です。0 は演出完了時の状態に即時切り替えます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition", meta = (ClampMin = "0", UIMin = "0", UIMax = "5"))
	float Duration = 0.6f;

	/** 進行具合の補間方法です。一定速度、加減速、カーブによる指定を選べます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	EACFTransitionEasing Easing = EACFTransitionEasing::EaseInOut;

	/** 独自のイージング（正規化した時間 0..1 → 進み具合 0..1）。無ければ一定の速さで進む。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition", meta = (EditCondition = "Easing == EACFTransitionEasing::Curve"))
	TObjectPtr<UCurveFloat> Curve = nullptr;

	/** 主な色（覆う部分）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor Color = FLinearColor::Black;

	/** アクセントの色（縁・光・ロープ・棒など。何に使うかは演出による）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor SecondaryColor = FLinearColor::White;

	/** ワイプ・スイープ・斬撃の向き（degree。0 = 左から右、90 = 上から下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (UIMin = "-180", UIMax = "180"))
	float DirectionDegrees = 0.f;

	/** 回転・順番を逆にする（渦巻きは巻きと回転の向き、ブラインドやスライスは順番）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	bool bReverse = false;

	/** Spiral Close / Open（41、42）で、黒い帯が Center から外へ巻いていく（オフなら画面の端から入って内へ巻く）。Open は同じ動きを逆再生する。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	bool bFromCenter = false;

	/** 演出の強さ（歪みの量、渦の締まり、グリッチの量、網の密度、足跡の大きさなど）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0", UIMin = "0.2", UIMax = "3"))
	float Intensity = 1.f;

	/** 縁のぼかし（0 = くっきり）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float Softness = 0.f;

	/** 演出の数（ブラインド、走査線、列あたりのピクセル、絞りの羽根、セル、スライス、棒、渦の巻き数）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0.25", UIMin = "1", UIMax = "120"))
	float Count = 1.f;

	/** 絞り・ポータル・光線・衝撃波・渦・マッチカットの中心。(0, 0) が左上、(1, 1) が右下。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FVector2D Center = FVector2D(0.5, 0.5);

	/** インク・煙・フィルム焼けなどの演出のノイズの模様を変える。同じシードなら同じ模様になる。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	float Seed = 0.f;

	/** 任意の画像。Net Sweep（網のタイル）、Cage Door（檻の棒のタイル）、Boar Footprints（足跡1つ。アルファが形）では手続き的な形を
	 *  置き換え、その他の演出では覆う部分に色を付ける。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	TObjectPtr<UTexture> OverlayTexture = nullptr;

	/** M_ACFTransition を置き換える任意の Material（UI ドメイン。同じパラメータを受け取る。README の Transition の章）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	TObjectPtr<UMaterialInterface> MaterialOverride = nullptr;

	/** Transition（Close）やその Open の開始時に鳴らす任意の 2D の音（レベルの切り替えをまたいで鳴る）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	TObjectPtr<USoundBase> Sound = nullptr;

	/** Sound をいつ止めるか: 最後まで鳴らす（既定）、または Transition が中断されたとき・終わったときにフェードアウトする。音は
	 *  Transition のハンドルに属する（レベル遷移の Close と Open の音は、遷移全体と一緒に終わる）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets", meta = (EditCondition = "Sound != nullptr"))
	EACFTransitionSoundStop SoundStop = EACFTransitionSoundStop::PlayToEnd;

	/** 止めた Sound のフェードアウト（秒、実時間。0 ならすぐ止める）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets", meta = (ClampMin = "0", EditCondition = "Sound != nullptr && SoundStop != EACFTransitionSoundStop::PlayToEnd"))
	float SoundFadeOutSeconds = 0.2f;

	/** 画面が覆われている間に表示する任意の文字（Loading Card、Stage Card、その他の演出）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	FText LoadingText;

	/** 演出が何かを描くとき（有効な ID のとき）に true。 */
	bool IsValid() const;
};

/** Transition の再生のしかた（見た目とは別）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionOptions
{
	GENERATED_BODY()

	/** 別の Transition の再生中に要求されたときにどうするか。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	EACFTransitionConcurrency Concurrency = EACFTransitionConcurrency::Interrupt;

	/** Close で、Finished の後も Open（または Hide）を再生するまで画面を覆ったままにする。Close の既定は true。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	bool bHoldWhenCovered = true;

	/** Transition の再生中、ローカルプレイヤーの移動・視点の入力を無視させ、オーバーレイがマウスのクリックを吸収する。
	 *  ハンドルがどう終わっても元に戻す。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	bool bLockInput = false;

	/** ゲームの Pause 中も再生する（実時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transition")
	bool bPlayWhenPaused = true;

	/** レベル遷移で、新しい World のロード後に NotifyWorldReady() を待つ（例: ステージの準備、ストリーミング）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	bool bWaitForReadySignal = false;

	/** レベル遷移で、ゲームがロードを持つ（レベルストリーミング・独自のロード・独自の OpenLevel）。ACF はレベルを開かず
	 *  （LevelName があっても）、マップのロードも追わない。ゲームは NotifyLoadStarted（任意）と、内容の準備ができたら
	 *  NotifyLoadCompleted を呼ぶ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	bool bManualLoad = false;

	/** レベル遷移で、ロードや準備完了の合図を覆ったまま待てる秒数。過ぎたら失敗として画面を開く（黒い画面のまま残さない）。
	 *  0 以下ならプロジェクトの設定を使う。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	float TimeoutSeconds = 0.f;
};

/** 要求された Transition 1つを識別する。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionHandle
{
	GENERATED_BODY()

	FACFTransitionHandle() = default;
	explicit FACFTransitionHandle(int32 InId) : Id(InId) {}

	bool IsValid() const { return Id != INDEX_NONE; }
	void Invalidate() { Id = INDEX_NONE; }
	int32 GetId() const { return Id; }

	bool operator==(const FACFTransitionHandle& Other) const { return Id == Other.Id; }
	bool operator!=(const FACFTransitionHandle& Other) const { return Id != Other.Id; }
	friend uint32 GetTypeHash(const FACFTransitionHandle& Handle) { return ::GetTypeHash(Handle.Id); }

	FString ToString() const { return IsValid() ? FString::Printf(TEXT("ACFTransition#%d"), Id) : TEXT("ACFTransition#None"); }

private:
	/** ハンドルの ID（INDEX_NONE なら無効）。 */
	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/** オーバーレイの状態（ハンドル1つの状態ではない）。 */
UENUM(BlueprintType)
enum class EACFTransitionScreenState : uint8
{
	/** 何も描いていない。 */
	Clear,
	/** Close か Open がアニメーションしている。 */
	Playing,
	/** 完全に覆われていて、アニメーションしていない（Close の後、レベルのロード中）。 */
	Covered,
};

UENUM(BlueprintType)
enum class EACFTransitionKind : uint8
{
	Close,
	Open,
	/** Close → （ロード）→ Open。 */
	Level,
	/** 同じ画面で Close、Hold、Open。 */
	Preview,
};

/** ハンドル1つの読み取り専用の状態（UACFTransitionSubsystem::GetTransitionInfo）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORKTRANSITIONS_API FACFTransitionInfo
{
	GENERATED_BODY()

	/** 状態を読んだハンドル。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	FACFTransitionHandle Handle;

	/** Close・Open・レベル遷移・プレビューのどれか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionKind Kind = EACFTransitionKind::Close;

	/** 今の段階で描いている演出。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionEffect Effect = EACFTransitionEffect::None;

	/** 今の段階（Close か Open か）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionPhase Phase = EACFTransitionPhase::Close;

	/** 今の段階の 0..1（イージング前）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	float Progress = 0.f;

	/** 0 = 画面が見える 〜 1 = 完全に覆われている（イージング後。画面に出ているもの）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	float Coverage = 0.f;

	/** 画面で再生中か。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	bool bActive = false;

	/** キューで待っているか。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	bool bQueued = false;

	/** ハンドルの最後のイベント（終了イベントはそのまま残る）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Transition")
	EACFTransitionEvent LastEvent = EACFTransitionEvent::Started;
};

namespace ACFTransition
{
	/** 設定のイージングを、線形の 0..1 の値に掛ける。 */
	ACTIONCAMERAFRAMEWORKTRANSITIONS_API float Ease(const FACFTransitionSettings& Settings, float Alpha);

	/** 終了イベント（Finished、Failed、Cancelled、Interrupted）なら true。 */
	inline bool IsTerminal(EACFTransitionEvent Event)
	{
		return Event == EACFTransitionEvent::Finished || Event == EACFTransitionEvent::Failed || Event == EACFTransitionEvent::Cancelled || Event == EACFTransitionEvent::Interrupted;
	}

	ACTIONCAMERAFRAMEWORKTRANSITIONS_API const TCHAR* LexEvent(EACFTransitionEvent Event);
}
