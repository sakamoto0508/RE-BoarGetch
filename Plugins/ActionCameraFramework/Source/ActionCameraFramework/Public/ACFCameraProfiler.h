#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

/**
 * ACF のカメラの Profiler。ACF 自身の負荷を、ローカルプレイヤーごとに計る:
 *  - 評価の各段と、各カメラのノードの CPU 時間（FPlatformTime のサイクル）
 *  - ACF が出した Collision の問い合わせ（目的と形ごと）
 *  - 任意で、ACF のコードの実行中にゲームスレッドで起きたヒープの確保
 *
 * 計る各スコープは Unreal Insights の CPU のイベント（TRACE_CPUPROFILER_*）も出すので、同じ地点を Insights（`-trace=cpu`）でも
 * 見られる。Insights のイベントはトレースが組み込まれていれば常に存在する。下の ACF の記録の仕組みは Shipping から外され
 * （ACF_WITH_PROFILER == 0）、組み込まれていても記録していない間の負荷はスコープごとのポインタの確認1回。
 *
 * 所有: UACFCameraDirector（= ローカルプレイヤー）1つにつき FACFCameraProfiler が1つ。記録はリングバッファを使い、それは評価の
 * 最中ではなく記録を始めるときに確保する。記録の仕組みは UObject や World のポインタを持たない（ノードの名前は FName）ので、
 * World より長く残るものは無い。
 *
 * カメラの Profiler / Debugger は FACFCameraProfileFrame / Summarize を読む。ここには UI は無い。
 */

#ifndef ACF_WITH_PROFILER
#define ACF_WITH_PROFILER (!UE_BUILD_SHIPPING)
#endif

/** 計る区間。入れ子: Evaluate は SequenceTick..ShotProbe を含み、PostBlend は Deocclude / FramingRecovery を含む。 */
enum class EACFCameraProfileSection : uint8
{
	/** UACFCameraDirector::Evaluate（実際に動いた評価だけ。同じフレームのキャッシュした繰り返しは数えない）。 */
	Evaluate,
	/** カメラのシーケンス（フィニッシャー）を進める。Evaluate の中。 */
	SequenceTick,
	/** Instigator を失った要求の整理、優先度の決定、トランジションの開始・予約された戻りブレンド。Evaluate の中。 */
	ResolveRequests,
	/** このフレームに評価した全ての Rig（目的の要求と生きているブレンドの元）の Body + Aim + Framing の段。Evaluate の中。 */
	RigEvaluate,
	/** エフェクトのスタックの評価と、Collision の前後での適用。Evaluate の中。 */
	Effects,
	/** PostBlend の段（Collision ノードとその Constraint Solver）。Evaluate の中。 */
	PostBlend,
	/** Constraint Solver: Deoccluder（見えるかの確認と候補の探索）。PostBlend の中。 */
	Deocclude,
	/** Constraint Solver: 構図の回復。PostBlend の中。 */
	FramingRecovery,
	/** カメラのシーケンスのショットが収まるかの試し（使い捨ての Rig の評価）。SequenceTick の中。 */
	ShotProbe,
	/** OnPreEvaluate の Broadcast（Sequencer のモジュールの状態の更新）。Evaluate の前で、入れ子ではない。 */
	PreEvaluate,
	/** 裏評価のときだけ: ゲームプレイの ViewTarget のカメラを求める（CalcCamera）。入れ子ではない。 */
	BackgroundUpstream,
	/** 最後の出力のガードの Sweep（PCM の Weight のブレンドと Shake の後。PCM の ViewTarget の更新ごとに1回）。入れ子ではない。 */
	OutputGuard,
	Num
};

/** ACF が Collision の問い合わせを出した理由。 */
enum class EACFCameraQueryPurpose : uint8
{
	/** Collision ノード: ピボット → カメラの Sweep（ピボットがジオメトリの中から始まったときのやり直しも）。 */
	Collision,
	/** Deoccluder: 目標の補正が見えるか（補正中は元の姿勢も）。 */
	DeoccluderCheck,
	/** Deoccluder: 候補の探索（遮られていると確かめたときだけ。頻度を抑える）。 */
	DeoccluderSearch,
	/** 最後の出力のガード。 */
	OutputGuard,
	/** カメラのシーケンスのショットの試し（試した Rig の Sweep と、攻撃側・対象への見通し）。 */
	ShotProbe,
	Num
};

