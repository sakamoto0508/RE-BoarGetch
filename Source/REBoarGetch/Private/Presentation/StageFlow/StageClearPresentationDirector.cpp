#include "Presentation/StageFlow/StageClearPresentationDirector.h"
#include "Presentation/Transfer/PlayerTransferProfile.h"
#include "Presentation/Common/PresentationMontage.h"
#include "Presentation/StageFlow/StageClearPresentationCurves.h"
#include "REBoarGetch.h"
#include "UI/Common/BoarUILayers.h"

#include "ACFCameraBlueprintLibrary.h"
#include "ACFCameraSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Cage/Cage.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "Item/SpecialCoin.h"
#include "Item/SpecialCoinPresentationComponent.h"
#include "UI/Gameplay/BoarStageClearBannerWidget.h"

namespace StageClearPresentation
{
	/** CapsuleのHalf Height・半径が取れないときの既定値（cm）。 */
	constexpr float DefaultCapsuleHalfHeight = 90.f;
	constexpr float DefaultCapsuleRadius = 35.f;

	// ---- 勝利カメラ ----

	/** カメラの最終位置までのSweep球と、現在のカメラから開始位置までのSweep球の半径（cm）。 */
	constexpr float CameraProbeRadius = 15.f;
	constexpr float BlendPathProbeRadius = 10.f;

	/** 回り込みの円弧を遮蔽物の判定で区切る数（円弧上の点を結ぶ折れ線でSweepする）。 */
	constexpr int32 ApproachPathSegments = 6;

	// ---- アニメーション ----


	// ---- VFX ----

	/** 網が見つからないとき、星を出す高さ（足元からcm）。 */
	constexpr float StarFallbackHeight = 110.f;

	/** 星のVFXを色ごとに回す角度（3色で一周）。 */
	constexpr float StarYawStep = 120.f;

	/** Meshが無いときに分解範囲として使う箱（足元からの半径と下端・上端、cm）。 */
	const FVector DissolveFallbackMin(40, 40, 70);
	const FVector DissolveFallbackMax(40, 40, 110);



	/** 0除算・極端に短い演出を避けるための各時間の下限（秒）。 */
	constexpr float MinRampDuration = .01f;
	constexpr float MinDissolveDuration = .05f;
	constexpr float MinRetreatDuration = .1f;
	constexpr float MinParticleFadeDuration = .05f;
	constexpr float MinScreenFadeDuration = .01f;
	constexpr float MinRewardCoinDropDuration = .05f;

	// ---- 初回Clear報酬コイン ----

	/** 出現直後の報酬コインの大きさの下限（大きさ0のTransformを作らないため）。 */
	constexpr float RewardCoinMinScale = .001f;

}

AStageClearPresentationDirector::AStageClearPresentationDirector()
{
	// 金・白・シアンの3色の星。
	StarColors = {FLinearColor(1.f, .82f, .08f), FLinearColor(.35f, 1.f, .4f), FLinearColor(.05f, .85f, 1.f)};
}

void AStageClearPresentationDirector::BeginPlay()
{
	Super::BeginPlay();

	// 必須の演出アセットが未設定なら1回だけErrorを出す。欠けた演出は個別に省き、Clear進行とResult表示は継続する。
	TArray<FString> Missing;

	if (!StarVFX)
		Missing.Add(TEXT("StarVFX"));

	// 転送の共通演出を使う場合、発光・分解の個別アセットは使わない。
	if (UsesSharedTransfer())
	{
		if (!TransferProfile->TransferVFX)
			Missing.Add(TEXT("TransferProfile.TransferVFX"));
	}
	else if (!GlowMaterial)
		Missing.Add(TEXT("GlowMaterial"));

	if (!UsesSharedTransfer())
	{
		if (!DataMaterial)
			Missing.Add(TEXT("DataMaterial"));

		if (!TransferVFX)
			Missing.Add(TEXT("TransferVFX"));

		if (!DataFragmentVFX)
			Missing.Add(TEXT("DataFragmentVFX (NS_StageClearDataFragments)"));
	}

	if (!Missing.IsEmpty())
	{
		UE_LOG(LogREBoarGetch, Error, TEXT("[StageClear] %s: %s が未設定です。該当する演出を省きます。"), *GetName(),
			*FString::Join(Missing, TEXT(", ")));
	}
}

TArray<FBoarPresentationStep> AStageClearPresentationDirector::MakePresentationSteps()
{
	// 時刻は並べ替えに使うのでここで確定させる。各段階はDirector自身が保持して実行するため、thisを捕まえてよい。
	const FStageClearPresentationTimeline& T = Timeline;
	// 初回Clear報酬を見せるときだけ、発光（Playerの消失の準備）以降を遅らせ、取得の発光・星を消失より先に見せる。
	// 報酬なし・見た目未設定のClearでは従来と同じ時刻のまま。
	const bool bRewardCoin = ShouldPlayRewardCoin();
	if (!FirstClearRewardCoinId.IsNone() && !bRewardCoin)
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] %s: RewardCoin.CoinClass が未設定のため、初回Clear報酬 %s の降下演出を省きます（報酬は付与済み）。"),
			*GetName(), *FirstClearRewardCoinId.ToString());
	const float Delay = bRewardCoin ? RewardCoin.FollowingStepsDelay : 0.f;

	TArray<FBoarPresentationStep> PresentationSteps = {
		// クリアが確定した瞬間に勝利カメラへ切り替え、ステージBGMを下げる。
		{ TEXT("VictoryShot"), 0.f, [this] { BeginVictoryShot(); StopStageBGM(Timeline.StageBGMFadeOutTime); } },
		{ TEXT("VictoryPose"), T.VictoryPoseTime, [this] { PlayVictoryMontage(); PlayPresentationBGM(VictoryJingle); } },
		{ TEXT("VictoryJumpSound"), T.VictoryJumpSoundTime, [this] { PlayPresentationSound(VictoryJumpSound); } },
		{ TEXT("StarBurst"), T.StarBurstTime, [this] { SpawnStarBurst(); } },
		// 調整で降下が発光に間に合わなくても、Playerが消える前に取得を見せる。
		{ TEXT("Glow"), T.GlowTime + Delay, [this] { CollectRewardCoin(); BeginGlow(Timeline.GlowRampDuration); } },
		{ TEXT("Dissolve"), T.DissolveTime + Delay, [this] { BeginDissolve(Timeline.DissolveDuration); } },
		{ TEXT("CameraRetreat"), T.CameraRetreatTime + Delay,
			[this] { BeginCameraRetreat(Timeline.CameraRetreatDuration, Timeline.ParticleFadeDuration); } },
		{ TEXT("ScreenFadeOut"), T.ScreenFadeOutTime + Delay, [this] { BeginScreenFadeOut(Timeline.ScreenFadeOutDuration); } },
		{ TEXT("Finish"), T.FinishTime + Delay, [this] { FinishPresentation(); } },
	};

	if (bRewardCoin)
		PresentationSteps.Add({ TEXT("RewardCoinDrop"), RewardCoin.AppearTime, [this] { BeginRewardCoinDrop(); } });

	return PresentationSteps;
}

