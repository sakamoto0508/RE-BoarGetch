#pragma once

#include "CoreMinimal.h"
#include "Presentation/StageFlow/StageIntroductionTypes.h"

class UCurveFloat;

/** タイムライン上の1区間（全景・特徴的な場所の1カット・転送・TPS復帰のいずれか）。 */
struct REBOARGETCH_API FStageIntroductionSegment
{
	/** この区間の段階。 */
	EStageIntroductionPhase Phase = EStageIntroductionPhase::Transfer;
	/** 全景は0、特徴的な場所はCameraRigのLandmarkShotsの番号。カメラのカットでない区間はINDEX_NONE。 */
	int32 ShotIndex = INDEX_NONE;
	/** 区間の開始時刻（演出開始からの秒）。 */
	float StartTime = 0.f;
	/** 区間の長さ（秒、0より大きい）。 */
	float Duration = 0.f;
};

/** ある時刻での演出の位置。 */
struct REBOARGETCH_API FStageIntroductionSample
{
	/** その時刻の段階。全区間を過ぎていればFinished。 */
	EStageIntroductionPhase Phase = EStageIntroductionPhase::Finished;
	/** Segmentsの番号。Finishedなら最後の区間の次（=区間数）。 */
	int32 SegmentIndex = 0;
	/** その区間のShotIndex（カメラのカットでなければINDEX_NONE）。 */
	int32 ShotIndex = INDEX_NONE;
	/** 区間の中の進み（0～1、線形）。 */
	float Alpha = 1.f;
};

/** 転送の中の各要素の進み。いずれも0～1です。 */
struct REBOARGETCH_API FStageIntroductionTransferSample
{
	/** ホログラムの形成の進み（下から上。SolidifyStartで1）。 */
	float FormProgress = 0.f;
	/** 実体化の進み（ホログラムの発光が引いて通常の見た目になる。転送の終わりで1）。 */
	float SolidifyAlpha = 0.f;
};

// ステージ開始演出の時間配分を、World・Actorを使わずに計算します（Automation Testの対象）。
// 区間の並びは「全景 → 特徴的な場所（0～2カット）→ 転送 → TPS復帰」で固定し、どれを含めるか・各区間の長さはモード設定と
// CameraRigのカットの長さから決めます。演出側（Director）は毎フレームの実時間をSampleへ渡し、段階の切り替わりを検出します。
/** ステージ開始演出の区間の並びと、時刻から段階・進みを求める計算。 */
class REBOARGETCH_API FStageIntroductionTimeline
{
public:
	/**
	 * モード設定とCameraRigのカットの長さから区間を並べます。
	 * OverviewShotDurationが0以下（CameraRigが無いなど）なら全景を省きます。LandmarkShotDurationsは先頭からMaxLandmarkShots個まで使います。
	 * 転送とTPS復帰は必ず含めます（カメラの演出が無くてもプレイヤーの実体化とカメラ復帰は行うため）。
	 */
	static FStageIntroductionTimeline Build(const FStageIntroductionModeSettings& Mode, float OverviewShotDuration,
		TConstArrayView<float> LandmarkShotDurations);

	/** Retryの遷移オプションとクリア済みかどうかから再生モードを選びます。Retryを優先します。 */
	static EStageIntroductionMode ResolveMode(bool bRetryRequested, bool bStageCleared);

	/** BPで指定した区切りを、形成開始・実体化開始・終端の順に正規化します。 */
	static FStageIntroductionTransferTiming ResolveTransferTiming(const FStageIntroductionTransferTiming& Timing);

	/** 転送の進み（0～1）から各要素の進みを求めます。区切りの順序が崩れた設定は前の区切りに揃えて扱います。 */
	static FStageIntroductionTransferSample SampleTransfer(const FStageIntroductionTransferTiming& Timing, float TransferAlpha);

	/** カットの進み（0～1）にカーブを適用します。Curveが無ければEase In/Out（指数2）です。結果は0～1に収めます。 */
	static float EaseShotAlpha(float Alpha, const UCurveFloat* Curve);

	/** 演出開始からの秒で段階と進みを返します。負の時刻は先頭、終端以降はFinishedです。 */
	FStageIntroductionSample Sample(float Time) const;

	/** 最初に現れるその段階の開始時刻。含まれない段階は負の値です。 */
	float GetPhaseStartTime(EStageIntroductionPhase Phase) const;

	/** 全区間の合計（秒）。 */
	float GetTotalDuration() const { return TotalDuration; }

	/** 並べた区間（開始時刻の順）。 */
	const TArray<FStageIntroductionSegment>& GetSegments() const { return Segments; }

private:
	/** 区間を末尾に足します。Durationは下限で丸めます。 */
	void AddSegment(EStageIntroductionPhase Phase, int32 ShotIndex, float Duration);

	/** 開始時刻の順に並んだ区間。 */
	TArray<FStageIntroductionSegment> Segments;
	/** 全区間の合計（秒）。 */
	float TotalDuration = 0.f;
};