enum class EACFCameraQueryShape : uint8
{
	Sweep,
	Line,
	Num
};

/** ノード1回の実行の計測結果。 */
struct FACFCameraProfileNodeSample
{
	/** ノードのクラス名（UObject のポインタは持たない）。 */
	FName NodeName;
	/** EACFCameraNodeStage. */
	uint8 Stage = 0;
	/** その実行にかかった CPU のサイクル。 */
	uint64 Cycles = 0;
};

/** 1人のローカルプレイヤーの、Engine の1フレーム分に記録したもの全て。ただのデータで、大きさは固定（ヒープを使わない）。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraProfileFrame
{
	/** 1フレームに記録するノードの実行の最大数。 */
	static constexpr int32 MaxNodeSamples = 24;
	/** 計る区間の数。 */
	static constexpr int32 NumSections = static_cast<int32>(EACFCameraProfileSection::Num);
	/** 問い合わせの目的の数。 */
	static constexpr int32 NumPurposes = static_cast<int32>(EACFCameraQueryPurpose::Num);
	/** 問い合わせの形の数。 */
	static constexpr int32 NumShapes = static_cast<int32>(EACFCameraQueryShape::Num);

	/** Engine のフレーム番号。 */
	uint64 FrameNumber = 0;
	/** そのフレームのゲーム時間の経過（秒）。 */
	float DeltaTime = 0.f;
	/** このフレームに動いた Director の評価の回数（ふつうは 1。差分 0 の評価をやり直したときは 2）。 */
	uint8 NumEvaluations = 0;
	/** 裏評価だったか（画面に外部の ViewTarget だけが出ていた。例: Sequencer の Camera Cut）。 */
	bool bBackground = false;
	/** 区間ごとの CPU のサイクル。 */
	uint64 SectionCycles[NumSections] = {};
	uint16 Queries[NumPurposes][NumShapes] = {};
	/** ACF のコードの実行中にゲームスレッドで起きたヒープの確保の回数（確保の数え方が入っていてオンのときだけ）。 */
	uint32 Allocations = 0;
	/** 確保したバイト数。 */
	uint64 AllocatedBytes = 0;
	/** 区間ごとの確保の回数（最後の要素はどの区間の外でもないもの）。 */
	uint16 AllocationsBySection[NumSections + 1] = {};
	/** 記録したノードの実行の数。 */
	int32 NumNodeSamples = 0;
	/** 入りきらなかったノードの実行の数（1フレームに MaxNodeSamples 回より多く実行したもの）。 */
	int32 DroppedNodeSamples = 0;
	/** ノードの実行の計測結果。 */
	FACFCameraProfileNodeSample Nodes[MaxNodeSamples];

	double GetSectionMicroseconds(EACFCameraProfileSection Section) const;
	int32 GetQueries(EACFCameraQueryPurpose Purpose) const;
	int32 GetQueries(EACFCameraQueryShape Shape) const;
	/** 評価の中で出した問い合わせ（出力のガード以外の全て）。 */
	int32 GetEvaluationQueries() const;
	/** このフレームの ACF の全ての問い合わせ（評価と出力のガード）。 */
	int32 GetFrameQueries() const;
	/** このフレームの ACF 自身の時間: Evaluate + PreEvaluate + BackgroundUpstream + OutputGuard（入れ子ではない）。 */
	double GetTotalMicroseconds() const;
};

/** 値の並びの平均・中央値・P95・最大。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraProfileStats
{
	/** 値の数。 */
	int32 Samples = 0;
	/** 平均。 */
	double Mean = 0.0;
	/** 中央値。 */
	double Median = 0.0;
	/** 95 パーセンタイル。 */
	double P95 = 0.0;
	/** 最大。 */
	double Max = 0.0;

	/** Values をその場で並べ替える。 */
	static FACFCameraProfileStats Compute(TArray<double>& Values);
	FString ToString(int32 Decimals = 2) const;
};