bool AStageClearPresentationDirector::ShouldPlayRewardCoin() const
{
	return !FirstClearRewardCoinId.IsNone() && RewardCoin.CoinClass != nullptr;
}

bool AStageClearPresentationDirector::GetRewardCoinTarget(FVector& OutTarget) const
{
	const ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!IsValid(Player))
		return false;

	// 勝利モーションで動く部位へ合わせる場合はSocket、無ければ体の中心。毎フレーム求め、モーション中の位置変化に付いて行く。
	const USkeletalMeshComponent* Mesh = Player->GetMesh();
	const bool bUseSocket = !RewardCoin.TargetSocket.IsNone() && Mesh && Mesh->DoesSocketExist(RewardCoin.TargetSocket);
	OutTarget = (bUseSocket ? Mesh->GetSocketLocation(RewardCoin.TargetSocket) : Player->GetActorLocation()) + RewardCoin.TargetOffset;
	return true;
}

void AStageClearPresentationDirector::BeginRewardCoinDrop()
{
	// 消失が始まってからは出さない（取得を見せられないため）。二重開始もしない。
	if (!ShouldPlayRewardCoin() || IsValid(RewardCoinActor) || bRewardCoinCollected || bGlowing || bDissolving)
		return;

	FVector Target;
	UWorld* World = GetWorld();
	if (!World || !GetRewardCoinTarget(Target))
		return;

	// 開始位置は勝利カメラから見た向き（画面の上・右・手前）で決め、画面内で出現から取得まで見えるようにする。
	RewardCoinStart = FStageClearPresentationCurves::GetRewardCoinStart(Target, CameraDirection, RewardCoin.StartOffset,
		RewardCoinSwayAxis);
	const FTransform Spawn(FRotator(0.f, CameraDirection.Rotation().Yaw, 0.f), RewardCoinStart,
		FVector(StageClearPresentation::RewardCoinMinScale));

	ASpecialCoin* Coin = World->SpawnActorDeferred<ASpecialCoin>(RewardCoin.CoinClass, Spawn, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Coin)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] 初回Clear報酬コインを生成できないため、降下演出を省きます（報酬は付与済み）。"));
		return;
	}

	// 見た目だけのコイン。取得判定・保存済みによる非表示・Runへの記録は行わない（付与はGameModeがClear確定時に済ませている）。
	Coin->SpecialCoinId = FirstClearRewardCoinId;
	Coin->InitializePresentationOnly();
	Coin->FinishSpawning(Spawn);
	if (!IsValid(Coin))
		return;

	// 回転・浮遊は既存の演出Componentに任せ、降下中の値だけ置き換える。取得の発光・星・SEも同じComponentが再生する。
	if (USpecialCoinPresentationComponent* Visual = Coin->FindComponentByClass<USpecialCoinPresentationComponent>())
		Visual->IdleMotion = RewardCoin.DropMotion;

	RewardCoinActor = Coin;
	RewardCoinAge = 0.f;
	bRewardCoinDropping = true;
	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 初回Clear報酬 %s の降下演出を開始しました。"), *FirstClearRewardCoinId.ToString());
}

void AStageClearPresentationDirector::UpdateRewardCoin(float Dt)
{
	if (!IsValid(RewardCoinActor))
		return;

	FVector Target;
	const bool bHasTarget = GetRewardCoinTarget(Target);

	if (bRewardCoinDropping)
	{
		RewardCoinAge += Dt;
		const float T = RewardCoinAge / FMath::Max(StageClearPresentation::MinRewardCoinDropDuration, RewardCoin.DropDuration);
		if (bHasTarget)
		{
			const float Progress = FStageClearPresentationCurves::EvaluateRewardCoinDrop(T, RewardCoin.DropCurve, RewardCoin.DropEaseExponent);
			RewardCoinActor->SetActorLocation(FStageClearPresentationCurves::GetRewardCoinLocation(
				RewardCoinStart, Target, RewardCoinSwayAxis, T, Progress, RewardCoin.SwayAmplitude));
		}

		const float Scale = FStageClearPresentationCurves::GetRewardCoinAppearScale(RewardCoinAge, RewardCoin.AppearScaleDuration);
		RewardCoinActor->SetActorScale3D(FVector(FMath::Max(StageClearPresentation::RewardCoinMinScale, Scale)));

		if (T >= 1.f)
			CollectRewardCoin();
		return;
	}

	// 取得演出（上昇・縮小）はPlayerに付いて行き、演出Componentが非表示にしたら破棄する。
	if (bHasTarget)
		RewardCoinActor->SetActorLocation(Target);

	if (RewardCoinActor->IsHidden())
		DestroyRewardCoin();
}

void AStageClearPresentationDirector::CollectRewardCoin()
{
	if (!bRewardCoinDropping)
		return;

	bRewardCoinDropping = false;
	bRewardCoinCollected = true;
	if (!IsValid(RewardCoinActor))
		return;

	FVector Target;
	if (GetRewardCoinTarget(Target))
		RewardCoinActor->SetActorLocation(Target);

	RewardCoinActor->SetActorScale3D(FVector::OneVector);
	// 通常の取得と同じ発光・星・SE。付与・保存はしない（演出の完了も付与の条件にしない）。
	RewardCoinActor->PlayPresentationCollect();
}

void AStageClearPresentationDirector::DestroyRewardCoin()
{
	bRewardCoinDropping = false;
	if (IsValid(RewardCoinActor))
		RewardCoinActor->Destroy();

	RewardCoinActor = nullptr;
}

void AStageClearPresentationDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// 中断やLevel遷移でも、演出Actorの外にある対象メッシュとControllerの表示状態を復元する。
	// 報酬コイン（別Actor）も残さない。コインの星・Timer・購読はコイン側のEndPlayで解除される。
	DestroyRewardCoin();
	RestoreVisuals();
	RestoreCamera();
	Super::EndPlay(Reason);
}

