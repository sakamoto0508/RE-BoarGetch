#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PlayerJumpDustComponent.generated.h"

class ANetGadget;
class UNiagaraSystem;

/** 1回分のジャンプ・着地土煙の量・広がり・色です。値はそのままNS_PlayerJumpDustのUser Parameterへ渡します。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FPlayerJumpDustSettings
{
	GENERATED_BODY()

	FPlayerJumpDustSettings() = default;
	FPlayerJumpDustSettings(int32 InSpawnCount, float InSizeScale, float InLifetime, float InOutwardSpeed, float InVerticalSpeed, float InSpawnRadius)
		: SpawnCount(InSpawnCount), SizeScale(InSizeScale), Lifetime(InLifetime), OutwardSpeed(InOutwardSpeed), VerticalSpeed(InVerticalSpeed), SpawnRadius(InSpawnRadius)
	{
	}

	/** 1回で出す煙の塊の数（User.SpawnCount）。0なら出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0"))
	int32 SpawnCount = 5;

	/** 最大の塊の大きさ（User.SizeScale、1 = SM_BoarDustPuffの原寸で半径約10cm）。最小はこの60%です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0.0"))
	float SizeScale = 0.55f;

	/** 最も長い寿命（User.Lifetime、秒）。最短はこの70%です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0.05", Units = "s"))
	float Lifetime = 0.30f;

	/** 接地面に沿って外側へ広がる初速（User.OutwardSpeed、cm/s）。NiagaraのDrag（既定6）で止まるため、広がる距離は最大でもこの値の約1/6（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0.0", Units = "cm/s"))
	float OutwardSpeed = 120.0f;

	/** 接地面の法線方向の初速（User.VerticalSpeed、cm/s）。正で上へ舞い、負で下へ吹き出します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (Units = "cm/s"))
	float VerticalSpeed = 40.0f;

	/** 発生時の足元からの半径（User.SpawnRadius、cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0.0", Units = "cm"))
	float SpawnRadius = 6.0f;

	/** 初速のばらつき（User.Spread、0 = 全粒同じ速さ、1 = 0〜最大でばらつく）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Spread = 0.35f;

	/** 煙の色（User.DustColor）。Materialが不透明のためAlphaは使わず、縮小で消えます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust")
	FLinearColor DustColor = FLinearColor(0.96f, 0.93f, 0.84f, 1.0f);

	/** 発生位置のずれ（ワールド座標、cm）。Z+で上へずらします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust", meta = (Units = "cm"))
	FVector LocationOffset = FVector::ZeroVector;

	/** 2つの設定をAlpha（0〜1）で補間します。数は四捨五入、色・位置ずれも線形補間します。 */
	static FPlayerJumpDustSettings Lerp(const FPlayerJumpDustSettings& A, const FPlayerJumpDustSettings& B, float Alpha);
};

/** ジャンプ・着地土煙の種類です。 */
UENUM(BlueprintType)
enum class EPlayerJumpDustKind : uint8
{
	/** 地上から跳んだ瞬間の足元の土煙。 */
	GroundJump,
	/** 空中ジャンプ（二段ジャンプ）の足元から下へ出る軽い煙。 */
	AirJump,
	/** 空中から接地した瞬間の放射状の土煙。 */
	Landing,
	/** 空中アミの急降下から叩き付けて接地した瞬間の土煙（足元・網の先・棒の下の地面）。 */
	AirNetSlam,
};

