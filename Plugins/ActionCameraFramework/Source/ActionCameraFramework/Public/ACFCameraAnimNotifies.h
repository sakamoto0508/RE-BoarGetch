#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ACFCameraSequence.h"
#include "ACFCameraAnimNotifies.generated.h"

/**
 * モンタージュの持ち主のフィニッシャー・演出のカメラを操作する Anim Notify: 攻撃側か対象がメッシュの持ち主である全てのカメラの
 * シーケンスの再生（全てのローカルプレイヤー）に Command を送る。ACF はモンタージュを再生も停止もしない。Notify は
 * 「アニメーションがここに来た」と伝えるだけ。
 *
 * よくある使い方: 攻撃のカメラのカットごとに Advance Shot、フィニッシャーの終わりに Finish。
 * アニメーションエディタのプレビューでは何もしない。
 */
UCLASS(meta = (DisplayName = "ACF Camera Sequence Command"))
class ACTIONCAMERAFRAMEWORK_API UAnimNotify_ACFCameraSequence : public UAnimNotify
{
	GENERATED_BODY()

public:
	/** 再生に送る命令。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action Camera")
	EACFCameraSequenceCommand Command = EACFCameraSequenceCommand::AdvanceShot;

	/** Jump To Shot のときだけ使う。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Action Camera", meta = (EditCondition = "Command == EACFCameraSequenceCommand::JumpToShot"))
	FName ShotName;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};

/**
 * Notify State の長さの間、今のカメラのショットを止める（その時間が進まない）。例: 攻撃を可変の時間ためている間。
 * State の終わりに解除する（モンタージュが中断されたときも）。
 */
UCLASS(meta = (DisplayName = "ACF Camera Hold Shot"))
class ACTIONCAMERAFRAMEWORK_API UAnimNotifyState_ACFCameraHoldShot : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("ACF Hold Shot"); }
};
