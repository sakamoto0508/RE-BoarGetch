#pragma once

#include "CoreMinimal.h"
#include "StageDioramaCache.generated.h"

class ABoarStagePreviewActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWorld;

/** 1ステージ分のプレビューです。撮影とRender TargetはActorが管理し、カード用Materialだけを強参照します。 */
USTRUCT()
struct FStageDioramaEntry
{
	GENERATED_BODY()

	/** 一時Actorへの弱参照。Worldによる先行破棄を許容します。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<ABoarStagePreviewActor> Actor;

	/** カードが表示するMaterial。GCから見えるよう反映参照で保持します。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Brush;
};

/** ステージ選択画面で使うジオラマの生成・再利用・破棄を担当します。Widgetが画面を閉じるときに解放します。 */
USTRUCT()
struct FStageDioramaCache
{
	GENERATED_BODY()

	/** 有効な同一World・同一StageのMaterialを再利用します。生成失敗時はnullptrを返し、失敗を保持しません。 */
	UMaterialInstanceDynamic* GetOrCreate(UWorld* World, UObject& BrushOuter, FName StageId,
		const TSoftClassPtr<ABoarStagePreviewActor>& PreviewClass, UMaterialInterface* PreviewMaterial);

	/** 表示範囲外のActorを破棄します。判定にはStage IDだけを渡し、画面側が表示範囲を決めます。 */
	void Retain(TFunctionRef<bool(FName)> IsVisible);

	/** 指定したステージだけを回転させます。NAME_Noneならすべての回転を停止します。 */
	void SetActiveStage(FName StageId) const;

	/** 画面から外すべき、このキャッシュのMaterialかを判定します。 */
	bool OwnsBrush(const UObject* Resource) const;

	/** ActorとMaterialを解放します。HideとDestructの両方で安全に呼び出せます。 */
	void Release();

private:
	/** 現在のプレビュー群が所属するWorld。Level遷移で寿命を延長しません。 */
	TWeakObjectPtr<UWorld> CachedWorld;

	/** 画面に必要なStage IDごとのActorとMaterialの組。 */
	UPROPERTY(Transient)
	TMap<FName, FStageDioramaEntry> Entries;
};
