#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ACFCameraTypes.h"
#include "Effects/ACFCameraEffectTypes.h"
#include "ACFCameraSequence.h"
#include "ACFCameraBlueprintLibrary.generated.h"

class AActor;
class APlayerController;
class UACFCameraPreset;
class UACFCameraSubsystem;

/** PlayerController から ACF のサブシステムを求める、便利なノード。 */
UCLASS()
class ACTIONCAMERAFRAMEWORK_API UACFCameraBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** リモート・ローカルでない PlayerController なら null。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera", meta = (DisplayName = "Get ACF Camera Subsystem"))
	static UACFCameraSubsystem* GetCameraSubsystem(const APlayerController* PlayerController);

	UFUNCTION(BlueprintCallable, Category = "Action Camera", meta = (AutoCreateRefTerm = "Params", DisplayName = "Request Camera For Player"))
	static FACFCameraRequestHandle RequestCamera(APlayerController* PlayerController, UACFCameraPreset* Preset, const FACFCameraRequestParams& Params);

	UFUNCTION(BlueprintCallable, Category = "Action Camera", meta = (DisplayName = "Release Camera For Player"))
	static bool ReleaseCamera(APlayerController* PlayerController, UPARAM(ref) FACFCameraRequestHandle& Handle);

	// --- 戻りのブレンド: Director の既存の戻りブレンドの上の薄い入口 ---------------------------

	/**
	 * PlayerController をゲームプレイの ViewTarget へカットで戻した後、Pose からこのプレイヤーの ACF のカメラへ Blend Time 秒でブレンドする。
	 * ブレンドが始まった（Result = Started）か、ブレンドするものが無かった（Blend Time 0、Result = Cut）ときは true。それ以外は何も
	 * 起きず、Result が理由を伝える（カメラの要求が無い、PCM が ViewTarget をブレンドしている、外部の ViewTarget がまだ画面にある、
	 * 無効な姿勢・時間など）。README「Blueprint からの戻りのブレンド」。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Return Blend", meta = (DisplayName = "Blend ACF Camera From Pose For Player"))
	static bool BlendCameraFromPoseForPlayer(APlayerController* PlayerController, const FACFCameraPose& Pose, float BlendTime, EACFCameraBlendCurve Curve, EACFCameraReturnBlendResult& Result);

	/**
	 * 上と同じものを、最後に描画したフレームの画面（PCM のカメラのキャッシュ）から行う。カットで戻すのと同じフレームで呼ぶ
	 * （例: Pawn への Set View Target の直後）: 自分のカメラの絵は、まだ最後に描画したもの。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Return Blend", meta = (DisplayName = "Blend ACF Camera From Current View For Player"))
	static bool BlendCameraFromCurrentViewForPlayer(APlayerController* PlayerController, float BlendTime, EACFCameraBlendCurve Curve, EACFCameraReturnBlendResult& Result);

	/** 要求を解放する。どのカメラが引き継いでも（下の要求でも UE のカメラでも）戻りブレンドを使う。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Return Blend", meta = (DisplayName = "Release Camera With Return Blend For Player"))
	static bool ReleaseCameraWithReturnBlendForPlayer(APlayerController* PlayerController, UPARAM(ref) FACFCameraRequestHandle& Handle, float BlendTime, EACFCameraBlendCurve Curve);

	UFUNCTION(BlueprintPure, Category = "Action Camera", meta = (DisplayName = "Is Valid (ACF Camera Request Handle)", CompactNodeTitle = "IsValid"))
	static bool IsValidHandle(const FACFCameraRequestHandle& Handle) { return Handle.IsValid(); }

	/** 指定した優先度と（任意の）自動解放の Instigator で、要求のパラメータを作る。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera")
	static FACFCameraRequestParams MakeRequestParams(int32 Priority, UObject* Instigator);

	/** 追従・注視の Actor つきの要求のパラメータ（どちらも null でよい）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera", meta = (DisplayName = "Make Target Request Params"))
	static FACFCameraRequestParams MakeTargetRequestParams(int32 Priority, AActor* FollowTarget, AActor* LookAtTarget, UObject* Instigator);

	/**
	 * Lock-On の要求のパラメータ: Player = Follow Target、LockTarget = Look At Target（Lock-On ノードの対象）。
	 * bReleaseWhenTargetLost なら、ロックした対象が破棄されたときにカメラを解放し（その Blend Out で）、Set ACF Camera Lock-On Target で
	 * 対象を切り替えた後も働き続ける。
	 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Lock-On", meta = (DisplayName = "Make ACF Lock-On Request Params"))
	static FACFCameraRequestParams MakeLockOnRequestParams(int32 Priority, AActor* Player, AActor* LockTarget, bool bReleaseWhenTargetLost = true);

	/** Actor の対象グループのメンバー1つ（Weight = 重要度、Radius = 画面に残す球）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Target Group", meta = (DisplayName = "Make ACF Camera Group Member"))
	static FACFCameraTargetGroupMember MakeTargetGroupMember(AActor* Actor, float Weight = 1.f, float Radius = 60.f, FVector Offset = FVector::ZeroVector);

	// --- どこからでも使えるシーケンス（Anim Notify、Gameplay Ability）: Actor で振り分ける -------------------------

	/**
	 * Actor（Pawn、またはそれが持つ Actor）を操作するローカルプレイヤーのサブシステム。無ければ Actor の World の最初のローカル
	 * プレイヤーのもの。専用サーバーでは null。
	 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Sequence", meta = (DisplayName = "Get ACF Camera Subsystem For Actor"))
	static UACFCameraSubsystem* GetCameraSubsystemForActor(const AActor* Actor);

	/** Attacker のローカルプレイヤーでフィニッシャーを始める（Get ACF Camera Subsystem For Actor を参照）。 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Start ACF Finisher Camera For Actor"))
	static FACFCameraSequenceHandle StartFinisherCameraForActor(AActor* Attacker, UACFCameraSequence* Sequence, AActor* Target, float PlayRate = 1.f);

	/**
	 * 全てのローカルプレイヤーの、攻撃側か対象が Actor である全ての再生に Command を送る。ACF の Anim Notify はメッシュの持ち主で
	 * これを呼ぶので、モンタージュはハンドルを知らなくても「自分の」フィニッシャーのカメラを操作できる。
	 * 受け取った再生の数を返す（Editor のプレビューとサーバーでは 0）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Action Camera|Sequence", meta = (DisplayName = "Send ACF Camera Sequence Command For Actor", DefaultToSelf = "Actor"))
	static int32 SendCameraSequenceCommandForActor(AActor* Actor, EACFCameraSequenceCommand Command, FName ShotName = NAME_None);

	UFUNCTION(BlueprintPure, Category = "Action Camera|Sequence", meta = (DisplayName = "Is Valid (ACF Camera Sequence Handle)", CompactNodeTitle = "IsValid"))
	static bool IsValidSequenceHandle(const FACFCameraSequenceHandle& Handle) { return Handle.IsValid(); }

	/** 拒否された（ACF のカメラが無かった）・一度も再生されなかったエフェクトのハンドルなら false。「まだ動いている」かは Is ACF Camera Effect Active を使う。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Effects", meta = (DisplayName = "Is Valid (ACF Camera Effect Handle)", CompactNodeTitle = "IsValid"))
	static bool IsValidEffectHandle(const FACFCameraEffectHandle& Handle) { return Handle.IsValid(); }
};