void AStageClearPresentationDirector::CollectMeshes()
{
	HiddenMeshes.Reset();

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player)
		return;

	// 網などの装備はMesh Socketへ子Actorとしてアタッチされています。孫Actorまで辿り、網だけ残らないようにします。
	TArray<AActor*> Actors = {Player};
	for (int32 I = 0; I < Actors.Num(); ++I)
	{
		TArray<AActor*> Attached;
		Actors[I]->GetAttachedActors(Attached, false);

		for (AActor* A : Attached)
		{
			Actors.AddUnique(A);
		}
	}

	for (AActor* A : Actors)
	{
		TArray<UMeshComponent*> Meshes;
		A->GetComponents<UMeshComponent>(Meshes);

		for (UMeshComponent* Mesh : Meshes)
		{
			const bool bSupportedMesh = Cast<USkeletalMeshComponent>(Mesh) || Cast<UStaticMeshComponent>(Mesh);
			if (!Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame || !bSupportedMesh)
				continue;

			FStageClearHiddenMesh Entry;
			Entry.Source = Mesh;
			Entry.bOriginalVisible = Mesh->IsVisible();
			Entry.bOriginalHiddenInGame = Mesh->bHiddenInGame;
			Entry.OriginalOverlay = Mesh->GetOverlayMaterial();
			HiddenMeshes.Add(Entry);
		}
	}
}

void AStageClearPresentationDirector::BeginVictoryShot()
{
	using namespace StageClearPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	APlayerController* PC = GetPresentationController();
	if (bVictoryShot || !Player || !PC)
		return;

	bVictoryShot = true;
	SetPlayerHUDHidden(true);
	CollectMeshes();
	MeshOriginalRelativeLocation = Player->GetMesh()->GetRelativeLocation();

	// 消失地点は開始時に固定し、以後プレイヤーやボーンの動きに追従させません。
	const float HalfHeight = Player->GetCapsuleComponent()
		? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: DefaultCapsuleHalfHeight;

	VictoryFocusPoint = Player->GetActorLocation() - FVector(0, 0, HalfHeight) + VictoryFocusOffset;

	// ---- 遮蔽物の少ない向きを選び、カメラが壁へめり込まないようにします ----
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StageClearCamera), false, Player);
	TArray<AActor*> Ignored;
	Player->GetAttachedActors(Ignored, true);
	Params.AddIgnoredActors(Ignored);

	const FVector Forward = Player->GetActorForwardVector().GetSafeNormal2D();

	// 斜め前の片側→反対側→それぞれさらに外側→真正面の順に試す。
	const TStaticArray<float, FStageClearPresentationCurves::CameraCandidateCount> Candidates =
		FStageClearPresentationCurves::GetCameraYawCandidates(CameraYawOffset);

	float BestFraction = -1.f;
	float BestScore = -1.f;
	const FVector CurrentCamera = PC->PlayerCameraManager
		? PC->PlayerCameraManager->GetCameraLocation()
		: VictoryFocusPoint;

	// 檻の壁は通常カメラが吸い付かないようCameraチャンネルを無視しているため、Sweepでは分からない。
	// 檻の当たり判定の範囲（Probe半径だけ広げた箱）を別に集め、カメラが檻の中や檻越しにならないようにする。
	CameraBlockerBoxes.Reset();
	for (TActorIterator<ACage> It(GetWorld()); It; ++It)
	{
		const FBox Box = It->GetComponentsBoundingBox(false);
		if (Box.IsValid)
		{
			CameraBlockerBoxes.Add(Box.ExpandBy(CameraProbeRadius));
		}
	}

	for (float Yaw : Candidates)
	{
		const FVector Dir = Forward.RotateAngleAxis(Yaw, FVector::UpVector);
		const FVector Target = VictoryFocusPoint
			+ Dir * (CameraDistance + RetreatDistance)
			+ FVector(0, 0, CameraHeight + RetreatHeight);

		FHitResult Hit;
		const bool bSweepHit = GetWorld()->SweepSingleByChannel(Hit, VictoryFocusPoint, Target, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(CameraProbeRadius), Params);
		const float Fraction = FMath::Min(bSweepHit ? Hit.Time : 1.f,
			FStageClearPresentationCurves::GetBoxBlockFraction(CameraBlockerBoxes, VictoryFocusPoint, Target));
		const bool bHit = Fraction < 1.f;

		// 現在のカメラから開始位置まで回り込む円弧が通るかも評価します（檻・木・壁を突き抜けないように）。
		const FVector Start = VictoryFocusPoint + Dir * CameraDistance + FVector(0, 0, CameraHeight);
		const bool bBlendBlocked = IsApproachPathBlocked(CurrentCamera, Start, Params);

		const float StartFraction = (Start - VictoryFocusPoint).Size() / FMath::Max((Target - VictoryFocusPoint).Size(), UE_KINDA_SMALL_NUMBER);
		const float Score = FStageClearPresentationCurves::ScoreCameraCandidate(Fraction, bBlendBlocked, StartFraction);
		if (FStageClearPresentationCurves::IsBetterCameraScore(Score, BestScore))
		{
			BestScore = Score;
			BestFraction = Fraction;
			CameraDirection = Dir;
		}

		// 完全に通る向きが見つかったら、それ以上は探さない。
		if (!bHit && !bBlendBlocked)
			break;
	}

	// 最終位置まで通らない場合は、通れる距離だけ後退します（近距離側は維持）。
	const float Scale = FStageClearPresentationCurves::GetRetreatScale(
		CameraDistance, CameraHeight, RetreatDistance, RetreatHeight, BestFraction);
	MaxRetreatDistance = RetreatDistance * Scale;
	MaxRetreatHeight = RetreatHeight * Scale;

	// ---- 勝利カメラを通常カメラと同じ位置・向き・FOVで生成し、そこから開始位置へ回り込む ----
	// PCMのViewTarget Blendは位置を直線補間するため、背後から正面へ回るとプレイヤーの横をかすめて画面が顔で埋まる。
	// 勝利カメラ自身を通常カメラの位置へ置いてカットで切り替え（見た目は連続）、以後の移動はUpdateApproachが円弧で行う。
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FVector CameraStart = ComputeCameraLocation(0.f);
	const FRotator CurrentRotation = PC->PlayerCameraManager
		? PC->PlayerCameraManager->GetCameraRotation()
		: (VictoryFocusPoint - CurrentCamera).Rotation();

	Approach.FocusPoint = VictoryFocusPoint;
	Approach.StartOffset = CurrentCamera - VictoryFocusPoint;
	Approach.EndOffset = CameraStart - VictoryFocusPoint;
	ApproachStartRotation = CurrentRotation.Quaternion();
	ApproachStartFOV = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : VictoryFOV;
	ApproachAge = 0.f;

	VictoryCamera = GetWorld()->SpawnActor<ACameraActor>(CurrentCamera, CurrentRotation, SpawnParams);
	if (VictoryCamera)
	{
		VictoryCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
		VictoryCamera->GetCameraComponent()->SetFieldOfView(ApproachStartFOV);
		OriginalViewTarget = PC->GetViewTarget();

		// ACFはViewTargetに関係なく上に乗るため、勝利カメラを外部ViewTargetとして登録し、ACFの通常カメラで上書きさせない。
		// 復帰はRestoreCameraのカットで行う（ACFは裏で評価を続けているため、最新の構図から再開する）。
		if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(PC))
		{
			Cameras->AddExternalViewTarget(VictoryCamera, this);
		}

		PC->SetViewTarget(VictoryCamera);
		bApproaching = true;
		UpdateApproach(0.f);
	}

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 勝利演出開始 Focus=%s RetreatScale=%.2f"), *VictoryFocusPoint.ToString(), Scale);
}

