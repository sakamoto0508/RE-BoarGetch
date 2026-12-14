#include "UI/StageSelect/BoarStagePreviewActor.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ShaderCompiler.h"
#include "UI/StageSelect/StageDioramaFraming.h"

namespace
{
	/** 撮影するRender Targetの解像度（px）。表示枠（約940×700px）と同程度にし、必要以上に大きくしない。 */
	constexpr int32 PreviewTextureWidth = 1024;
	constexpr int32 PreviewTextureHeight = 768;
}

ABoarStagePreviewActor::ABoarStagePreviewActor()
{
	// 生成直後の撮り直しと自動回転のあいだだけTickを動かす。Stage選択がPauseを伴っても表示が止まらないようにする。
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	TurntablePivot = CreateDefaultSubobject<USceneComponent>(TEXT("TurntablePivot"));
	TurntablePivot->SetupAttachment(GetRootComponent());
	// カメラと疑似ライトの向きは固定し、模型だけを回す。照らされる面が画面上で常に同じ側になり、回転中も陰影が崩れない。
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(GetRootComponent());
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ProjectionType = ECameraProjectionMode::Perspective;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetBloom(false);
	Capture->ShowFlags.SetMotionBlur(false);
}

// 定義されたMeshだけを撮影対象に登録します。衝突・Navigationへの影響を無効にした表示専用の構成です。
UTextureRenderTarget2D* ABoarStagePreviewActor::CreatePreview()
{
	if (Target)
		return Target;
	if (Parts.IsEmpty())
		return nullptr;

	TArray<TPair<UStaticMeshComponent*, FTransform>> Meshes;
	TArray<FVector> LocalCorners;

	for (const auto& Part : Parts)
	{
		if (!Part.Mesh)
			continue;

		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		AddInstanceComponent(Mesh);
		Mesh->SetupAttachment(TurntablePivot);
		Mesh->SetStaticMesh(Part.Mesh);
		Mesh->bUseDefaultCollision = false;
		Mesh->SetCollisionProfileName(TEXT("NoCollision"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetVisibleInSceneCaptureOnly(true);

		if (Part.Material)
			Mesh->SetMaterial(0, Part.Material);

		Meshes.Emplace(Mesh, Part.Transform);
		// 部品のBoundsの8隅を部品の向きのまま変換する。変換後に軸平行の箱へ囲み直すと、斜めの部品では角が外へ張り出す。
		FVector Corners[8];
		Part.Mesh->GetBoundingBox().GetVertices(Corners);
		for (const FVector& Corner : Corners)
			LocalCorners.Add(Part.Transform.TransformPosition(Corner));
	}

	if (Meshes.IsEmpty())
		return nullptr;

	// 回転軸を部品全体の中心に置き、部品は軸からの相対位置で付ける。BPの部品配置を変えずに、その場で回るようにするため。
	const FStageDioramaTurntableVolume Volume = FStageDioramaFraming::ComputeTurntableVolume(LocalCorners);
	const FVector AxisOffset(Volume.AxisCenter, 0.);
	TurntablePivot->SetRelativeLocation(AxisOffset);

	for (const auto& [Mesh, PartTransform] : Meshes)
	{
		FTransform Relative = PartTransform;
		Relative.AddToTranslation(-AxisOffset);
		Mesh->SetRelativeTransform(Relative);
		Mesh->RegisterComponent();
		// 画面外に置くため通常のストリーミングでは低解像度のままになりやすく、先読みを要求します。
		Mesh->PrestreamTextures(RecaptureDuration + 1.f, false);
		Capture->ShowOnlyComponent(Mesh);
	}

	// 一周する範囲全体が収まる距離を生成時に一度だけ決める。ステージごとに大きさが違っても画面上の大きさと視点の高さが揃う。
	const FStageDioramaCameraPlacement Placement = FStageDioramaFraming::Fit(Volume, CameraPitch, CameraYaw, CameraFieldOfView,
		static_cast<float>(PreviewTextureWidth) / PreviewTextureHeight, FramingFill, FramingCenterHeight);
	Capture->SetRelativeLocationAndRotation(Placement.Location, Placement.Rotation);
	Capture->FOVAngle = CameraFieldOfView;

	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->ClearColor = FLinearColor(0, 0, 0, 1); // Captureのアルファには不透明度の反転値が入ります。
	Target->InitCustomFormat(PreviewTextureWidth, PreviewTextureHeight, PF_FloatRGBA, false);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	CaptureAtCurrentAngle();

	// 生成と同じフレームの撮影はデフォルトマテリアルで写ることがあるため、準備完了まで撮り直します。
	RecaptureRemaining = RecaptureDuration;
	UpdateTickEnabled();
	return Target;
}

void ABoarStagePreviewActor::SetTurntableActive(bool bActive)
{
	if (bTurntableActive == bActive)
		return;

	bTurntableActive = bActive;
	// 再開した最初のTickで撮影し、止まっていた角度から途切れずに動き出すようにする。
	TurntableCaptureElapsed = UE_BIG_NUMBER;
	UpdateTickEnabled();
}

void ABoarStagePreviewActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!Target)
	{
		SetActorTickEnabled(false);
		return;
	}

	bool bCapture = false;
	if (bTurntableActive)
	{
		// 角度を毎Tick進め、撮影だけを間引く。撮影頻度を下げてもフレームレートに関係なく同じ速さで回る。
		TurntableAngle = FMath::Fmod(TurntableAngle + TurntableSpeed * DeltaSeconds, 360.f);
		TurntableCaptureElapsed += DeltaSeconds;
		const float Interval = TurntableCaptureRate > 0.f ? 1.f / TurntableCaptureRate : 0.f;
		if (TurntableCaptureElapsed >= Interval)
		{
			bCapture = true;
			// 長いヒッチの後にまとめて撮り直さないよう、遅れは1回分までしか持ち越さない。
			TurntableCaptureElapsed = Interval > 0.f ? FMath::Fmod(TurntableCaptureElapsed, Interval) : 0.f;
		}
	}

	if (RecaptureRemaining > 0.f)
	{
		RecaptureRemaining -= DeltaSeconds;
		bCapture = true;
	}

#if WITH_EDITOR
	// PIEではシェーダーが非同期コンパイル中だとデフォルトマテリアルで描画されるため、完了まで撮り直しを延長します。
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		RecaptureRemaining = FMath::Max(RecaptureRemaining, UE_KINDA_SMALL_NUMBER);
		bCapture = true;
	}
#endif

	if (bCapture)
		CaptureAtCurrentAngle();

	UpdateTickEnabled();
}

void ABoarStagePreviewActor::CaptureAtCurrentAngle()
{
	// 回転は撮影する瞬間だけ反映する。間引いたTickでTransformの更新を重ねない。
	TurntablePivot->SetRelativeRotation(FRotator(0.f, TurntableAngle, 0.f));
	Capture->CaptureScene();
}

void ABoarStagePreviewActor::UpdateTickEnabled()
{
	SetActorTickEnabled(Target && (bTurntableActive || RecaptureRemaining > 0.f));
}
