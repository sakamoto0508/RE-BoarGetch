#pragma once
#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

/**
 * プロセス全体で共有されるCVarを、要求元ごとの要求として預かる。生きている最新の要求を適用し、最後の要求が無くなったら元へ戻す。
 * 複数のWorld（EditorとPIEのクライアントなど）が、互いの値を戻してしまわないようにするため。
 *  - 書き込みは常にECVF_SetByCode。コンソールで打った値（より強い）には勝たず、そのまま残す。
 *  - 元の値がSetByCodeより弱い優先度（iniやスケーラビリティ）なら、自分の値を取り下げるだけにする。
 *    預かっている間に弱い優先度の値が変わっていれば、戻るのは変わった後の値になる。
 *  - 預かっている間に、他のコードが同じ優先度で別の値を書いていたら、その値を尊重して戻さない。
 */
namespace RetroGlobalCVars
{
	/** OwnerがNameをValueにするよう要求する（同じOwnerの前の要求は置き換える）。 */
	void Request(const UObject* Owner, const TCHAR* Name, const FString& Value);
	/** Ownerの要求を取り下げる。要求していなければ何もしない。 */
	void Release(const UObject* Owner, const TCHAR* Name);
	/** Ownerの要求を全て取り下げる。 */
	void ReleaseAll(const UObject* Owner);
	/** 今、誰かの要求が残っているか。 */
	bool IsHeld(const TCHAR* Name);
}