FVector AStageClearPresentationDirector::ComputeCameraLocation(float A) const
{
	FStageClearCameraLayout Layout;
	Layout.FocusPoint = VictoryFocusPoint;
	Layout.Direction = CameraDirection;
	Layout.Distance = CameraDistance;
	Layout.Height = CameraHeight;
	Layout.RetreatDistance = MaxRetreatDistance;
	Layout.RetreatHeight = MaxRetreatHeight;
	return FStageClearPresentationCurves::GetCameraLocation(Layout, A);
}

float AStageClearPresentationDirector::EvaluateRetreat(float T) const
{
	return FStageClearPresentationCurves::EvaluateRetreat(T, RetreatCurve, RetreatEaseExponent);
}

void AStageClearPresentationDirector::UpdateCamera(float A)
{
	if (!VictoryCamera)
		return;

	const FVector Location = ComputeCameraLocation(A);
	VictoryCamera->SetActorLocationAndRotation(Location, (VictoryFocusPoint - Location).Rotation());
	VictoryCamera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(VictoryFOV, RetreatEndFOV, A));
}

bool AStageClearPresentationDirector::IsApproachPathBlocked(const FVector& Start, const FVector& End,
	const FCollisionQueryParams& Params) const
{
	using namespace StageClearPresentation;

	FStageClearCameraApproach Path;
	Path.FocusPoint = VictoryFocusPoint;
	Path.StartOffset = Start - VictoryFocusPoint;
	Path.EndOffset = End - VictoryFocusPoint;

	// 円弧を折れ線で近似して区間ごとにSweepする（どこか1区間でも当たれば塞がれているとみなす）。
	FVector Previous = Start;
	for (int32 I = 1; I <= ApproachPathSegments; ++I)
	{
		const FVector Next = FStageClearPresentationCurves::GetApproachLocation(Path, float(I) / ApproachPathSegments);
		if (GetWorld()->SweepTestByChannel(Previous, Next, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(BlendPathProbeRadius), Params)
			|| FStageClearPresentationCurves::GetBoxBlockFraction(CameraBlockerBoxes, Previous, Next) < 1.f)
			return true;

		Previous = Next;
	}

	return false;
}

void AStageClearPresentationDirector::UpdateApproach(float Dt)
{
	if (!VictoryCamera)
	{
		bApproaching = false;
		return;
	}

	ApproachAge += Dt;
	const float T = CameraBlendTime > 0.f ? ApproachAge / CameraBlendTime : 1.f;
	const float Alpha = FStageClearPresentationCurves::EvaluateApproach(T, CameraApproachEaseExponent);

	// 見る点を「開始時の通常カメラが見ていた点（注視点と同じ距離）」から注視点へ寄せ、毎フレームその点を向く。
	// 向き（Rotation）同士の補間だと、円弧で横へ回る間にプレイヤーが画面の端へ外れるため。到着時には注視点を正確に向く。
	const FVector Location = FStageClearPresentationCurves::GetApproachLocation(Approach, Alpha);
	const FVector StartCamera = Approach.FocusPoint + Approach.StartOffset;
	const FVector StartTarget = StartCamera + ApproachStartRotation.GetForwardVector() * Approach.StartOffset.Size();
	const FVector Target = FMath::Lerp(StartTarget, VictoryFocusPoint, Alpha);
	VictoryCamera->SetActorLocationAndRotation(Location, (Target - Location).Rotation());
	VictoryCamera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(ApproachStartFOV, VictoryFOV, Alpha));

	if (T >= 1.f)
	{
		bApproaching = false;
	}
}

void AStageClearPresentationDirector::PlayVictoryMontage()
{
	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player || bMontagePlaying || bFallbackJump)
		return;

	MontageAge = 0.f;
	UAnimInstance* Anim = Player->GetMesh()->GetAnimInstance();
	const float Length = (Anim && VictoryMontage) ? Anim->Montage_Play(VictoryMontage, MontagePlayRate) : 0.f;
	bMontagePlaying = Length > 0.f;
	bFallbackJump = !bMontagePlaying;

	ShowBanner();

	if (bFallbackJump)
	{
		UE_LOG(LogREBoarGetch, Warning, TEXT("[StageClear] 勝利Montageが使えないため、代替のジャンプを使います。"));
	}
}

void AStageClearPresentationDirector::UpdateMontage()
{
	using namespace StageClearPresentation;

	ABoarPlayerCharacter* Player = GetPresentationPlayer();
	if (!Player)
		return;

	if (bMontagePlaying && !bSingleNodePlayback && bAllowSingleNodeFallback
		&& ++MontageCheckFrames == FPresentationMontage::SlotCheckFrame)
	{
		// Slotが現在のAnimGraph経路に無いとMontageは見た目に反映されません。その場合は同じアニメをSingle Nodeで再生します。
		if (UAnimSequenceBase* Sequence = FPresentationMontage::SwitchToSingleNodeIfSlotInactive(
			*Player->GetMesh(), *VictoryMontage, VictoryAnimation.Get(), MontagePlayRate))
		{
			bSingleNodePlayback = true;
			bMontageHeld = true; // 非ループのSingle Nodeは最終フレームで停止し、掲げた姿勢を保持します。

			UE_LOG(LogREBoarGetch, Log,
				TEXT("[StageClear] Slot '%s' がAnimGraphで有効ではないため、%s を単体ノードとして再生します。"),
				*FPresentationMontage::GetSlotName(*VictoryMontage).ToString(), *GetNameSafe(Sequence));
		}
	}

	if (bMontagePlaying && !bMontageHeld)
	{
		// 最終ポーズ（網を掲げた姿勢）で止め、消失が終わるまで通常AnimBPへ戻しません。
		UAnimInstance* Anim = Player->GetMesh()->GetAnimInstance();
		const float HoldAt = FStageClearPresentationCurves::GetMontageHoldPosition(
			VictoryMontage->GetPlayLength(), VictoryMontage->BlendOut.GetBlendTime());

		if (Anim && Anim->Montage_IsPlaying(VictoryMontage) && Anim->Montage_GetPosition(VictoryMontage) >= HoldAt)
		{
			Anim->Montage_Pause(VictoryMontage);
			bMontageHeld = true;
		}
	}

	if (bFallbackJump)
	{
		// Montageが無いときは、Meshを上下させるだけの小さなジャンプで代用する。
		const float H = FStageClearPresentationCurves::GetFallbackJumpHeight(MontageAge, FallbackJumpDelay, FallbackJumpHeight);
		Player->GetMesh()->SetRelativeLocation(MeshOriginalRelativeLocation + FVector(0, 0, H));
	}
}

