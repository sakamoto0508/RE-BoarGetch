#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"
#include "ACFCameraNode.h"
#include "ACFCameraTuning.generated.h"

class UACFCameraNode;
class UACFCameraPreset;

/**
 * 実行時のカメラの調整（README の調整の章）: ゲームの実行中に、要求が使っているカメラのパラメータをいくつか変え、その結果をすぐに
 * 見て、戻したりやめたりできる。共有のプリセットの Asset には書き込まない: 調整は、要求にプリセットの一時的な自分専用のコピー
 * （ノードも含む）を持たせる。要求の Rig は、コピーへ切り替えるときも戻すときも、実行時の状態を保つ。Development ビルドのみ:
 * Shipping（または ACF_WITH_RUNTIME_TUNING=0）では、どの呼び出しも NotAvailable を返す。
 * 調整した値の Asset への保存は、Editor のモジュール（調整パネル）が行う。
 */
#ifndef ACF_WITH_RUNTIME_TUNING
#define ACF_WITH_RUNTIME_TUNING (!UE_BUILD_SHIPPING)
#endif

/** 調整できるパラメータ。それぞれ特定のノードのクラスにある（一覧は README の調整の章）。 */
UENUM(BlueprintType)
enum class EACFCameraTuningParameter : uint8
{
	/** 軸ごとの Damping の時間（秒、X / Y / Z、0 以上）: Follow の Damping、Orbital Follow / Lock-On の Pivot Damping。 */
	FollowDamping,
	/** 視野角（degree、X だけ、0 より大きく 180 より小さい）: Fixed Pose / Shot Anchor の Field Of View（その Override がオンであること）。 */
	FieldOfView,
	/** カメラのオフセット（cm、X / Y / Z）: Follow の Offset、Orbital Follow / Lock-On の Shoulder Offset、Shot Anchor の Camera Offset。 */
	CameraOffset,
	/** Collision の確認の半径（cm、X だけ、0 以上）: Collision の Probe Radius。 */
	CollisionRadius,
	// Orbital Follow の Recenter / Movement Assistance（README のカメラ補助の章）。スカラー（X だけ）。Recenter Delay / Time は、
	// Recenter When Idle か Enable Movement Assistance の Orbital Follow が持ち、他は補助がオンのときだけ持つ。
	/** Recenter Delay (s, >= 0). */
	RecenterDelay,
	/** Recenter Time (s, >= 0.01). */
	RecenterTime,
	/** Start Speed Threshold（cm/s、0 以上）。 */
	AssistStartSpeed,
	/** Stop Speed Threshold（cm/s、0 以上）。 */
	AssistStopSpeed,
	/** Required Movement Duration (s, >= 0). */
	AssistMovementDuration,
	/** 後ろ向きを除く角度 Backward Exclusion Angle（degree、0〜180）。 */
	AssistBackwardExclusion,
	/** 回さない角度の範囲 Angular Dead Zone（degree、0〜180）。 */
	AssistDeadZone,
	/** Max Assistance Yaw Speed（deg/s、0.01 以上）。 */
	AssistMaxYawSpeed,
	/** Input Activity Threshold（deg/s、0 以上）。 */
	AssistInputThreshold,
};

/** 調整の呼び出しが何かをした（しなかった）理由。 */
UENUM(BlueprintType)
enum class EACFCameraTuningResult : uint8
{
	Ok,
	/** Shipping ビルド（または ACF_WITH_RUNTIME_TUNING = 0）。 */
	NotAvailable,
	/** PlayerController・ACF のサブシステムが無い。 */
	NoPlayer,
	/** ハンドルがこのプレイヤーの生きている要求ではない（無効なハンドルは「有効な要求」を意味するが、それが無い）。 */
	NoRequest,
	/** 要求が調整中ではない（Set / Reset / Stop には先に Start Tuning が必要）。 */
	NotTuning,
	/** 要求のプリセットに、このパラメータを持つノードが無い（または Node Index がそのノードではない）。 */
	NoNode,
	/** NaN / Inf、またはパラメータの範囲の外。何も変えていない。 */
	InvalidValue,
	InvalidParameter,
};

