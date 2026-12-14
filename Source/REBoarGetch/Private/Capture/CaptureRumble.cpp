#include "Capture/CaptureRumble.h"

bool FCaptureRumbleSettings::IsSilent() const
{
	return !bEnabled || Intensity <= 0.f || Fade.Duration <= 0.f || (!bLargeMotor && !bSmallMotor);
}

float FCaptureRumble::Sample(const FCaptureRumbleSettings& Settings, float Age)
{
	if (Settings.IsSilent() || Age >= Settings.Fade.Duration)
		return 0.f;

	// Back・Elasticの進みは0～1の外へ出るため、強さがモーターの有効範囲（0～1）を超えないよう丸める。
	const float Progress = Settings.Fade.Evaluate(FMath::Max(0.f, Age));
	return FMath::Clamp(Settings.Intensity * (1.f - Progress), 0.f, 1.f);
}

bool FCaptureRumblePlayback::Start(APlayerController* InController, const FCaptureRumbleSettings& InSettings)
{
	// 連続した捕獲で古いHandleが残らないよう、前の振動を必ず止めてから始める。
	Stop();

	if (!IsValid(InController) || InSettings.IsSilent())
		return false;

	Controller = InController;
	Settings = InSettings;
	Age = 0.f;
	Apply(FCaptureRumble::Sample(Settings, 0.f), EDynamicForceFeedbackAction::Start);
	return IsActive();
}

void FCaptureRumblePlayback::Update(float RealDelta)
{
	if (!IsActive())
		return;

	Age += FMath::Max(0.f, RealDelta);
	if (Age >= Settings.Fade.Duration)
	{
		Stop();
		return;
	}

	Apply(FCaptureRumble::Sample(Settings, Age), EDynamicForceFeedbackAction::Update);
}

void FCaptureRumblePlayback::Stop()
{
	if (APlayerController* PC = Controller.Get(); PC && Handle != 0)
	{
		PC->PlayDynamicForceFeedback(0.f, 0.f, false, false, false, false, EDynamicForceFeedbackAction::Stop, Handle);
	}

	Controller.Reset();
	Handle = 0;
	Age = 0.f;
}

void FCaptureRumblePlayback::Apply(float Intensity, EDynamicForceFeedbackAction::Type Action)
{
	APlayerController* PC = Controller.Get();
	if (!PC)
	{
		// Controllerが先に破棄された場合、Engine側の振動も一緒に消えているので状態だけを戻す。
		Controller.Reset();
		Handle = 0;
		return;
	}

	// 長さは負（停止まで継続）で渡し、終了はこちらの実時間で決める。Engine側の時間はPauseやTime Dilationの影響を受けるため。
	Handle = PC->PlayDynamicForceFeedback(Intensity, -1.f,
		Settings.bLargeMotor, Settings.bSmallMotor, Settings.bLargeMotor, Settings.bSmallMotor, Action, Handle);
}
