#include "Presentation/CaptureTimeControl.h"

#include "Boar/BoarBase.h"
#include "Boar/BoarMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"

ECaptureTimePhase FCaptureTimeControl::GetPhase(float SharedAge, const FCaptureTimeControlSettings& Settings)
{
	if (SharedAge < Settings.HitStopDuration)
		return ECaptureTimePhase::HitStop;
	if (SharedAge < Settings.HitStopDuration + Settings.SlowDuration)
		return ECaptureTimePhase::Slow;
	return ECaptureTimePhase::Normal;
}

FCaptureTimeScale FCaptureTimeControl::GetScale(ECaptureTimePhase Phase, const FCaptureTimeControlSettings& Settings)
{
	if (Phase == ECaptureTimePhase::Normal)
		return FCaptureTimeScale();

	const bool bHitStop = Phase == ECaptureTimePhase::HitStop;
	FCaptureTimeScale Scale;
	Scale.AnimRate = FMath::Clamp(bHitStop ? Settings.HitStopAnimRate : Settings.SlowAnimRate, MinRate, 1.f);
	Scale.MoveScale = Settings.bMatchMovementToAnimation
		? Scale.AnimRate
		: FMath::Clamp(bHitStop ? Settings.HitStopMoveScale : Settings.SlowMoveScale, MinRate, 1.f);
	return Scale;
}

void FCaptureLocalSlow::Reset()
{
	Restore();
	SlowedBoars.Reset();
}

// 捕獲地点から半径内の未捕獲Boarを減速対象に加える。捕獲されたBoarは発光・データ化の演出側で扱うため含めない。
void FCaptureLocalSlow::Collect(UWorld* World, const FVector& Center, float Radius)
{
	if (Radius <= 0.f || !World)
		return;

	const float RadiusSquared = FMath::Square(Radius);

	for (TActorIterator<ABoarBase> It(World); It; ++It)
	{
		ABoarBase* Boar = *It;
		if (!IsValid(Boar) || Boar->IsCaptured() || FVector::DistSquared(Boar->GetActorLocation(), Center) > RadiusSquared)
			continue;

		if (SlowedBoars.ContainsByPredicate([Boar](const FSlowedBoar& S) { return S.Boar == Boar; }))
			continue;

		FSlowedBoar Slowed;
		Slowed.Boar = Boar;
		SlowedBoars.Add(Slowed);
	}
}

// アニメーションはMeshのGlobalAnimRateScale、移動はUBoarMovementComponentの移動時間倍率で減速する。
// MaxWalkSpeedは変えないので、ApplyMovementSpeedや攻撃Taskの速度設定・保存と競合せず、毎Tickの再計算でも打ち消されない。
void FCaptureLocalSlow::Apply(const FCaptureTimeScale& Scale)
{
	for (int32 I = SlowedBoars.Num() - 1; I >= 0; --I)
	{
		FSlowedBoar& S = SlowedBoars[I];
		ABoarBase* Boar = S.Boar.Get();
		if (!IsValid(Boar))
		{
			SlowedBoars.RemoveAt(I);
			continue;
		}

		// 演出中に捕獲されたBoarは元の速さへ戻し、以後は捕獲演出だけに任せる。
		if (Boar->IsCaptured())
		{
			RestoreBoar(S);
			SlowedBoars.RemoveAt(I);
			continue;
		}

		// 他の処理が倍率を変えていたら、以後このBoarのアニメーション倍率は触らない。
		if (USkeletalMeshComponent* Mesh = Boar->GetMesh())
		{
			if (const TOptional<float> Rate = S.AnimRate.Apply(Mesh->GlobalAnimRateScale, Scale.AnimRate))
			{
				Mesh->GlobalAnimRateScale = *Rate;
			}
		}

		// 移動時間倍率も同じ扱い（GameOverのヒットストップなど、他の処理が倍率を変えたら以後は触らない）。
		if (auto* Movement = Cast<UBoarMovementComponent>(Boar->GetCharacterMovement()))
		{
			if (const TOptional<float> MoveRate = S.MoveScale.Apply(Movement->GetPresentationTimeScale(), Scale.MoveScale))
			{
				Movement->SetPresentationTimeScale(*MoveRate);
			}
		}
	}
}

// 1体分の復元。自分が設定した値のまま残っている場合だけ戻す（他の処理が変えたアニメーション倍率は上書きしない）。
void FCaptureLocalSlow::RestoreBoar(FSlowedBoar& S)
{
	ABoarBase* Boar = S.Boar.Get();
	USkeletalMeshComponent* Mesh = IsValid(Boar) ? Boar->GetMesh() : nullptr;

	if (Mesh)
	{
		if (const TOptional<float> Original = S.AnimRate.Restore(Mesh->GlobalAnimRateScale))
		{
			Mesh->GlobalAnimRateScale = *Original;
		}
	}
	else
	{
		S.AnimRate.bApplied = false;
	}

	UBoarMovementComponent* Movement = IsValid(Boar) ? Cast<UBoarMovementComponent>(Boar->GetCharacterMovement()) : nullptr;
	if (Movement)
	{
		if (const TOptional<float> Original = S.MoveScale.Restore(Movement->GetPresentationTimeScale()))
		{
			Movement->SetPresentationTimeScale(*Original);
		}
	}
	else
	{
		S.MoveScale.bApplied = false;
	}
}

// 全対象を復元する。対象リストは残すので、Pause解除後は同じBoarへ再び適用できる（次の共有演出の開始時に作り直す）。
void FCaptureLocalSlow::Restore()
{
	for (FSlowedBoar& S : SlowedBoars)
	{
		RestoreBoar(S);
	}
}