/** 複数のフレームの集計（メモリを確保するので、評価の外で呼ぶ。例: 報告から）。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraProfileSummary
{
	/** 集計したフレームの数。 */
	int32 NumFrames = 0;
	/** 集計した評価の回数。 */
	int32 NumEvaluations = 0;
	/** 裏評価だったフレームの数。 */
	int32 NumBackgroundFrames = 0;
	/** フレームあたりの ACF の時間（µs）。 */
	FACFCameraProfileStats TotalUs;
	/** 区間ごとのフレームあたりの時間（µs）。 */
	FACFCameraProfileStats SectionUs[FACFCameraProfileFrame::NumSections];
	/** フレームあたりの問い合わせの数。 */
	FACFCameraProfileStats QueriesPerFrame;
	/** 評価あたりの問い合わせの数。 */
	FACFCameraProfileStats QueriesPerEvaluation;
	/** 目的ごとのフレームあたりの問い合わせの数。 */
	FACFCameraProfileStats QueriesByPurpose[FACFCameraProfileFrame::NumPurposes];
	/** 形ごとのフレームあたりの問い合わせの数。 */
	FACFCameraProfileStats QueriesByShape[FACFCameraProfileFrame::NumShapes];
	/** ノードのクラスごと: それが動いたフレームについての、フレームあたりの時間（そのフレームの実行の合計）。 */
	TArray<TPair<FName, FACFCameraProfileStats>> NodeUs;
	/** 確保の回数の合計。 */
	uint64 Allocations = 0;
	/** 確保したバイト数の合計。 */
	uint64 AllocatedBytes = 0;
	/** 確保があったフレームの数。 */
	int32 FramesWithAllocations = 0;
	/** 区間ごとの確保の回数の合計（最後の要素はどの区間の外でもないもの）。 */
	uint64 AllocationsBySection[FACFCameraProfileFrame::NumSections + 1] = {};
	/** 入りきらなかったノードの実行の数の合計。 */
	int32 DroppedNodeSamples = 0;

	static FACFCameraProfileSummary Summarize(TConstArrayView<const FACFCameraProfileFrame*> Frames);
	FString ToString() const;
};

ACTIONCAMERAFRAMEWORK_API const TCHAR* LexToString(EACFCameraProfileSection Section);
ACTIONCAMERAFRAMEWORK_API const TCHAR* LexToString(EACFCameraQueryPurpose Purpose);
ACTIONCAMERAFRAMEWORK_API const TCHAR* LexToString(EACFCameraQueryShape Shape);

#if ACF_WITH_PROFILER

/** Director ごとの記録の仕組み（ファイルのコメントを参照）。ゲームスレッドのみ。 */
class ACTIONCAMERAFRAMEWORK_API FACFCameraProfiler
{
public:
	/** リングバッファの既定のフレーム数。 */
	static constexpr int32 DefaultCapacity = 1024;

	/** リングバッファを確保し（記録の仕組みの唯一の確保）、記録を始める。既に記録中なら古いフレームを残す。 */
	void Start(int32 Capacity = DefaultCapacity);
	/** 記録をやめ、バッファを解放する。 */
	void Stop();
	/** 記録したフレームを捨てる。記録は続ける。 */
	void Clear();
	bool IsRecording() const { return Frames.Num() > 0; }
	int32 Capacity() const { return Frames.Num(); }

	/** 記録したフレーム（古い順）。 */
	int32 Num() const { return Count; }
	const FACFCameraProfileFrame& GetFrame(int32 IndexFromOldest) const;
	void GetFrames(TArray<const FACFCameraProfileFrame*>& Out) const;
	/** 一番新しいフレーム。無ければ null。 */
	const FACFCameraProfileFrame* GetLatestFrame() const { return Count > 0 ? &Frames[Head] : nullptr; }

