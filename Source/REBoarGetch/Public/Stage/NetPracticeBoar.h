#pragma once
#include "CoreMinimal.h"
#include "Boar/BoarBase.h"
#include "NetPracticeBoar.generated.h"
/** 捕獲練習用のダミー。本物の捕獲イベントを使うが、ステージ進行には一切加算しない。 */
UCLASS()
class REBOARGETCH_API ANetPracticeBoar : public ABoarBase
{
 GENERATED_BODY()

public:
 ANetPracticeBoar();
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;

 /** 捕獲後に練習用Boarを再表示するまでの待機時間（秒）。 */
 UPROPERTY(EditAnywhere, Category="Practice",meta=(ClampMin="0.5"))
 float ResetDelay=2.f;

 /** 捕獲を待っている間に頭上へ出す文。プレイ開始時に反映します。 */
 UPROPERTY(EditAnywhere, Category="Practice|Text")
 FText ReadyText=NSLOCTEXT("NetPracticeBoar", "Ready", "NET TARGET");

 /** 捕獲に成功したときに頭上へ出す文。 */
 UPROPERTY(EditAnywhere, Category="Practice|Text")
 FText CapturedText=NSLOCTEXT("NetPracticeBoar", "Captured", "CAPTURE OK");

private:
 UFUNCTION()
 void Captured(AActor* Capturer);

 void ResetDummy();
 /** 練習用Boarの再表示予約を管理するタイマー。 */
 FTimerHandle ResetTimer;

 /** 練習用の捕獲フィードバックを表示するコンポーネント。 */
 UPROPERTY()
 TObjectPtr<class UTextRenderComponent> Feedback;
};