void AStageClearPresentationDirector::SpawnStarBurst()
{
	using namespace StageClearPresentation;

	if (!StarVFX)
		return;

	// 網Meshの上端（掲げた先端）から放ちます。網が無い場合は頭上を使います。
	FVector Origin = VictoryFocusPoint + FVector(0, 0, StarFallbackHeight);

	if (ABoarPlayerCharacter* Player = GetPresentationPlayer())
	{
		float BestZ = -BIG_NUMBER;

		for (const FStageClearHiddenMesh& M : HiddenMeshes)
		{
			// Player本体以外（装備）のMeshのうち、一番高い上端を探す。
			if (!M.Source.IsValid() || M.Source->GetOwner() == Player)
				continue;

			const FBoxSphereBounds B = M.Source->Bounds;
			if (B.Origin.Z + B.BoxExtent.Z > BestZ)
			{
				BestZ = B.Origin.Z + B.BoxExtent.Z;
				Origin = FVector(B.Origin.X, B.Origin.Y, BestZ);
			}
		}
	}

	Origin += StarOffset;

	for (int32 I = 0; I < StarColors.Num(); ++I)
	{
		UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, StarVFX, Origin, FRotator(0, StarYawStep * I, 0), FVector(StarScale), true, true, ENCPoolMethod::None, true);
		if (!C)
			continue;

		C->SetVariableLinearColor(TEXT("User.Color"), StarColors[I]);
		C->SetVariableFloat(TEXT("User.Seed"), float(I));
		StarComponents.Add(C);
	}
}

void AStageClearPresentationDirector::BeginGlow(float RampDuration)
{
	using namespace StageClearPresentation;

	const bool bShared = UsesSharedTransfer();
	if (bGlowing || (!bShared && !GlowMaterial))
		return;

	bGlowing = true;
	GlowAge = 0.f;
	GlowRamp = FMath::Max(MinRampDuration, RampDuration);

	if (bShared)
	{
		// 転送の共通演出：発光の間がエネルギー収束で、分解の開始（GlowRamp秒後）がフラッシュになる。
		ComputeDissolveBounds();
		SpawnSharedTransferVFX(GlowRamp);
		ApplySharedOverlay();
		return;
	}

	GlowMID = UMaterialInstanceDynamic::Create(GlowMaterial, this);
	GlowMID->SetVectorParameterValue(TEXT("GlowColor"), DataColor);
	GlowMID->SetScalarParameterValue(TEXT("GlowAmount"), FStageClearPresentationCurves::GetGlowAmount(0.f, GlowRamp));

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (auto* Mesh = Cast<UMeshComponent>(M.Source.Get()))
		{
			Mesh->SetOverlayMaterial(GlowMID);
		}
	}
}

bool AStageClearPresentationDirector::UsesSharedTransfer() const
{
	return TransferProfile != nullptr;
}

FBox AStageClearPresentationDirector::ComputeDissolveBounds()
{
	using namespace StageClearPresentation;

	// 分解する範囲（Playerと装備のBoundsの合計）。
	FBox Box(ForceInit);

	for (const FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (M.Source.IsValid())
		{
			Box += M.Source->Bounds.GetBox();
		}
	}

	if (!Box.IsValid)
	{
		Box = FBox(VictoryFocusPoint - DissolveFallbackMin, VictoryFocusPoint + DissolveFallbackMax);
	}

	DissolveMinZ = Box.Min.Z;
	DissolveHeight = FMath::Max(1.f, Box.Max.Z - Box.Min.Z);
	return Box;
}

void AStageClearPresentationDirector::SpawnSharedTransferVFX(float GatherDuration)
{
	using namespace StageClearPresentation;

	if (!TransferProfile || !TransferProfile->TransferVFX || IsValid(TransferComponent))
		return;

	const ABoarPlayerCharacter* Player = GetPresentationPlayer();
	const UCapsuleComponent* Capsule = Player ? Player->GetCapsuleComponent() : nullptr;
	const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : DefaultCapsuleRadius;
	const FBoarPlayerTransferDeparture& D = TransferProfile->Departure;

	// 終了はDestroyParticlesで決めるため、自動破棄・Poolは使わない（中断時に確実に消せるように）。
	const FVector Foot(VictoryFocusPoint.X, VictoryFocusPoint.Y, DissolveMinZ + TransferProfile->VFXLift);
	TransferComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TransferProfile->TransferVFX, Foot, FRotator::ZeroRotator,
		FVector::OneVector, false, false, ENCPoolMethod::None, true);
	if (!TransferComponent)
		return;

	// 収束の終わり（GatherDuration）で輪郭のスキャンが下り始め、データの塊が弾ける瞬間をフラッシュにする。残留はその後VFXTailDuration秒続く。
	TransferProfile->ApplyColors(*TransferComponent);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::Radius, Radius * TransferProfile->VFXScale);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::Height, DissolveHeight * TransferProfile->VFXScale);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::TailDuration, TransferProfile->VFXTailDuration);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::ScanDuration, D.ScanDuration);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::FlashScale, D.FlashScale);
	TransferComponent->SetVariableInt(BoarPlayerTransferParam::SparkCount, D.SparkCount);
	TransferComponent->SetVariableInt(BoarPlayerTransferParam::MoteCount, D.MoteCount);
	SetSharedTransferTimes(GatherDuration);
	TransferComponent->Activate(true);
}

void AStageClearPresentationDirector::SetSharedTransferTimes(float ScanStart)
{
	if (!IsValid(TransferComponent) || !TransferProfile)
		return;

	const FBoarPlayerTransferDeparture& D = TransferProfile->Departure;
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::FormTime, ScanStart);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::ScanTime, ScanStart);
	TransferComponent->SetVariableFloat(BoarPlayerTransferParam::FlashTime, ScanStart + D.GetTotalDuration());
}

void AStageClearPresentationDirector::ApplySharedOverlay()
{
	if (GlowMID || !TransferProfile || !TransferProfile->GlowMaterial)
		return;

	// スキャンを終えた状態（全身が発光側）から始め、発光の強さだけを収束に合わせて上げる。
	GlowMID = UMaterialInstanceDynamic::Create(TransferProfile->GlowMaterial, this);
	GlowMID->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, TransferProfile->CoreColor);
	GlowMID->SetVectorParameterValue(BoarPlayerTransferParam::GridColor, TransferProfile->Color);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, DissolveMinZ);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, DissolveHeight);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, 1.f);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanReverse, 0.f);
	GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, FStageClearPresentationCurves::GetGlowAmount(0.f, GlowRamp));

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (auto* Mesh = Cast<UMeshComponent>(M.Source.Get()))
		{
			Mesh->SetOverlayMaterial(GlowMID);
		}
	}
}