/** パラメータの値。スカラーのパラメータ（Field Of View、Collision の半径）は X を使い、Y / Z は 0。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTuningValue
{
	GENERATED_BODY()

	/** 今の値（調整中ならコピーの値）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FVector Value = FVector::ZeroVector;

	/** 共有のプリセットの Asset にある同じパラメータ（Reset が戻す値）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FVector OriginalValue = FVector::ZeroVector;

	/** スカラーのパラメータか（X だけを使う）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	bool bScalar = false;

	/** パラメータを持つノード: プリセットの Nodes の中での位置。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	int32 NodeIndex = INDEX_NONE;

	/** パラメータを持つノードのクラス。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName NodeClass;

	/** パラメータに対応するノードのプロパティ名。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName Property;
};

/** 要求1つの調整の状態。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTuningStatus
{
	GENERATED_BODY()

	/** 要求が調整用のコピーで動いている間は true。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	bool bTuning = false;

	/** 状態を読んだ要求。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FACFCameraRequestHandle Handle;

	/** 共有のプリセットの Asset（変更しない）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName OriginalPreset;

	/** Asset と違う、調整できる値の数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	int32 NumChangedValues = 0;

	/** このプレイヤーで調整中の要求の数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	int32 NumTunedRequests = 0;
};

/** ツール用の、プレイヤーの生きているカメラの要求1つ（調整パネルがこれを一覧に出す）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraRequestInfo
{
	GENERATED_BODY()

	/** 要求のハンドル。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FACFCameraRequestHandle Handle;

	/** 要求のプリセットの Asset（調整用のコピーで動いている間も、共有の Asset）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName Preset;

	/** その Asset のパス（PIE の後で Editor が調整した値を適用する先）。参照ではないので、何も生かし続けない。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FSoftObjectPath PresetPath;

	/** 要求の追従の対象の名前（無い・消えたなら空。Debugger 用）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FString FollowTarget;

	/** 要求の注視（Lock-On）の対象の名前（無い・消えたなら空）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FString LookAtTarget;

	/** 要求のデバッグ名。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName DebugName;

	/** 要求の優先度。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	int32 Priority = 0;

	/** 画面を握っている要求か（出力が抑制・バイパスされていなければ画面に出ている）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	bool bActive = false;

	/** 調整中か。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	bool bTuning = false;
};

/**
 * ツール用の、要求のプリセットのノード1つ。NodeIndex はプリセットの Nodes の中での位置で、全ての調整の呼び出しが使うノードの
 * 識別情報（調整用のコピーは同じ並びを保つので、位置は Asset とコピーで同じ）。
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTuningNodeInfo
{
	GENERATED_BODY()

	/** プリセットの Nodes の中での位置。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	int32 NodeIndex = INDEX_NONE;

	/** ノードのクラス。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	FName NodeClass;

	/** ノードの段。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	EACFCameraNodeStage Stage = EACFCameraNodeStage::Body;

	/** ノードが有効か。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	bool bEnabled = true;

	/** このノードが今持っているパラメータ（例: Fixed Pose が Field Of View を持つのは、その Override がオンの間だけ）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Tuning")
	TArray<EACFCameraTuningParameter> Parameters;
};

/** 調整中の要求1つ（そのローカルプレイヤーの Director が持つ）。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraTuningSession
{
	GENERATED_BODY()

	/** 調整中の要求のハンドル。 */
	FACFCameraRequestHandle Handle;

	/** 要求が使っていた共有の Asset。Stop / Reset でそこへ戻れるよう、生かし続ける。 */
	UPROPERTY()
	TObjectPtr<const UACFCameraPreset> Original = nullptr;

	/** 一時的な深いコピー（そのノードは自分のサブオブジェクト）。Outer は Director。 */
	UPROPERTY()
	TObjectPtr<UACFCameraPreset> Copy = nullptr;

	/** 調整を始めた World。World が変わるとセッションは終わる（マップの移動・PIE の終了をまたいで残るものは無い）。 */
	TWeakObjectPtr<const UWorld> World;
};

