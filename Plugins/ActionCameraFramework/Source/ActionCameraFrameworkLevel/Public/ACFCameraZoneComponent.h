#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "ACFCameraTypes.h"
#include "ACFCameraZoneComponent.generated.h"

class UACFCameraPreset;
class UShapeComponent;

/** ゾーンのカメラが、カメラの回転をどう引き継ぐ（または返す）か（README のカメラゾーンの章）。 */
UENUM(BlueprintType)
enum class EACFCameraZoneRotationHandoff : uint8
{
	/**
	 * 画面の視点から続ける: 引き継ぐカメラに今の視点の回転を渡す（その Orbital Follow の回転。Control Rotation で動くカメラなら
	 * PlayerController の Control Rotation）。ゾーンのカメラが画面のカメラである（あった）ときだけ。その上にある Lock-On / Finisher は変えない。
	 */
	KeepView,
	/** 回転はカメラに任せる（その Initial Rotation、自分の軌道の状態、または Control Rotation）。 */
	UseCameraSetting,
};

/**
 * カメラゾーン（README のカメラゾーンの章）。空間は同じ Actor の Box か Sphere の Component で、Pawn が中にいるプレイヤーが
 * このゾーンを選ぶ（重なるゾーンの間は、ZonePriority と ACFCameraZoneResolver.h の決め手で決まる）。
 * ゾーンは BeginPlay から EndPlay（破棄・レベルストリーミング・プレイの終了）まで、World の UACFCameraZoneSubsystem に登録される。
 * 中か外かは、Overlap イベントではなく毎フレームの形の点判定で決める。形の Collision は全く使わない。
 * プレイヤーがこのゾーンを選んでいる間、ゾーンのサブシステムはそのプレイヤーのために Preset のカメラの要求を1つ持つ
 * （Priority: UACFCameraZoneSettings::ZoneRequestPriority）。
 */
