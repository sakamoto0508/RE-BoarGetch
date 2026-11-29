#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "ACFSequencerTestCameraManager.generated.h"

/** テスト用の PCM が、POV をカメラの Modifier にどう渡すか。 */
UENUM()
enum class EACFTestPovMode : uint8
{
	/** 標準の APlayerCameraManager の流れ（ViewTarget / PendingViewTarget の呼び出し）だが、Modifier の各呼び出しは POV のローカルのコピーを受け取る。 */
	CopyPerViewTarget,
	/** AGameplayCamerasPlayerCameraManager と同じ: PendingViewTarget なし（SetViewTarget は常にカット）、ローカルのコピーで Modifier の呼び出し1回。 */
	CopySingleView,
	/** CopyPerViewTarget で、各呼び出しがどの ViewTarget のものかを PCM が ACF に伝える（FACFScopedOutputViewTarget）。 */
	CopyWithExplicitViewTarget,
	/** 標準の流れで、POV は参照で渡す（下の更新のフックだけを足す）。 */
	Standard,
};

/**
 * テスト専用: POV をコピーして Camera Modifier に渡す派生 PCM の最小例。
 * 標準 PCM は ViewTarget.POV / PendingViewTarget.POV を参照のまま渡すが、派生 PCM（GameplayCameras など）は
 * ローカル変数にコピーしてから渡すことがある。ACF が POV のアドレスで ViewTarget を判定できない状況を再現する。
 * モードはクラスの既定値で決める（PlayerController が PlayerCameraManagerClass から生成するため）。
 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class AACFSequencerTestCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	/** POV の渡し方。 */
	EACFTestPovMode Mode = EACFTestPovMode::CopyPerViewTarget;

	/** 最後に更新したフレームの Modifier の呼び出し（ApplyCameraModifiers の呼び出しごとに1つ）。 */
	int32 PassesThisFrame = 0;
	/** Modifier の呼び出しを記録したフレーム。 */
	uint64 PassFrame = 0;

	virtual void ApplyCameraModifiers(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	virtual void SetViewTarget(AActor* NewViewTarget, FViewTargetTransitionParams TransitionParams = FViewTargetTransitionParams()) override;
	virtual void UpdateCamera(float DeltaTime) override;

	/** テスト用の PCM が UpdateCamera を動かしている間は true（その間に配信されたイベントは、カメラ更新の中で配信されたことになる）。 */
	static bool IsUpdatingCamera() { return UpdateDepth > 0; }
	/** UpdateCamera の初めに、カメラ更新の中で動く（例: 「ACF の Tick の後に、別のシステムがシーケンスを止めた」）。 */
	TFunction<void()> PreUpdate;
	/** 動いている UpdateCamera の入れ子の深さ。 */
	static int32 UpdateDepth;
};

/** Single のモードのテスト用の PCM。 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class AACFSequencerTestCameraManager_Single : public AACFSequencerTestCameraManager
{
	GENERATED_BODY()

public:
	AACFSequencerTestCameraManager_Single() { Mode = EACFTestPovMode::CopySingleView; }
};

/** Explicit のモードのテスト用の PCM。 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class AACFSequencerTestCameraManager_Explicit : public AACFSequencerTestCameraManager
{
	GENERATED_BODY()

public:
	AACFSequencerTestCameraManager_Explicit() { Mode = EACFTestPovMode::CopyWithExplicitViewTarget; }
};

/** Standard のモードのテスト用の PCM。 */
UCLASS(NotBlueprintable, HideDropdown, Transient)
class AACFSequencerTestCameraManager_Standard : public AACFSequencerTestCameraManager
{
	GENERATED_BODY()

public:
	AACFSequencerTestCameraManager_Standard() { Mode = EACFTestPovMode::Standard; }
};