	/** 今ゲームスレッドで動いている ACF のコードの Profiler。無ければ null（記録していない・ACF の外）。 */
	static FACFCameraProfiler* GetActive() { return GActive; }

	/**
	 * スコープの間 Profiler を有効なものにし、Frame の記録を選ぶ（同じフレーム番号の記録は共有するので、1フレームの事前の評価・
	 * 評価・ガードは1つの記録に入る）。null なら何もしない。
	 */
	struct ACTIONCAMERAFRAMEWORK_API FActiveScope
	{
		FActiveScope(FACFCameraProfiler* Profiler, uint64 FrameNumber, float DeltaTime, bool bIsEvaluation, bool bBackground);
		~FActiveScope();
		/** スコープに入る前に有効だった Profiler（抜けるときに戻す）。 */
		FACFCameraProfiler* Previous;
		/** このスコープが有効な Profiler を設定したか。 */
		bool bSet;
	};

	/** 有効な Profiler の区間の時間を計る（内側の区間を含む）。 */
	struct FSectionScope
	{
		explicit FSectionScope(EACFCameraProfileSection InSection)
			: Profiler(GActive), Section(InSection)
		{
			if (Profiler)
			{
				PreviousSection = Profiler->CurrentSection;
				Profiler->CurrentSection = static_cast<int8>(Section);
				Start = FPlatformTime::Cycles64();
			}
		}
		~FSectionScope()
		{
			if (Profiler)
			{
				Profiler->AddSection(Section, FPlatformTime::Cycles64() - Start);
				Profiler->CurrentSection = PreviousSection;
			}
		}
		/** 計る Profiler（記録していなければ null）。 */
		FACFCameraProfiler* Profiler;
		/** 計る区間。 */
		EACFCameraProfileSection Section;
		/** 計り始めたときのサイクル。 */
		uint64 Start = 0;
		/** スコープに入る前の区間（抜けるときに戻す。-1 はどの区間でもない）。 */
		int8 PreviousSection = -1;
	};

	/** スコープの中で数える問い合わせの目的を設定する。 */
	struct FPurposeScope
	{
		explicit FPurposeScope(EACFCameraQueryPurpose InPurpose)
			: Profiler(GActive)
		{
			if (Profiler)
			{
				Previous = Profiler->Purpose;
				Profiler->Purpose = InPurpose;
			}
		}
		~FPurposeScope()
		{
			if (Profiler)
			{
				Profiler->Purpose = Previous;
			}
		}
		/** 数える Profiler（記録していなければ null）。 */
		FACFCameraProfiler* Profiler;
		/** スコープに入る前の目的（抜けるときに戻す）。 */
		EACFCameraQueryPurpose Previous = EACFCameraQueryPurpose::Collision;
	};

	static void CountQuery(EACFCameraQueryShape Shape)
	{
		if (FACFCameraProfiler* Profiler = GActive)
		{
			Profiler->AddQuery(Shape);
		}
	}

	/** ノードが実行されるたびに Rig が呼ぶ（ショットを試している間は何もしない）。 */
	void AddNode(FName NodeName, uint8 Stage, uint64 Cycles);

	/** 確保の数え方から呼ばれる（ゲームスレッド、有効なスコープの中）。 */
	void AddAllocation(SIZE_T Size);

	EACFCameraQueryPurpose GetPurpose() const { return Purpose; }
	int8 GetCurrentSection() const { return CurrentSection; }

private:
	void AddSection(EACFCameraProfileSection Section, uint64 Cycles);
	void AddQuery(EACFCameraQueryShape Shape);
	FACFCameraProfileFrame* BeginFrame(uint64 FrameNumber);

	/** 記録したフレームのリングバッファ（記録していなければ空）。 */
	TArray<FACFCameraProfileFrame> Frames;
	/** 一番新しいフレームの位置（-1 なら無い）。 */
	int32 Head = -1;
	/** 記録したフレームの数。 */
	int32 Count = 0;
	/** 今記録しているフレーム。 */
	FACFCameraProfileFrame* CurrentFrame = nullptr;
	/** 今数えている問い合わせの目的。 */
	EACFCameraQueryPurpose Purpose = EACFCameraQueryPurpose::Collision;
	/** 今計っている区間（-1 はどの区間でもない）。 */
	int8 CurrentSection = -1;