void AStageClearPresentationDirector::CreateDataProxies(UMaterialInterface* Material)
{
	if (!Material)
		return;

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		UMeshComponent* Source = Cast<UMeshComponent>(M.Source.Get());
		if (!Source || IsValid(M.DataProxy))
			continue;

		// 元Mesh・元Materialは変更せず、同じ姿勢の一時Proxyへ Material を掛けます。
		UMeshComponent* Proxy = nullptr;

		if (auto* Skel = Cast<USkeletalMeshComponent>(Source); Skel && Skel->GetSkeletalMeshAsset())
		{
			auto* P = NewObject<USkeletalMeshComponent>(Source->GetOwner(), NAME_None, RF_Transient);
			P->SetSkeletalMeshAsset(Skel->GetSkeletalMeshAsset());
			P->SetLeaderPoseComponent(Skel);
			Proxy = P;
		}
		else if (auto* Static = Cast<UStaticMeshComponent>(Source); Static && Static->GetStaticMesh())
		{
			auto* P = NewObject<UStaticMeshComponent>(Source->GetOwner(), NAME_None, RF_Transient);
			P->SetStaticMesh(Static->GetStaticMesh());
			Proxy = P;
		}

		if (!Proxy)
			continue;

		Proxy->SetMobility(EComponentMobility::Movable);
		Proxy->SetupAttachment(Source->GetAttachParent(), Source->GetAttachSocketName());
		Proxy->SetRelativeTransform(Source->GetRelativeTransform());
		Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Proxy->SetGenerateOverlapEvents(false);
		Proxy->SetCanEverAffectNavigation(false);
		Proxy->SetCastShadow(false);

		for (int32 Slot = 0; Slot < FMath::Max(1, Source->GetNumMaterials()); ++Slot)
		{
			Proxy->SetMaterial(Slot, Material);
		}

		Proxy->RegisterComponent();

		if (!Source->GetAttachParent())
		{
			Proxy->SetWorldTransform(Source->GetComponentTransform());
		}

		M.DataProxy = Proxy;
	}
}

void AStageClearPresentationDirector::BeginDissolve(float Duration)
{
	using namespace StageClearPresentation;

	if (bDissolving)
		return;

	bDissolving = true;
	DissolveAge = 0.f;
	// 転送の共通演出では、長さは DA_PlayerTransfer の Departure（スキャン・潰れ・圧縮）で決まる。
	DissolveDuration = FMath::Max(MinDissolveDuration, UsesSharedTransfer() ? TransferProfile->Departure.GetTotalDuration() : Duration);

	const FBox Box = ComputeDissolveBounds();

	if (UsesSharedTransfer())
	{
		// 発光（収束）を経ずに呼ばれた場合は、フラッシュから始める。
		if (!IsValid(TransferComponent))
		{
			SpawnSharedTransferVFX(0.f);
		}
		else
		{
			// 収束が予定（GlowRamp）より長く・短くなっても、スキャンとフラッシュを実際の分解開始に合わせる。
			SetSharedTransferTimes(GlowAge);
		}

		// 頭から足元へスキャン線が下り、通った所からグリッドの輪郭へ変わる（線より上がグリッド）。
		ApplySharedOverlay();
		if (GlowMID)
		{
			GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanReverse, 1.f);
			GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, 0.f);
			GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);
		}
		return;
	}

	if (DataMaterial)
	{
		DataMID = UMaterialInstanceDynamic::Create(DataMaterial, this);
		DataMID->SetVectorParameterValue(TEXT("GlowColor"), DataColor);
		DataMID->SetScalarParameterValue(TEXT("CaptureMinZ"), DissolveMinZ);
		DataMID->SetScalarParameterValue(TEXT("CaptureHeight"), DissolveHeight);
		DataMID->SetScalarParameterValue(TEXT("DissolveProgress"), 0.f);
		CreateDataProxies(DataMID);
	}

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (auto* Source = Cast<UMeshComponent>(M.Source.Get()))
		{
			Source->SetOverlayMaterial(M.OriginalOverlay);
			Source->SetVisibility(false, false);
		}
	}

	// データ粒子：Niagaraが生成・上昇・出現順（スキャン線の高さ順）を担当する。
	// C++は発生範囲（Player/網のBounds）・分解時間・色を渡し、実時間の経過をDesiredAgeで指定する。
	if (DataFragmentVFX && !IsValid(FragmentComponent))
	{
		FragmentComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, DataFragmentVFX, Box.GetCenter(), FRotator::ZeroRotator, FVector::OneVector, false, false);
		if (FragmentComponent)
		{
			FragmentComponent->SetVariableVec3(TEXT("User.SpawnSize"), Box.GetSize());
			FragmentComponent->SetVariableFloat(TEXT("User.DissolveDuration"), DissolveDuration);
			FragmentComponent->SetVariableLinearColor(TEXT("User.Color"), DataColor);
			FragmentComponent->SetVariableFloat(TEXT("User.Fade"), 1.f);
			FragmentComponent->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
			FragmentComponent->SetCanRenderWhileSeeking(true);
			FragmentComponent->Activate(true);
		}
	}

	if (TransferVFX)
	{
		const FVector TransferLocation(VictoryFocusPoint.X, VictoryFocusPoint.Y, DissolveMinZ + TransferVFXLift);
		TransferComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, TransferVFX, TransferLocation, FRotator::ZeroRotator, FVector(TransferVFXScale),
			true, true, ENCPoolMethod::None, true);
		if (TransferComponent)
		{
			TransferComponent->SetVariableLinearColor(TEXT("User.Color"),
				FLinearColor(DataColor.R, DataColor.G, DataColor.B, TransferVFXAlpha));
		}
	}
}

