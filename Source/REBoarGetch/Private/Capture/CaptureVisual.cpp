#include "Capture/CaptureVisual.h"

#include "Capture/CapturePresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"

namespace CaptureVisual
{
	/** 0除算を避けるための最小の長さ（秒）。 */
	constexpr float MinDuration = .01f;

	// ---- 発光・リング・データ化の見た目のカーブ（Materialの見た目に合わせて調整済みの値） ----

	/** 命中直後（フラッシュなし）とデータ化開始時の発光量。この間をSmoothStepで上げる。 */
	constexpr float GlowAmountStart = .15f;
	constexpr float GlowAmountPeak = 1.f;

	/** 捕獲リングの不透明度と、出現時に広がる倍率（開始→最大）と広がりきるまでの時間（秒）。 */
	constexpr float RingAlpha = .8f;
	constexpr float RingScaleStart = .45f;
	constexpr float RingScaleEnd = 1.25f;
	constexpr float RingExpandTime = .22f;

	/** DataMaterialのDissolveProgress: Dissolve中に0→0.84、転送完了でさらに+0.17（1を少し超えて完全に消える）。 */
	constexpr float DissolveProgressAtDissolveEnd = .84f;
	constexpr float DissolveProgressFinishAdd = .17f;

	/** DataMaterialの発光量: Dissolve開始時に1＋この値、Dissolve終了時に1へ下げる。 */
	constexpr float DataGlowExtra = .45f;

	/** Cage受信リングの広がり方（VFX Scaleに対する倍率）。 */
	constexpr float ReceptionScaleStart = .3f;
	constexpr float ReceptionScaleEnd = .85f;

	/** MeshのBoundsが取れないときの既定値と、小さすぎるBoundsに対する下限（cm）。 */
	constexpr float TeleportDefaultRadius = 60.f;
	constexpr float TeleportDefaultHeight = 100.f;
	constexpr float TeleportMinRadius = 20.f;
	constexpr float TeleportMinHeight = 30.f;

	/** User.CommitTime の下限（秒）。 */
	constexpr float TeleportMinCommitTime = .05f;
}

FCaptureGlowSample FCaptureVisual::SampleGlow(float Age, const FCaptureVisualTimeline& Timeline, const FCaptureGlowSettings& Settings)
{
	using namespace CaptureVisual;

	const float P = FMath::Clamp(Age / FMath::Max(MinDuration, Timeline.DataStart), 0.f, 1.f);
	const float Envelope = FMath::Lerp(GlowAmountStart, GlowAmountPeak, FMath::SmoothStep(0.f, 1.f, P));

	FCaptureGlowSample Sample;
	Sample.Amount = Envelope;
	Sample.Color = FMath::Lerp(Settings.StartColor, Settings.PeakColor, P);

	// 命中直後の白いフラッシュから通常の発光へ戻す。
	if (Settings.HitFlashDuration > 0.f && Age < Settings.HitFlashDuration)
	{
		const float F = FMath::SmoothStep(0.f, 1.f, Age / Settings.HitFlashDuration);
		Sample.Amount = FMath::Lerp(Settings.HitFlashGlowAmount, Envelope, F);
		Sample.Color = FMath::Lerp(Settings.HitFlashColor, Sample.Color, F);
	}

	return Sample;
}

FCaptureRingSample FCaptureVisual::SampleRing(float Age, const FCaptureVisualTimeline& Timeline)
{
	using namespace CaptureVisual;

	const float Envelope = FMath::Clamp(
		(Timeline.GetTotal() - Age) / FMath::Max(MinDuration, Timeline.FinishDuration), 0.f, 1.f);
	const float Expand = FMath::Clamp(Age / RingExpandTime, 0.f, 1.f);

	FCaptureRingSample Sample;
	Sample.ScaleMultiplier = FMath::Lerp(RingScaleStart, RingScaleEnd, Expand);
	Sample.Alpha = RingAlpha * Envelope;
	return Sample;
}

