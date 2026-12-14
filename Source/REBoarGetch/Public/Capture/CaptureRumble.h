#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Presentation/Common/BoarEase.h"
#include "CaptureRumble.generated.h"

/** 捕獲成功時のコントローラー振動の調整値。CapturePresentationComponentが所有し、BPのClass Defaultsで調整します。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FCaptureRumbleSettings
{
	GENERATED_BODY()

	/** 捕獲時に振動させるか。OFFでも捕獲判定と他の演出は変わりません。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rumble")
	bool bEnabled = true;

	/** 振動開始時の強さ（0～1）。ここからFadeのEaseに沿って0まで弱めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rumble", meta=(ClampMin="0", ClampMax="1"))
	float Intensity = .7f;

	/** 強さを0まで弱める時間（実時間・秒）とEase。Easeの進みが0→1になるにつれ強さがIntensity→0になります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rumble")
	FBoarTweenSettings Fade = FBoarTweenSettings(.3f, EBoarEase::OutQuad);

	/** 低周波の大きいモーター（重い「ドン」）を振動させるか。左右両方に適用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rumble")
	bool bLargeMotor = true;

	/** 高周波の小さいモーター（細かい「ビリッ」）を振動させるか。左右両方に適用します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rumble")
	bool bSmallMotor = true;

	/** 再生しても何も振動しない設定か（無効・強さ0・時間0・モーター未選択）。 */
	bool IsSilent() const;
};

/** 捕獲振動の強さの決め方。WorldもActorも使いません。 */
struct REBOARGETCH_API FCaptureRumble
{
	/** 開始からAge秒（実時間）の強さ（0～1）。Fade.Duration以降と無音の設定では0です。 */
	static float Sample(const FCaptureRumbleSettings& Settings, float Age);
};

/**
 * 捕獲振動1回分の再生状態。PlayerControllerのDynamic Force Feedbackを1つだけ保持し、毎フレーム強さを更新します。
 * 経過時間は呼び出し側が渡す実時間で進めます。Pauseの扱いと停止のタイミングは所有するComponentが決めます。
 */
class REBOARGETCH_API FCaptureRumblePlayback
{
public:
	/**
	 * 前の振動を止めてから、Settingsの内容で振動を始めます。Settingsは開始時に複製するので、再生中の調整は次の捕獲から反映されます。
	 * 無音の設定・無効なControllerならfalseを返し、何も再生しません。
	 */
	bool Start(APlayerController* Controller, const FCaptureRumbleSettings& Settings);

	/** 経過時間（実時間・秒）を進めて強さを更新します。Fadeを終えたら停止します。再生していなければ何もしません。 */
	void Update(float RealDelta);

	/** 振動を止めます。再生していない・Controllerが破棄済みの場合も安全に呼べます。 */
	void Stop();

	/** 振動を再生中か。 */
	bool IsActive() const { return Handle != 0; }

	/** 再生中のDynamic Force FeedbackのHandle（停止中は0）。 */
	FDynamicForceFeedbackHandle GetHandle() const { return Handle; }

private:
	/** 指定した強さでControllerへ開始・更新を依頼し、返されたHandleを保持します。 */
	void Apply(float Intensity, EDynamicForceFeedbackAction::Type Action);

	/** 振動を出しているController。寿命は延長せず、破棄されたら停止扱いにします。 */
	TWeakObjectPtr<APlayerController> Controller;
	/** 開始時に複製した調整値。 */
	FCaptureRumbleSettings Settings;
	/** Controllerが割り当てたDynamic Force FeedbackのHandle。0なら停止中。 */
	FDynamicForceFeedbackHandle Handle = 0;
	/** 開始からの経過時間（実時間・秒）。 */
	float Age = 0.f;
};