void AStageClearPresentationDirector::UpdateSharedDissolve()
{
	const FBoarPlayerTransferDeparture& D = TransferProfile->Departure;

	// 頭から足元へスキャン線が下り、通った所からグリッドの輪郭へ変わる。
	if (DissolveAge < D.ScanDuration)
	{
		if (GlowMID)
			GlowMID->SetScalarParameterValue(BoarPlayerTransferParam::ScanProgress, DissolveAge / D.ScanDuration);
		return;
	}

	// 輪郭が完成した：元Meshを隠し、同じ姿勢のグリッドの輪郭（代理Mesh）へ切り替える。
	if (!bSharedProxiesCreated)
	{
		BeginSharedGridOutline();
	}

	const float SquashAge = DissolveAge - D.GetSquashStart();
	if (SquashAge < 0.f)
		return;

	if (!bSquashStarted)
	{
		BeginSharedSquash();
	}

	// 縦に潰れ（横に膨らむ）、潰れきったら横にも縮んでデータの塊になる。進みはEaseで変換（Backは0～1の外へ出る）。
	SquashRig.SetScale(FBoarDataSquashCurves::Squash(D.Shape, D.Squash, D.Compress, SquashAge));

	// 圧縮が進むほど明るく（データの塊）。
	if (DataMID)
	{
		const float Total = FMath::Max(KINDA_SMALL_NUMBER, D.Squash.Duration + D.Compress.Duration);
		DataMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, FBoarDataSquashCurves::Glow(D.Shape, SquashAge / Total));
	}
}

void AStageClearPresentationDirector::BeginSharedGridOutline()
{
	bSharedProxiesCreated = true;

	if (TransferProfile->HologramMaterial)
	{
		DataMID = UMaterialInstanceDynamic::Create(TransferProfile->HologramMaterial, this);
		DataMID->SetVectorParameterValue(BoarPlayerTransferParam::GlowColor, TransferProfile->Color);
		DataMID->SetScalarParameterValue(BoarPlayerTransferParam::MinZ, DissolveMinZ);
		DataMID->SetScalarParameterValue(BoarPlayerTransferParam::HeightRange, DissolveHeight);
		DataMID->SetScalarParameterValue(BoarPlayerTransferParam::GlowAmount, 1.f);
		DataMID->SetScalarParameterValue(BoarPlayerTransferParam::DissolveProgress, 1.f);
		CreateDataProxies(DataMID);
	}

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (auto* Source = Cast<UMeshComponent>(M.Source.Get()))
		{
			Source->SetOverlayMaterial(M.OriginalOverlay);
			Source->SetVisibility(false, false);
		}
	}
}

void AStageClearPresentationDirector::BeginSharedSquash()
{
	const FBoarPlayerTransferDeparture& D = TransferProfile->Departure;
	const FVector Pivot(VictoryFocusPoint.X, VictoryFocusPoint.Y, DissolveMinZ + DissolveHeight * D.Shape.PivotHeight);
	bSquashStarted = true;

	// 代理Meshをまとめて潰すため、潰れる中心に置いた親へ付け替える（見た目の位置は変えない）。
	TArray<UMeshComponent*> Proxies;
	for (const FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (IsValid(M.DataProxy))
		{
			Proxies.Add(M.DataProxy);
		}
	}
	SquashRig.Attach(Proxies, Pivot);

	// 潰れ始めからデータの塊が弾けて上空へ送られるまでのVFX。終了はDestroyParticlesで決める。
	if (D.CompressVFX && !IsValid(CompressComponent))
	{
		const ABoarPlayerCharacter* Player = GetPresentationPlayer();
		const UCapsuleComponent* Capsule = Player ? Player->GetCapsuleComponent() : nullptr;
		const float Radius = Capsule ? Capsule->GetScaledCapsuleRadius() : StageClearPresentation::DefaultCapsuleRadius;

		CompressComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, D.CompressVFX, Pivot, FRotator::ZeroRotator,
			FVector::OneVector, false, false, ENCPoolMethod::None, true);
		if (CompressComponent)
		{
			TransferProfile->ApplyColors(*CompressComponent);
			CompressComponent->SetVariableFloat(BoarPlayerTransferParam::Radius, Radius * TransferProfile->VFXScale);
			CompressComponent->SetVariableFloat(BoarPlayerTransferParam::Height, DissolveHeight * TransferProfile->VFXScale);
			CompressComponent->SetVariableFloat(BoarPlayerTransferParam::SquashDuration, D.Squash.Duration);
			CompressComponent->SetVariableFloat(BoarPlayerTransferParam::BurstTime, D.Squash.Duration + D.Compress.Duration);
			CompressComponent->SetVariableFloat(BoarPlayerTransferParam::TailDuration, TransferProfile->VFXTailDuration);
			CompressComponent->Activate(true);
		}
	}

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] 輪郭が潰れ始めました（潰れ%.2f秒 %s・圧縮%.2f秒 %s）"),
		D.Squash.Duration, *UEnum::GetDisplayValueAsText(D.Squash.Ease).ToString(),
		D.Compress.Duration, *UEnum::GetDisplayValueAsText(D.Compress.Ease).ToString());
}

void AStageClearPresentationDirector::FinishDissolve()
{
	bDissolveFinished = true;

	// スキャンの途中で打ち切られても（暗転の前倒しなど）、元Meshは消えた状態で終える。
	if (UsesSharedTransfer())
	{
		for (FStageClearHiddenMesh& M : HiddenMeshes)
		{
			if (auto* Source = Cast<UMeshComponent>(M.Source.Get()))
			{
				Source->SetOverlayMaterial(M.OriginalOverlay);
				Source->SetVisibility(false, false);
			}
		}
	}

	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (IsValid(M.DataProxy))
		{
			M.DataProxy->DestroyComponent();
			M.DataProxy = nullptr;
		}
	}

	DestroySquashRoot();

	// 共通演出の残留粒子は消失の後も続ける（後退中の粒子フェードで片付ける）。
	if (IsValid(TransferComponent) && !UsesSharedTransfer())
	{
		TransferComponent->Deactivate();
	}

	UE_LOG(LogREBoarGetch, Log, TEXT("[StageClear] Playerと装備を消しました（%d個のMeshを非表示）"), HiddenMeshes.Num());
}

void AStageClearPresentationDirector::BeginCameraRetreat(float Duration, float InParticleFadeDuration)
{
	using namespace StageClearPresentation;

	if (bRetreating)
		return;

	bRetreating = true;
	bApproaching = false;
	RetreatAge = 0.f;
	RetreatDuration = FMath::Max(MinRetreatDuration, Duration);
	ParticleFadeDuration = FMath::Max(MinParticleFadeDuration, InParticleFadeDuration);
}

void AStageClearPresentationDirector::DestroyParticles()
{
	for (UNiagaraComponent* C : StarComponents)
	{
		if (IsValid(C))
		{
			C->DestroyComponent();
		}
	}

	StarComponents.Reset();

	if (IsValid(FragmentComponent))
	{
		FragmentComponent->DestroyComponent();
	}

	FragmentComponent = nullptr;

	if (IsValid(TransferComponent))
	{
		TransferComponent->DestroyComponent();
	}

	TransferComponent = nullptr;

	if (IsValid(CompressComponent))
	{
		CompressComponent->DestroyComponent();
	}

	CompressComponent = nullptr;
}

void AStageClearPresentationDirector::DestroySquashRoot()
{
	SquashRig.Release();
}