UCLASS(ClassGroup = "Action Camera", meta = (BlueprintSpawnableComponent, DisplayName = "ACF Camera Zone"))
class ACTIONCAMERAFRAMEWORKLEVEL_API UACFCameraZoneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UACFCameraZoneComponent();

	/** 重なったゾーンの間では高いほうが勝つ。同じなら、プレイヤーがいるゾーンを保ち、次に小さいほう、次に一定の順。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone")
	int32 ZonePriority = 0;

	/**
	 * 空間のヒステリシス: 一度選ばれたら、Pawn が形の外側へこの距離（cm、ワールド単位）出るまで保つ。
	 * 入るときは形そのもので判定する。そのため、境界に沿って歩いても行ったり来たりしない。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (ClampMin = "0.0", Units = cm))
	float ExitMargin = 50.f;

	/**
	 * プレイヤーがこのゾーンに留まってから選ばれるまでの秒数（ゲーム時間。Pause 中は進まない）。ゾーン A からゾーン B へは
	 * max(A の Exit Delay, B の Enter Delay) 待つ。0 ならすぐ。テレポート、新しい Pawn、無効化・除去されたゾーン、
	 * Pawn の無いプレイヤーは待たない。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (ClampMin = "0.0", Units = s))
	float EnterDelay = 0.f;

	/** プレイヤーがこのゾーンの外（Exit Margin より外）にいてから離れるまでの秒数。Enter Delay を参照。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (ClampMin = "0.0", Units = s))
	float ExitDelay = 0.f;

	/** 形: Owner の Box か Sphere の Component。空なら Owner の最初の Box か Sphere の Component。 */
	UPROPERTY(EditAnywhere, Category = "Zone", meta = (UseComponentPicker, AllowedClasses = "/Script/Engine.BoxComponent,/Script/Engine.SphereComponent"))
	FComponentReference Shape;

	/** ゾーンのカメラ。空なら、ゾーンは選ばれるが何も要求しない（警告を1回ログに出す）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UACFCameraPreset> Preset;

	/** 要求の Look-At の対象（レベルの Actor）。空・破棄済みなら Look-At の対象なし。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<AActor> LookAtTarget;

	/** Blend In を上書きするか。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (InlineEditConditionToggle))
	bool bOverrideBlendIn = false;

	/** このゾーンのカメラへのブレンド（探索用のカメラや別のゾーンから）。既定はプリセットの Default Blend In。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (EditCondition = "bOverrideBlendIn"))
	FACFCameraBlendSettings BlendIn;

	/** Blend Out を上書きするか。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (InlineEditConditionToggle))
	bool bOverrideBlendOut = false;

	/**
	 * このカメラが画面に出ているときに、プレイヤーがゾーンを出てどのゾーンにも入らないときのブレンド。下のカメラ（探索用の要求）
	 * か UE のカメラへ戻る。既定はプリセットの Default Blend Out。別のゾーンへ移るときは、そのゾーンの Blend In を使う。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (EditCondition = "bOverrideBlendOut"))
	FACFCameraBlendSettings BlendOut;

	/**
	 * 引き継ぐときの、このゾーンのカメラの回転。既定は Use Camera Setting で、Keep View は必要なときに選ぶ。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	EACFCameraZoneRotationHandoff EnterRotation = EACFCameraZoneRotationHandoff::UseCameraSetting;

	/**
	 * プレイヤーがこのゾーンを出てどのゾーンにも入らないときの、引き継ぐカメラの回転。既定は Use Camera Setting で、
	 * Keep View は必要なときに選ぶ。Control Rotation で動くカメラではプレイヤーの Control Rotation を変えるため
	 * （多くのゲームでは移動の向きもそれに合わせて変わる）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	EACFCameraZoneRotationHandoff ExitRotation = EACFCameraZoneRotationHandoff::UseCameraSetting;

	/** 上書きしていればその Blend Out、していなければプリセットの Default Blend Out（プリセットが無ければ既定のブレンド）。 */
	FACFCameraBlendSettings GetExitBlend() const;

	/** Preset。無ければ null を返して警告する（ゾーンごとに1回だけログに出す）。 */
	UACFCameraPreset* GetPresetOrWarn() const;

	/** 無効なゾーンは選ばれない（中にいるプレイヤーはすぐに離れる）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Zone")
	void SetZoneEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Zone")
	bool IsZoneEnabled() const { return bZoneEnabled; }

	/** 使っている形（Box か Sphere）。Owner に無ければ null。 */
	UShapeComponent* GetShapeComponent() const;

	/** ワールドの点が、形を Margin cm 広げた中にあるか（有効な形が無ければ false）。 */
	bool ContainsPoint(const FVector& WorldPoint, double Margin = 0.0) const;

	/** 形のワールドでの体積（cm^3）。有効な形が無ければ 0。 */
	double GetZoneVolume() const;

	/** Resolver の最後の決め手。BeginPlay で決まるパス名（一意で、同じマップならどの実行でも同じ）。 */
	const FString& GetStableKey() const { return StableKey; }

#if WITH_EDITOR
	/** Data Validation と Map Check（ACFCameraZoneValidation.h）。 */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
	virtual void CheckForErrors() override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 初期の有効・無効（実行中は Set Zone Enabled で変える）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (DisplayName = "Zone Enabled"))
	bool bZoneEnabled = true;

private:
	/** Shape を解決する（キャッシュする。Component が消えていたら探し直す）。 */
	UShapeComponent* ResolveShape() const;

	/** 解決した形のキャッシュ。寿命は延ばさない。 */
	mutable TWeakObjectPtr<UShapeComponent> CachedShape;
	/** Resolver の最後の決め手にするパス名（BeginPlay で決める）。 */
	FString StableKey;
	/** ゾーンのサブシステムに登録しているか。 */
	bool bRegistered = false;
	/** Preset が無いという警告を出したか（ゾーンごとに1回だけ出すため）。 */
	mutable bool bWarnedMissingPreset = false;
};
