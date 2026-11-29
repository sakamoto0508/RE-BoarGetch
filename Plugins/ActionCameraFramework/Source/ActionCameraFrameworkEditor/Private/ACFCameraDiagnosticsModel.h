#pragma once

#include "CoreMinimal.h"
#include "ACFCameraDirector.h"
#include "ACFCameraProfiler.h"
#include "ACFCameraTypes.h"

class APlayerController;
class FACFCameraTuningPanelModel;
class UCanvas;

/**
 * 調整パネルの Profiler / Debugger / Composition のビューが表示するもの（README の診断の章）。Slate は使わない。
 *
 * 調整パネルの対象（同じ PIE の World・ローカルプレイヤー・要求。調整と診断が必ず同じカメラを見るため）を、読み取り専用の API で
 * 観察する: そのプレイヤーの Director の Profiler のリングバッファ、Director の最後の評価結果・Rig のデバッグ情報・Solver の報告・
 * 健全性・エフェクト・トランジション、サブシステムの出力の診断、プレイヤーの実際の投影（ULocalPlayer::GetProjectionData。
 * レンダラが使う行列）。
 *
 * 変えるのは、その Director の Profiler に記録させるか（UACFCameraDirector::SetProfilerForced）だけで、対象が変わったとき・
 * PIE が終わったとき・パネルを閉じたときに元へ戻す。統計は UI の頻度で、表示しているビューの分だけ計算する。カメラの評価には何も足さない。
 */
class FACFCameraDiagnosticsModel
{
public:
	explicit FACFCameraDiagnosticsModel(FACFCameraTuningPanelModel& InTarget);
	~FACFCameraDiagnosticsModel();
	FACFCameraDiagnosticsModel(const FACFCameraDiagnosticsModel&) = delete;
	FACFCameraDiagnosticsModel& operator=(const FACFCameraDiagnosticsModel&) = delete;

	// --- Profiler --------------------------------------------------------------------------------------------------
	/** ノードのクラスごとの計測結果の1行。 */
	struct FNodeRow
	{
		/** ノードのクラス。 */
		FName NodeClass;
		/** フレームあたりの時間の統計（µs）。 */
		FACFCameraProfileStats Us;
		/** フレームあたりの ACF の平均時間に占める割合。 */
		double Share = 0.0;
	};

	/** Profiler のビューが表示する、計測期間の統計。 */
	struct FProfileView
	{
		/** 統計が有効か（対象の Director があるか）。 */
		bool bValid = false;
		/** 今記録しているか（このパネルによるか、ACF.Profile によるか、その両方）。 */
		bool bRecording = false;
		/** このパネルが記録を強制しているか。 */
		bool bForcedByPanel = false;
		/** 対象の説明。 */
		FString Target;
		/** 統計の期間: リングバッファの容量と、そこにあるフレーム（古い順）、そのゲーム時間。 */
		int32 Capacity = 0;
		/** 期間の最初のフレーム番号。 */
		uint64 FirstFrame = 0;
		/** 期間の最後のフレーム番号。 */
		uint64 LastFrame = 0;
		/** 期間のゲーム時間（秒）。 */
		double Seconds = 0.0;
		/** 期間の区間ごとの統計。 */
		FACFCameraProfileSummary Summary;
		/** ノードのクラス（平均時間の大きい順）。 */
		TArray<FNodeRow> Nodes;
		/** メモリ確保は、確保の数を数えている間（ACF.Profile.Allocations 1）だけ計る。 */
		bool bAllocationsCounted = false;
		/** 期間で一番重い区間・ノード。 */
		FString Hotspot;
		/** 期間の中で調整値が変わり、統計に変更前と変更後が混ざっているか（測り直すには Reset Statistics）。 */
		bool bMixesTuningChange = false;
		/** 調整値が変わったフレーム番号。 */
		uint64 TuningChangeFrame = 0;
	};

	bool StartProfiling();
	void StopProfiling();
	void ResetStatistics();
	bool IsProfiling() const;
	/** 表示する統計を止める（記録は続ける）。 */
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	bool IsPaused() const { return bPaused; }
	/** リングバッファから統計を計算し直して返す（止めていなければ）。UI の頻度でだけ呼ぶ。 */
	const FProfileView& UpdateProfile();
	const FProfileView& GetProfile() const { return Profile; }
	/** 調整パネルが値の変更時に呼ぶ。変更の前後が混ざった期間に印を付けるため。 */
	void NotifyTuningChanged();