void AStageClearPresentationDirector::BeginScreenFadeOut(float Duration)
{
	HideBanner(BannerFadeOutTime);
	// 暗転の時点で報酬コインが残っていれば片付ける（調整で取得演出が長すぎる場合の保険）。
	DestroyRewardCoin();

	if (bDissolving && !bDissolveFinished)
	{
		FinishDissolve();
	}

	DestroyParticles();

	if (APlayerController* PC = GetPresentationController())
	{
		if (PC->PlayerCameraManager)
		{
			const float FadeDuration = FMath::Max(StageClearPresentation::MinScreenFadeDuration, Duration);
			PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeDuration, FLinearColor::Black, false, true);
		}
	}
}

void AStageClearPresentationDirector::TickPresentation(float Dt)
{
	using namespace StageClearPresentation;

	MontageAge += Dt;

	// ---- 初回Clear報酬コインの降下・取得 ----
	UpdateRewardCoin(Dt);

	// ---- 正面への回り込み（後退が始まったら後退が位置を決める） ----
	if (bApproaching && !bRetreating)
	{
		UpdateApproach(Dt);
	}

	if (bMontagePlaying || bFallbackJump)
	{
		UpdateMontage();
	}

	// ---- 発光（分解が始まるまで） ----
	if (bGlowing && GlowMID && !bDissolving)
	{
		GlowAge += Dt;
		GlowMID->SetScalarParameterValue(TEXT("GlowAmount"), FStageClearPresentationCurves::GetGlowAmount(GlowAge, GlowRamp));
	}

	// ---- 分解 ----
	if (bDissolving)
	{
		DissolveAge += Dt;

		if (!bDissolveFinished)
		{
			if (UsesSharedTransfer())
			{
				UpdateSharedDissolve();
			}
			else if (DataMID)
			{
				const FStageClearDissolveSample Sample = FStageClearPresentationCurves::SampleDissolve(DissolveAge, DissolveDuration);
				DataMID->SetScalarParameterValue(TEXT("DissolveProgress"), Sample.Progress);
				DataMID->SetScalarParameterValue(TEXT("GlowAmount"), Sample.GlowAmount);
			}

			if (DissolveAge >= DissolveDuration)
			{
				FinishDissolve();
				// 転送完了の音は最後まで進んだときだけ鳴らす（暗転での打ち切りはFinishDissolveを直接呼ぶ）。
				PlayPresentationSound(TransferCompleteSound);
			}
		}

		// データ粒子は分解開始からの実時間で進める（個々の粒子の位置・表示はNiagara側）。
		if (IsValid(FragmentComponent))
		{
			FragmentComponent->SetDesiredAge(DissolveAge);
		}
	}

	// ---- カメラの後退と、最後に粒子を薄くする ----
	if (bRetreating)
	{
		RetreatAge += Dt;
		UpdateCamera(EvaluateRetreat(RetreatAge / RetreatDuration));

		const float FadeStart = FStageClearPresentationCurves::GetParticleFadeStart(RetreatDuration, ParticleFadeDuration);
		const float ParticleAlpha = FStageClearPresentationCurves::GetParticleAlpha(RetreatAge, RetreatDuration, ParticleFadeDuration);

		if (IsValid(FragmentComponent))
		{
			FragmentComponent->SetVariableFloat(TEXT("User.Fade"), ParticleAlpha);
		}

		if (RetreatAge >= FadeStart)
		{
			for (int32 I = 0; I < StarComponents.Num(); ++I)
			{
				if (!IsValid(StarComponents[I]))
					continue;

				StarComponents[I]->Deactivate();
				const FLinearColor C = StarColors.IsValidIndex(I) ? StarColors[I] : FLinearColor::White;
				StarComponents[I]->SetVariableLinearColor(TEXT("User.Color"), FLinearColor(C.R, C.G, C.B, ParticleAlpha));
			}
		}
	}
}

void AStageClearPresentationDirector::RestoreVisuals()
{
	for (FStageClearHiddenMesh& M : HiddenMeshes)
	{
		if (IsValid(M.DataProxy))
		{
			M.DataProxy->DestroyComponent();
		}

		if (auto* Mesh = Cast<UMeshComponent>(M.Source.Get()))
		{
			Mesh->SetOverlayMaterial(M.OriginalOverlay);
			Mesh->SetHiddenInGame(M.bOriginalHiddenInGame);
			Mesh->SetVisibility(M.bOriginalVisible, false);
		}
	}

	HiddenMeshes.Reset();
	DestroySquashRoot();

	if (ABoarPlayerCharacter* Player = GetPresentationPlayer())
	{
		if (bFallbackJump)
		{
			Player->GetMesh()->SetRelativeLocation(MeshOriginalRelativeLocation);
		}

		FPresentationMontage::Stop(*Player->GetMesh(), VictoryMontage, bSingleNodePlayback, bMontagePlaying,
			StopMontageBlend);
	}

	DestroyParticles();
	HideBanner(0.f);
}

// 勝利の瞬間に「STAGE CLEAR!」バナーを出します（HUDはBeginVictoryShotで非表示済み）。
void AStageClearPresentationDirector::ShowBanner()
{
	if (BannerWidget || !BannerWidgetClass)
		return;

	if (APlayerController* PC = GetPresentationController())
	{
		BannerWidget = CreateWidget<UBoarStageClearBannerWidget>(PC, BannerWidgetClass);
		if (BannerWidget)
		{
			BannerWidget->AddToViewport(BoarUILayer::Presentation);
		}
	}
}

void AStageClearPresentationDirector::HideBanner(float Duration)
{
	if (!BannerWidget)
		return;

	if (Duration > 0.f)
	{
		BannerWidget->HideBanner(Duration);
	}
	else
	{
		BannerWidget->RemoveFromParent();
	}

	BannerWidget = nullptr;
}

void AStageClearPresentationDirector::RestoreCamera()
{
	if (APlayerController* PC = GetPresentationController())
	{
		if (VictoryCamera && PC->GetViewTarget() == VictoryCamera)
		{
			PC->SetViewTarget(OriginalViewTarget.IsValid() ? OriginalViewTarget.Get() : PC->GetPawn());
		}

		// カットで戻した後に外部ViewTargetの登録を外す（ACFの通常カメラは裏で更新済みなので最新の構図から再開する）。
		if (VictoryCamera)
		{
			if (UACFCameraSubsystem* Cameras = UACFCameraBlueprintLibrary::GetCameraSubsystem(PC))
			{
				Cameras->RemoveExternalViewTarget(VictoryCamera, this);
			}
		}
	}

	if (IsValid(VictoryCamera))
	{
		VictoryCamera->Destroy();
	}

	VictoryCamera = nullptr;
}