FCaptureDataSample FCaptureVisual::SampleData(float DataAge, const FCaptureVisualTimeline& Timeline, float EndWidthScale)
{
	using namespace CaptureVisual;

	const float Age = FMath::Max(0.f, DataAge);
	const float DissolveP = FMath::Clamp(Age / FMath::Max(MinDuration, Timeline.DissolveDuration), 0.f, 1.f);
	const float FinishP = FMath::Clamp(
		(Age - Timeline.DissolveDuration) / FMath::Max(MinDuration, Timeline.FinishDuration), 0.f, 1.f);

	FCaptureDataSample Sample;
	Sample.DissolveProgress = FMath::Lerp(0.f, DissolveProgressAtDissolveEnd, DissolveP) + DissolveProgressFinishAdd * FinishP;
	Sample.GlowAmount = 1.f + DataGlowExtra * (1.f - DissolveP);
	Sample.RiseProgress = FinishP;
	// 上昇しながら横方向に細く吸い込まれる。
	Sample.WidthScale = FMath::Lerp(1.f, EndWidthScale, FMath::SmoothStep(0.f, 1.f, FinishP));
	return Sample;
}

FCaptureRingSample FCaptureVisual::SampleReception(float Age, float Duration)
{
	using namespace CaptureVisual;

	const float Fade = 1.f - FMath::Clamp(Age / FMath::Max(MinDuration, Duration), 0.f, 1.f);

	FCaptureRingSample Sample;
	Sample.ScaleMultiplier = FMath::Lerp(ReceptionScaleStart, ReceptionScaleEnd, 1.f - Fade);
	Sample.Alpha = ReceptionAlpha * Fade;
	return Sample;
}

float FCaptureVisual::GetTeleportStart(const FCaptureVisualTimeline& Timeline, float LeadTime)
{
	return FMath::Max(0.f, Timeline.DataStart - LeadTime);
}

float FCaptureVisual::GetTeleportCommitTime(const FCaptureVisualTimeline& Timeline, float TeleportStart)
{
	return FMath::Max(CaptureVisual::TeleportMinCommitTime, Timeline.GetTotal() - TeleportStart);
}

FCaptureTeleportShape FCaptureVisual::GetTeleportShape(const FVector& CaptureLocation, const TPair<FVector, FVector>* Bounds)
{
	using namespace CaptureVisual;

	FCaptureTeleportShape Shape;
	Shape.Foot = CaptureLocation;
	Shape.Radius = TeleportDefaultRadius;
	Shape.Height = TeleportDefaultHeight;

	if (Bounds)
	{
		const FVector& Origin = Bounds->Key;
		const FVector& Extent = Bounds->Value;
		Shape.Foot = FVector(Origin.X, Origin.Y, Origin.Z - Extent.Z);
		Shape.Radius = FMath::Max(TeleportMinRadius, static_cast<float>(FMath::Max(Extent.X, Extent.Y)));
		Shape.Height = FMath::Max(TeleportMinHeight, static_cast<float>(Extent.Z * 2.f));
	}

	return Shape;
}

void FCaptureVisualTarget::UpdateGlowAndRing(const FCaptureVisualTimeline& Timeline, const FCaptureGlowSettings& GlowSettings,
	const FLinearColor& CaptureColor, float VFXScale)
{
	// ---- 発光（プレイヤーの転送と同じ見た目では、捕獲演出Componentがスキャンとして進める） ----
	if (Glow && !bTransferStyle)
	{
		const FCaptureGlowSample Sample = FCaptureVisual::SampleGlow(Age, Timeline, GlowSettings);
		Glow->SetScalarParameterValue(TEXT("GlowAmount"), Sample.Amount);
		Glow->SetVectorParameterValue(TEXT("GlowColor"), Sample.Color);
	}

	// ---- 捕獲リング（広がってから、転送完了に向けて薄くなる） ----
	if (IsValid(VFX))
	{
		VFX->SetDesiredAge(Age);

		const FCaptureRingSample Ring = FCaptureVisual::SampleRing(Age, Timeline);
		VFX->SetWorldScale3D(FVector(VFXScale * Ring.ScaleMultiplier));
		VFX->SetVariableLinearColor(TEXT("User.Color"),
			FLinearColor(CaptureColor.R, CaptureColor.G, CaptureColor.B, Ring.Alpha));
	}
}

