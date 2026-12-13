#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Presentation/Common/BoarPresentationDirector.h"
#include "BoarPresentationComponentBase.generated.h"

/** 生成中の中断は生成失敗と区別し、古い開始処理から次の要求を終了させない。 */
enum class EBoarDirectorSpawn : uint8
{
	Ready,
	Failed,
	Interrupted
};

/** 所有プレイヤーの演出Directorの生成・完了通知・中断を管理します。時計と進行条件は各演出が持ちます。 */
UCLASS(Abstract)
class REBOARGETCH_API UBoarPresentationComponentBase : public UActorComponent
{
	GENERATED_BODY()

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 終了通知を発行せずに、各演出が取得した資源を解放します。 */
	virtual void CancelPresentation() PURE_VIRTUAL(UBoarPresentationComponentBase::CancelPresentation, );

	/** 終了処理中や生成中の同期再入では、新しい要求を受け付けません。 */
	ABoarPlayerController* GetLocalPresentationController() const;

	/** 型付き参照と設定は各Componentの既存UPROPERTYに残し、生成途中のActorは公開しません。 */
	template <typename TDirector>
	EBoarDirectorSpawn SpawnDirector(TSubclassOf<TDirector> Class, TObjectPtr<TDirector>& Slot, bool bDeferred = false)
	{
		const uint64 Request = Revision;
		auto* Created = SpawnTransientDirector(Class.Get(), bDeferred);
		if (!IsValid(this) || Request != Revision || bEndingPlay || !IsValid(GetOwner()))
		{
			DestroyDirector(Created);
			return EBoarDirectorSpawn::Interrupted;
		}
		if (!IsValid(Created))
			return EBoarDirectorSpawn::Failed;
		Slot = CastChecked<TDirector>(Created);
		return EBoarDirectorSpawn::Ready;
	}

	/** モード・入力ロックなどの設定後に呼び、Construction中に中断された要求は再開しません。 */
	EBoarDirectorSpawn FinishDirectorSpawn(ABoarPresentationDirector* Starting);

	/** 開始直後の同期完了を許容します。呼び出し後に古いDirectorを操作しないでください。 */
	template <typename TComponent, typename TDirector>
	void BeginPlayback(ABoarPlayerController* PC, TComponent* Component, TObjectPtr<TDirector>& Slot,
		void (TComponent::*Finish)(TWeakObjectPtr<TDirector>))
	{
		FSimpleDelegate Completion = FSimpleDelegate::CreateUObject(Component, Finish, TWeakObjectPtr<TDirector>(Slot.Get()));
		// ConstructionやBeginPlayから既に完了した場合は、タイムラインをもう一度開始しない。
		if (Slot->IsPresentationFinished())
			Completion.ExecuteIfBound();
		else
			Slot->BeginPresentation(PC, MoveTemp(Completion));
	}

	/** 破棄や入力復帰で外部処理を呼ぶ前に、進行中の生成・完了通知と所有参照を切り離します。 */
	template <typename TDirector>
	TDirector* DetachDirector(TObjectPtr<TDirector>& Slot)
	{
		++Revision;
		TDirector* Previous = Slot.Get();
		Slot = nullptr;
		StopWatching(Previous);
		return Previous;
	}

	/** 終了画面でDirectorを残す場合も、監視Tickと遅延通知を止めます。 */
	void StopWatching(ABoarPresentationDirector* Current);
	static void DestroyDirector(ABoarPresentationDirector* Previous);

	/** 捕獲確定などの同期通知をまたいで同じ要求か確認するための中断世代です。 */
	uint64 GetPresentationRevision() const { return Revision; }

private:
	ABoarPresentationDirector* SpawnTransientDirector(UClass* Class, bool bDeferred);

	/** 中断のたびに更新し、再入後に同じ段階へ戻っても元の要求と区別します。 */
	uint64 Revision = 0;
	/** 通常SpawnでもBPのBeginPlayから同じComponentへ再入する可能性があります。 */
	bool bSpawning = false;
	/** EndPlay中の破棄通知から演出が再起動しないようにします。 */
	bool bEndingPlay = false;
};