/** パラメータの表（C++ の補助関数。テストも使う）。 */
namespace ACFCameraTuning
{
	ACTIONCAMERAFRAMEWORK_API const TCHAR* LexToString(EACFCameraTuningResult Result);

	/** Node が Parameter を持てば true。 */
	ACTIONCAMERAFRAMEWORK_API bool HasParameter(const UACFCameraNode& Node, EACFCameraTuningParameter Parameter);

	/** Parameter を持つノードの位置: NodeIndex が持てばそれ、そうでなければ（NodeIndex = INDEX_NONE）そのような最初の有効なノード。 */
	ACTIONCAMERAFRAMEWORK_API int32 FindNode(const UACFCameraPreset& Preset, EACFCameraTuningParameter Parameter, int32 NodeIndex);

	/** Node のパラメータを読み書きする（ノードが持たなければ false）。書き込みは先に値を検証する。 */
	ACTIONCAMERAFRAMEWORK_API bool Read(const UACFCameraNode& Node, EACFCameraTuningParameter Parameter, FACFCameraTuningValue& Out);
	ACTIONCAMERAFRAMEWORK_API EACFCameraTuningResult Write(UACFCameraNode& Node, EACFCameraTuningParameter Parameter, const FVector& Value);

	/** NaN / Inf と、パラメータの範囲（Damping と半径は 0 以上、FOV は (0, 180)）。 */
	ACTIONCAMERAFRAMEWORK_API bool IsValidValue(EACFCameraTuningParameter Parameter, const FVector& Value);

	/** Copy の調整できる値のうち、Original と違うものの数（同じノードの並び）。 */
	ACTIONCAMERAFRAMEWORK_API int32 CountChanged(const UACFCameraPreset& Original, const UACFCameraPreset& Copy);

	/** パラメータの有効な範囲（成分ごと）。上限が無ければ Max は +無限大。FOV は両端を含まない (0, 180)。 */
	ACTIONCAMERAFRAMEWORK_API void GetValueRange(EACFCameraTuningParameter Parameter, double& OutMin, double& OutMax);
	ACTIONCAMERAFRAMEWORK_API bool IsScalar(EACFCameraTuningParameter Parameter);

	/** 調整できる全てのパラメータ（表示の順）。 */
	ACTIONCAMERAFRAMEWORK_API TConstArrayView<EACFCameraTuningParameter> GetAllParameters();

	/**
	 * プリセットに無いときに、ツールが理由とともに「ここでは調整できない」として一覧に出すパラメータ（Follow Damping、Field Of View、
	 * Camera Offset、Collision Radius）。Recenter・補助のものは、それを持つノードにだけ出す。
	 */
	ACTIONCAMERAFRAMEWORK_API bool IsAlwaysListed(EACFCameraTuningParameter Parameter);
	ACTIONCAMERAFRAMEWORK_API FString GetParameterName(EACFCameraTuningParameter Parameter);

	/** Preset のノードと、その調整できるパラメータ（Nodes の順。空の要素は飛ばす）。 */
	ACTIONCAMERAFRAMEWORK_API void GetNodes(const UACFCameraPreset& Preset, TArray<FACFCameraTuningNodeInfo>& Out);

	/** Preset が調整できる Parameter を持たない理由（持っていれば空）: どのノード・切り替えが足りないか。 */
	ACTIONCAMERAFRAMEWORK_API FString GetUnavailableReason(const UACFCameraPreset& Preset, EACFCameraTuningParameter Parameter);
}