	/** 今ゲームスレッドで有効な Profiler。 */
	static FACFCameraProfiler* GActive;
};

/**
 * ACF の Profiler のスコープが有効な間にゲームスレッドで起きたヒープの確保を、Engine のアロケータ（GMalloc）を転送用の
 * プロキシで包んで数える（Engine が実行時に自分のデバッグ用のプロキシを入れるのと同じ方法）。頼まれたときだけ入れ
 * （ACF.Profile.Allocations 1 / テスト）、外すことはない（オフにすると数えるのをやめ、転送は残る）。他のスレッドと ACF の外の
 * コードは、数えずに転送する。
 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraAllocationCounter
{
	/** 記録する呼び出し元の最大数。 */
	static constexpr int32 MaxSites = 64;
	/** 記録する呼び出し履歴の最大の深さ。 */
	static constexpr int32 MaxDepth = 20;

	/** 数えている間に見つけた、確保の呼び出し履歴1つ。 */
	struct FSite
	{
		/** 呼び出し履歴のハッシュ。 */
		uint64 Hash = 0;
		/** その呼び出し履歴での確保の回数。 */
		uint32 Count = 0;
		/** その呼び出し履歴で確保したバイト数。 */
		uint64 Bytes = 0;
		/** 確保が起きた区間（-1 はどの区間でもない）。 */
		int8 Section = -1;
		/** 記録した呼び出し履歴の深さ。 */
		int32 Depth = 0;
		/** 呼び出し履歴のアドレス。 */
		uint64 Stack[MaxDepth] = {};
	};

	/** プロキシを1回だけ入れる。プラットフォームが固定のアロケータのクラスを使うなら false。 */
	static bool Install();
	static bool IsInstalled();
	static void SetCounting(bool bEnabled);
	static bool IsCounting();

	/** 数えている間に取った呼び出し履歴（重複なしで MaxSites まで。それ以降の新しい呼び出し元はあふれとして数える）。 */
	static void GetSites(TArray<FSite>& Out, uint32& OutOverflowCount);
	static void ResetSites();
	/** 呼び出し元をシンボルに変える（メモリを確保するので、数えるのをオフにして呼ぶ）。数え方自身のフレームは飛ばす。 */
	static FString DescribeSite(const FSite& Site, int32 MaxFrames = 10);
};

namespace ACFCameraProfiling
{
	/** コンソールでの操作: ACF.Profile（0 / 1）と ACF.Profile.Capacity。 */
	ACTIONCAMERAFRAMEWORK_API bool IsRequestedByConsole();
	ACTIONCAMERAFRAMEWORK_API int32 GetRequestedCapacity();
	/** 記録したフレームごとに1行（区間はマイクロ秒、問い合わせ、確保、ノードの実行）。メモリを確保する。 */
	ACTIONCAMERAFRAMEWORK_API FString BuildCsv(const FACFCameraProfiler& Profiler);
}

#define ACF_PROFILE_SCOPE(Section) \
	TRACE_CPUPROFILER_EVENT_SCOPE(ACF_##Section); \
	FACFCameraProfiler::FSectionScope UE_JOIN(ACFProfileSection_, __LINE__)(EACFCameraProfileSection::Section)
#define ACF_PROFILE_PURPOSE(PurposeName) \
	FACFCameraProfiler::FPurposeScope UE_JOIN(ACFProfilePurpose_, __LINE__)(EACFCameraQueryPurpose::PurposeName)
#define ACF_PROFILE_QUERY(ShapeName) FACFCameraProfiler::CountQuery(EACFCameraQueryShape::ShapeName)

#else

#define ACF_PROFILE_SCOPE(Section) TRACE_CPUPROFILER_EVENT_SCOPE(ACF_##Section)
#define ACF_PROFILE_PURPOSE(PurposeName)
#define ACF_PROFILE_QUERY(ShapeName)

#endif // ACF_WITH_PROFILER