// ジャンプ成立・着地成立をPlayerCharacterから受け取り、足元に白い土煙を1回だけ出す演出専用Componentです（空中アミの叩き付けは網・棒の下にも出します）。
// - 発生の可否（入力の拒否・回数上限・スタン等）はGameplay側で確定済みの通知だけを受けるため、このComponentは判定しません。
// - Niagaraは位置を固定してSpawnし、Playerに追従させません。Pool（AutoRelease）に返るため参照は保持しません。
// - Tick・Timer・Delegate購読を持たないため、Destroy・Level遷移時の解除処理は不要です。
/** ジャンプ・二段ジャンプ・着地の足元の土煙を再生する。 */
UCLASS(ClassGroup=(Presentation), meta=(BlueprintSpawnableComponent))
class REBOARGETCH_API UPlayerJumpDustComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerJumpDustComponent();

	/**
	 * ジャンプが成立した直後（ACharacter::OnJumped）に呼びます。
	 * 地上ジャンプは真下の地面、空中ジャンプはCapsule下端から出します。演出無効・ステージ停止中は何もしません。
	 */
	void HandleJumped(bool bAirJump);

	/**
	 * 空中から接地した瞬間（ACharacter::Landed）に呼びます。
	 * FallSpeed（接地直前の下向き速度、cm/s）がMinLandingFallSpeed未満なら出しません（小さな段差・初期配置の接地）。
	 */
	void HandleLanded(const FHitResult& Hit, float FallSpeed);

	/**
	 * 空中アミの急降下から接地した瞬間（ACharacter::Landed）に、HandleLandedの代わりに呼びます。落下速度に関係なく出します。
	 * 足元にAirNetSlamFeet、網の先の真下の地面にAirNetSlamNet、棒に沿った真下の地面にAirNetSlamPoleを出します。
	 * Netがnull（網を持っていない）なら足元だけです。真下AirNetSlamGroundSearchDistance以内に地面が無い位置（崖の外へ突き出た網など）には出しません。
	 */
	void HandleAirNetSlamLanded(const FHitResult& Hit, const ANetGadget* Net);

	/**
	 * 網の土煙を出す位置（地面を探す前、ワールド座標）を返します。先頭が網の先、続いて棒の上を網の先から根元へ等間隔にPolePuffCount点です。
	 * 根元（手元）は足元の土煙と重なるため含めません。
	 */
	static TArray<FVector> MakeNetSlamDustPoints(const FVector& NetHandle, const FVector& NetHead, int32 PolePuffCount);

	/** 落下速度から着地の土煙設定を決めます。MinLandingFallSpeed未満なら空を返します。 */
	TOptional<FPlayerJumpDustSettings> ResolveLandingSettings(float FallSpeed) const;

	/** 種類ごとに土煙の再生を要求した回数です（テスト・デバッグ用）。描画できない環境でSpawnされなかった分も含みます。 */
	int32 GetDustSpawnCount(EPlayerJumpDustKind Kind) const;

	/** 演出を有効にするかです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jump Dust")
	bool bEnabled = true;

	/** 出す土煙（既定はNS_PlayerJumpDust）。未設定なら出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust")
	TObjectPtr<UNiagaraSystem> DustSystem;

	/** 地上ジャンプの土煙です（足元から斜め外側へ小さく）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Ground Jump")
	FPlayerJumpDustSettings GroundJump;

	/** 地上ジャンプで足元の地面を探す距離（Capsule下端から下へ、cm）。見つからなければCapsule下端から出します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Ground Jump", meta = (ClampMin = "1.0", Units = "cm"))
	float MaxGroundDistance = 40.0f;

	/** 二段ジャンプの煙です（下方向・斜め外側へ、地上より薄く小さく）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Jump")
	FPlayerJumpDustSettings AirJump;

	/** この落下速度（cm/s）未満の着地では出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Landing", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinLandingFallSpeed = 350.0f;

	/** この落下速度（cm/s）以上でLandingFullの強さになります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Landing", meta = (ClampMin = "1.0", Units = "cm/s"))
	float FullLandingFallSpeed = 1300.0f;

	/** MinLandingFallSpeedのときの着地の土煙です（低い段差からの落下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Landing")
	FPlayerJumpDustSettings LandingMin;

	/** FullLandingFallSpeed以上のときの着地の土煙です（高所からの落下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Landing")
	FPlayerJumpDustSettings LandingFull;

	/** 空中アミの叩き付けで足元に出す土煙です（通常の着地より大きく広く）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Net Slam")
	FPlayerJumpDustSettings AirNetSlamFeet;

	/** 空中アミの叩き付けで網の先の真下に出す土煙です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Net Slam")
	FPlayerJumpDustSettings AirNetSlamNet;

	/** 空中アミの叩き付けで棒に沿って出す土煙（1か所分）です。足元と網の先をつなぐ程度に小さめにします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Net Slam")
	FPlayerJumpDustSettings AirNetSlamPole;

	/** 棒に沿って土煙を出す数です（網の先と根元の間を等分）。0なら棒からは出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Net Slam", meta = (ClampMin = "0", ClampMax = "8"))
	int32 AirNetSlamPolePuffCount = 2;

	/** 網・棒の位置から真下へ地面を探す距離（cm）。これより下にしか地面が無い位置には出しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jump Dust|Air Net Slam", meta = (ClampMin = "1.0", Units = "cm"))
	float AirNetSlamGroundSearchDistance = 150.0f;

private:
	/** 演出の有効化・Asset・ゲームWorld・ステージ進行中かを確認します。 */
	bool CanSpawnDust() const;

	/** Pointの真下AirNetSlamGroundSearchDistance以内の地面を探します。Owner（Player）と手に持った網は無視します。 */
	bool FindGroundBelow(const FVector& Point, FHitResult& OutHit) const;

	/** 接地面（法線SurfaceNormal、ワールド）上のLocationへ土煙を1回出します。 */
	void SpawnDust(EPlayerJumpDustKind Kind, const FPlayerJumpDustSettings& Settings, const FVector& Location, const FVector& SurfaceNormal);

	/** 地上ジャンプの土煙の再生を要求した累計回数。 */
	int32 GroundJumpDustCount = 0;
	/** 二段ジャンプの煙の再生を要求した累計回数。 */
	int32 AirJumpDustCount = 0;
	/** 着地の土煙の再生を要求した累計回数。 */
	int32 LandingDustCount = 0;
	/** 叩き付けの土煙の再生を要求した累計回数（足元・網・棒の1か所ごとに1回）。 */
	int32 AirNetSlamDustCount = 0;
};
