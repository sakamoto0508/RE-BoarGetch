#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"

/**
 * カメラの出力と内部の状態の健全性（NaN / Inf / 無効な FOV / 無効な経過時間など）。
 *
 * 無効な値を止める場所（全てのノードではなく、それぞれ1か所）:
 *   - 対象の Transform: FACFCameraTarget::Resolve は、有限でない・正規化できない Transform を「このフレームは解決できない」として扱う
 *     （Hold Last Known は最後の有効なものを保つ）ので、どのノードもそれを Damping・先読みの状態に保存しない。
 *   - 評価の状況（Director::Evaluate）: 経過時間、UE のカメラ（上流）の姿勢、Control Rotation。
 *   - 実行時の命令（カメラの入力、軌道の回転、Blend From Pose、ブレンド・抑制の時間）: 拒否する。
 *   - ノードの出力（RigInstance::RunNodes）: 有効な姿勢を無効にしたノードは、無効な成分を拒否し（ノードより前の姿勢を保つ）、
 *     その補間の状態をリセットする（位置・回転だけ）。
 *   - エフェクト、要求のブレンド、最終の結果（Director）: エフェクトは元に戻し、最終の姿勢は同じ World / PlayerController の最後の
 *     正常な姿勢、無ければ UE のカメラに戻し、それも無ければ ACF は何も書かない（Weight 0）。
 * 見つけたものは全て数えて報告する（問題ごとに 1、10、100 … 回目に LogActionCamera の警告）。
 */
namespace ACFCameraValidation
{
	/** UE 5.8 は Max(0.001, FOV) から投影を作る（CameraStackTypes.cpp）。180 度以上には有効な投影が無い。 */
	constexpr float MinFieldOfView = 0.001f;
	constexpr float MaxFieldOfView = 180.f; // この値を含まない

	inline bool IsFinite(const FVector& V) { return FMath::IsFinite(V.X) && FMath::IsFinite(V.Y) && FMath::IsFinite(V.Z); }
	inline bool IsFinite(const FVector2D& V) { return FMath::IsFinite(V.X) && FMath::IsFinite(V.Y); }
	inline bool IsFinite(const FRotator& R) { return FMath::IsFinite(R.Pitch) && FMath::IsFinite(R.Yaw) && FMath::IsFinite(R.Roll); }
	inline bool IsValidFov(float Fov) { return FMath::IsFinite(Fov) && Fov > 0.f && Fov < MaxFieldOfView; }
	inline bool IsValidQuat(const FQuat& Q)
	{
		return FMath::IsFinite(Q.X) && FMath::IsFinite(Q.Y) && FMath::IsFinite(Q.Z) && FMath::IsFinite(Q.W) && Q.SizeSquared() > UE_SMALL_NUMBER;
	}
	inline bool IsValidTransform(const FTransform& T)
	{
		return IsFinite(T.GetLocation()) && IsValidQuat(T.GetRotation()) && IsFinite(T.GetScale3D());
	}
	inline bool IsValidPose(const FACFCameraPose& Pose)
	{
		return IsFinite(Pose.Location) && IsFinite(Pose.Rotation) && IsValidFov(Pose.FieldOfView);
	}
}

/** 何が無効だったか（それぞれに数が1つ）。 */
enum class EACFCameraHealthIssue : uint8
{
	InvalidTarget,
	InvalidDeltaTime,
	InvalidUpstream,
	InvalidControlRotation,
	RejectedInput,
	InvalidNodeOutput,
	InvalidEffectOutput,
	InvalidBlend,
	InvalidFinalPose,
	InvalidOutputUpstream,
	Num
};

ACTIONCAMERAFRAMEWORK_API const TCHAR* LexToString(EACFCameraHealthIssue Issue);

/**
 * Director 1つ（= ローカルプレイヤー1人）の健全性の数。有効な入力では、報告のためにメモリを確保しない（問題を報告したときだけ）。
 * Director が評価している間はそれが「有効な」報告先になるので、Director にアクセスできないコード（FACFCameraTarget::Resolve、
 * RigInstance）もそこへ報告できる。ゲームスレッドのみ。
 */
class ACTIONCAMERAFRAMEWORK_API FACFCameraHealth
{
public:
	void Report(EACFCameraHealthIssue Issue, FName Node, const TCHAR* Parameter, const TCHAR* Fallback);
	static void ReportActive(EACFCameraHealthIssue Issue, FName Node, const TCHAR* Parameter, const TCHAR* Fallback);

	void Reset();
	FACFCameraHealthDiagnostics GetDiagnostics() const;
	int32 GetCount(EACFCameraHealthIssue Issue) const { return Counts[static_cast<int32>(Issue)]; }

	/** ログのための持ち主の説明（ローカルプレイヤー・Director の名前）。 */
	FString OwnerName;
	/** Rig を評価している要求（Director が設定する）。 */
	FACFCameraRequestHandle CurrentRequest;
	/** 評価している Engine のフレーム（Director が設定する）。 */
	uint64 CurrentFrame = 0;

	/** スコープの間 Health を有効な報告先にする（入れ子のスコープは前のものを戻す）。 */
	struct FActiveScope
	{
		explicit FActiveScope(FACFCameraHealth* Health);
		~FActiveScope();
		/** スコープに入る前の報告先（抜けるときに戻す）。 */
		FACFCameraHealth* Previous;
	};

private:
	int32 Counts[static_cast<int32>(EACFCameraHealthIssue::Num)] = {};
	/** 見つけた問題の合計。 */
	int32 Total = 0;
	/** 最後の問題の説明。 */
	FString LastIssue;
	/** 最後の問題が起きた Engine のフレーム。 */
	uint64 LastIssueFrame = 0;
};