	// --- Debugger --------------------------------------------------------------------------------------------------
	/** Debugger のビューの1行。 */
	struct FRow
	{
		/** 行が属する区分。 */
		FString Section;
		/** 項目名。 */
		FString Label;
		/** 値。 */
		FString Value;
	};

	/** Debugger のビューが表示するもの。 */
	struct FDebugView
	{
		/** 情報が有効か（対象の Director があるか）。 */
		bool bValid = false;
		/** 表示する行。 */
		TArray<FRow> Rows;
		/** 行が表示するものの型付きのコピー（テスト・比較用）。 */
		FACFCameraEvaluationResult Result;
		/** カメラのトランジションの状態。 */
		FACFCameraTransitionInfo Transition;
		/** カメラの健全性の診断。 */
		FACFCameraHealthDiagnostics Health;
		/** 描画された視点を読めたか。 */
		bool bHasRenderedView = false;
		/** 描画された視点の位置。 */
		FVector RenderedLocation = FVector::ZeroVector;
		/** 描画された視点の回転。 */
		FRotator RenderedRotation = FRotator::ZeroRotator;
		/** 描画された視点の FOV（degree）。 */
		float RenderedFov = 0.f;
		/** 画面の ViewTarget の名前。 */
		FString ViewTarget;
		/** プレイヤーに見えているのが ACF の姿勢か（Weight 1、バイパス・抑制されていない、その ViewTarget が画面に出ている）。 */
		bool bAcfOnScreen = false;
		/** ACF の出力の状態の説明。 */
		FString OutputState;
	};
	FDebugView ReadDebug() const;
	static const FRow* FindRow(const FDebugView& View, const TCHAR* Label);

	// --- Composition ----------------------------------------------------------------------------------------------
	/** 画面に投影した点1つ。 */
	struct FProjectedPoint
	{
		/** 点の名前。 */
		FString Label;
		/** ワールドでの位置。 */
		FVector World = FVector::ZeroVector;
		/** プレイヤーの視点の矩形の中のピクセル（(0,0) がその左上）。Ndc は正規化デバイス座標（-1..1、y は上向き）。 */
		FVector2D Pixel = FVector2D::ZeroVector;
		/** 正規化デバイス座標（-1..1、y は上向き）。 */
		FVector2D Ndc = FVector2D::ZeroVector;
		/** カメラの前にあるか。 */
		bool bInFront = false;
		/** 画面の中にあるか。 */
		bool bOnScreen = false;
	};

	/** Composition のビューが表示するもの。 */
	struct FCompositionView
	{
		/** 情報が有効か。 */
		bool bValid = false;
		/** 無効な理由。 */
		FString Reason;
		/** Viewport の中でのプレイヤーの視点の矩形（画面分割のときは一部）。 */
		FIntRect ViewRect;
		/** Viewport 全体の大きさ（ピクセル）。 */
		FIntPoint ViewportSize = FIntPoint::ZeroValue;
		/** レンダラが使う View Projection の行列。 */
		FMatrix ViewProjection = FMatrix::Identity;
		/** PlayerCameraManager の FOV（degree）。 */
		float Fov = 0.f;
		/** プレイヤーの視点の矩形の縦横比（カメラが縦横比を制限すると、投影が使う縦横比と異なる）。 */
		float AspectRatio = 0.f;
		/** 投影が実際に使う縦横比。 */
		float ProjectionAspect = 0.f;
		/** 投影が実際に使う水平の FOV（2 atan(1 / M[0][0])）。PCM の FOV と少し違うことがある。 */
		float ProjectionFov = 0.f;
		/** 投影の中心（描画された視点の原点）。 */
		FVector ViewOrigin = FVector::ZeroVector;
		/** 描画された視点の回転。 */
		FRotator ViewRotation = FRotator::ZeroRotator;
		/** 画面の ViewTarget の名前。 */
		FString ViewTarget;
		/** ACF の姿勢が画面に出ているか。 */
		bool bAcfOnScreen = false;
		/** ACF の出力の状態の説明。 */
		FString OutputState;
		/** 投影した対象の点。 */
		TArray<FProjectedPoint> Points;
	};
	FCompositionView ReadComposition() const;