void FCaptureVisualTarget::UpdateDataConversion(const FCaptureVisualTimeline& Timeline, float EndWidthScale, float RiseDistance,
	const FBoarPlayerTransferDeparture* Squash)
{
	if (!bDataStarted)
		return;

	const float DataAge = FMath::Max(0.f, Age - Timeline.DataStart);

	if (IsValid(DataVFX))
	{
		DataVFX->SetDesiredAge(DataAge);
	}

	if (Squash)
	{
		// 全身がデータの輪郭のまま（Dissolveで消さない）、潰れ始めたら縦に潰れ・横に膨らみ、続いて小さなデータの塊へ圧縮する。
		const float SquashAge = DataAge - Squash->GetSquashStart();
		const float SquashTotal = FMath::Max(KINDA_SMALL_NUMBER, Squash->Squash.Duration + Squash->Compress.Duration);
		if (DataMaterial)
		{
			// グリッドの輪郭（Form）は1で全セルが点いた状態、捕獲のData Materialは0で消えていない状態。
			DataMaterial->SetScalarParameterValue(TEXT("DissolveProgress"), bTransferStyle ? 1.f : 0.f);
			DataMaterial->SetScalarParameterValue(TEXT("GlowAmount"),
				FBoarDataSquashCurves::Glow(Squash->Shape, SquashAge / SquashTotal));
		}

		if (SquashAge >= 0.f && IsValid(DataMesh))
		{
			if (!SquashRig.IsAttached())
			{
				const FVector Center = DataMesh->Bounds.Origin;
				SquashRig.Attach({DataMesh.Get()},
					FVector(Center.X, Center.Y, CaptureMinZ + CaptureHeight * Squash->Shape.PivotHeight));
			}

			SquashRig.SetScale(FBoarDataSquashCurves::Squash(Squash->Shape, Squash->Squash, Squash->Compress, SquashAge));
		}

		if (IsValid(CompressVFX))
		{
			CompressVFX->SetDesiredAge(FMath::Max(0.f, SquashAge));
		}
		return;
	}

	const FCaptureDataSample Data = FCaptureVisual::SampleData(DataAge, Timeline, EndWidthScale);

	if (DataMaterial)
	{
		DataMaterial->SetScalarParameterValue(TEXT("DissolveProgress"), Data.DissolveProgress);
		DataMaterial->SetScalarParameterValue(TEXT("GlowAmount"), Data.GlowAmount);
	}

	if (IsValid(DataMesh) && Mesh.IsValid())
	{
		DataMesh->SetRelativeLocation(Mesh->GetRelativeLocation() + FVector(0, 0, RiseDistance * Data.RiseProgress));

		// 上昇しながら横方向に細く吸い込まれる（残像Proxyだけを変形し、元のMeshは変えない）。
		const FVector Base = Mesh->GetRelativeScale3D();
		DataMesh->SetRelativeScale3D(FVector(Base.X * Data.WidthScale, Base.Y * Data.WidthScale, Base.Z));
	}
}

bool FCaptureVisualTarget::RestoreVisuals()
{
	if (bRestored)
		return false;

	bRestored = true;

	if (Mesh.IsValid() && Glow && Mesh->GetOverlayMaterial() == Glow)
	{
		Mesh->SetOverlayMaterial(OriginalOverlay);
	}

	if (Mesh.IsValid())
	{
		Mesh->SetVisibility(bOriginalVisible, false);
	}

	if (IsValid(DataMesh))
	{
		DataMesh->DestroyComponent();
	}

	SquashRig.Release();

	if (IsValid(CompressVFX))
	{
		CompressVFX->DestroyComponent();
	}
	CompressVFX = nullptr;

	if (IsValid(DataVFX))
	{
		DataVFX->DestroyComponent();
	}

	if (IsValid(VFX))
	{
		VFX->DestroyComponent();
	}

	if (IsValid(TeleportVFX))
	{
		TeleportVFX->DestroyComponent();
	}

	DataMesh = nullptr;
	DataVFX = nullptr;
	VFX = nullptr;
	TeleportVFX = nullptr;
	return true;
}