	/** ワールドの点 → ViewRect の中のピクセル / NDC（レンダラが使う View Projection で）。カメラの後ろなら false。 */
	static bool ProjectPoint(const FMatrix& ViewProjection, const FIntRect& ViewRect, const FVector& World, FVector2D& OutPixel, FVector2D& OutNdc);

	/** 対象のプレイヤーの PIE の Viewport に描く 2D のガイド（中心、三分割、セーフエリア、投影した対象）。 */
	void SetGuidesVisible(bool bVisible);
	bool AreGuidesVisible() const { return DrawHandle.IsValid(); }
	/** 対象のプレイヤーに行った描画の回数（テスト: Viewport が実際に描いたか）と、最後の Canvas の大きさ。 */
	int32 GetNumGuideDraws() const { return NumGuideDraws; }
	FIntPoint GetLastGuideCanvasSize() const { return LastGuideCanvasSize; }
	/** 最後のガイドの描画で、Canvas 自身の SceneView（描画された視点）で投影した対象の NDC。 */
	const TArray<TPair<FString, FVector2D>>& GetLastGuidePoints() const { return LastGuidePoints; }

	// --- 比較（調整値の変更の前と後） ----------------------------------------------------------------------------------
	/** 比較の基準（変更前）として記録した値。 */
	struct FBaseline
	{
		/** 基準を記録したか。 */
		bool bValid = false;
		/** 記録したときの対象の説明。 */
		FString Target;
		/** 記録したときの Director のフレーム番号。 */
		uint64 Frame = 0;
		/** 記録したときの ACF の姿勢。 */
		FACFCameraPose AcfPose;
		/** 記録したときの描画された視点の位置。 */
		FVector RenderedLocation = FVector::ZeroVector;
		/** 記録したときの描画された視点の回転。 */
		FRotator RenderedRotation = FRotator::ZeroRotator;
		/** 記録したときの描画された視点の FOV（degree）。 */
		float RenderedFov = 0.f;
		/** 基準を記録したときの計測期間の統計（計測していなければ空）。 */
		FACFCameraProfileStats TotalUs;
		/** その計測期間の最初のフレーム番号。 */
		uint64 FirstFrame = 0;
		/** その計測期間の最後のフレーム番号。 */
		uint64 LastFrame = 0;
	};
	void CaptureBaseline();
	void ClearBaseline() { Baseline = FBaseline(); }
	const FBaseline& GetBaseline() const { return Baseline; }
	/** 「A（基準）と今」の行: 姿勢・FOV・時間の差と、両方の計測期間。基準が無ければ空。 */
	TArray<FString> DescribeComparison() const;

	/** 変わった対象を指すもの（前の Director の計測）を捨てる。パネルの更新から呼ぶ。 */
	void Validate();

private:
	UACFCameraDirector* ResolveDirector() const;
	FString DescribeTarget() const;
	void OnPrePIEEnded(bool bIsSimulating);
	void DrawGuides(UCanvas* Canvas, APlayerController* PlayerController);

	/** 観察する調整パネルのモデル。このモデルより長く生きる。 */
	FACFCameraTuningPanelModel& Target;
	/** 記録を強制している Director。寿命は延ばさない。 */
	TWeakObjectPtr<UACFCameraDirector> ProfiledDirector;
	/** 最後に計算した計測の統計。 */
	FProfileView Profile;
	/** 表示する統計を止めているか。 */
	bool bPaused = false;
	/** 調整値が最後に変わったときの Director のフレーム番号。 */
	uint64 TuningChangeFrame = 0;
	/** 比較の基準。 */
	FBaseline Baseline;
	/** PIE の Viewport にガイドを描くための登録。破棄時に外す。 */
	FDelegateHandle DrawHandle;
	/** PIE の終了を受けるための登録。破棄時に外す。 */
	FDelegateHandle PrePIEEndedHandle;
	/** ガイドを描いた回数。 */
	int32 NumGuideDraws = 0;
	/** 最後にガイドを描いた Canvas の大きさ。 */
	FIntPoint LastGuideCanvasSize = FIntPoint::ZeroValue;
	/** 最後のガイドの描画で投影した対象の NDC。 */
	TArray<TPair<FString, FVector2D>> LastGuidePoints;
};
