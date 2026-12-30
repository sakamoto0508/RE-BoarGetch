#include "Rendering/RetroGlobalCVars.h"
#include "HAL/IConsoleManager.h"

namespace RetroGlobalCVars
{
	struct FRequest
	{
		TWeakObjectPtr<const UObject> Owner;
		FString Value;
	};

	struct FEntry
	{
		/** 最初の要求より前の値が、SetByCodeで設定されていたときの値。それより弱い優先度の値はCVarの履歴に残るので持たない。 */
		TOptional<FString> OriginalCodeValue;
		/** 最後にこのモジュールが書いた値（CVarが整形した後の文字列）。他のコードが書き換えたかの判定に使う。 */
		FString Written;
		TArray<FRequest> Requests;
	};

	static TMap<FString, FEntry>& Entries()
	{
		static TMap<FString, FEntry> Map;
		return Map;
	}

	static uint32 SetBy(const IConsoleVariable* Var) { return uint32(Var->GetFlags()) & uint32(ECVF_SetByMask); }

	static void Write(IConsoleVariable* Var, FEntry& Entry)
	{
		// コンソールの値の方が強いときは書けない。書こうとすると警告が出るだけなので、何もしない。
		if (SetBy(Var) > uint32(ECVF_SetByCode)) return;
		Var->Set(*Entry.Requests.Last().Value, ECVF_SetByCode);
		Entry.Written = Var->GetString();
	}

	static void Restore(IConsoleVariable* Var, const FEntry& Entry)
	{
		// 書けなかった、またはこちらが書いた後に他のコードが同じ優先度で書き換えた。その値を残す。
		if (Entry.Written.IsEmpty() || (SetBy(Var) == uint32(ECVF_SetByCode) && Var->GetString() != Entry.Written)) return;
		if (Entry.OriginalCodeValue) Var->Set(**Entry.OriginalCodeValue, ECVF_SetByCode);
		else Var->Unset(ECVF_SetByCode);
	}

	void Request(const UObject* Owner, const TCHAR* Name, const FString& Value)
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		if (!Var) return;
		FEntry* Entry = Entries().Find(Name);
		if (!Entry)
		{
			Entry = &Entries().Add(Name);
			if (SetBy(Var) == uint32(ECVF_SetByCode)) Entry->OriginalCodeValue = Var->GetString();
		}
		Entry->Requests.RemoveAll([Owner](const FRequest& R) { return !R.Owner.IsValid() || R.Owner == Owner; });
		Entry->Requests.Add({Owner, Value});
		Write(Var, *Entry);
	}

	void Release(const UObject* Owner, const TCHAR* Name)
	{
		FEntry* Entry = Entries().Find(Name);
		if (!Entry) return;
		if (!Entry->Requests.RemoveAll([Owner](const FRequest& R) { return !R.Owner.IsValid() || R.Owner == Owner; })) return;
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		if (!Entry->Requests.IsEmpty())
		{
			if (Var) Write(Var, *Entry);
			return;
		}
		if (Var) Restore(Var, *Entry);
		Entries().Remove(Name);
	}

	void ReleaseAll(const UObject* Owner)
	{
		TArray<FString> Names;
		Entries().GenerateKeyArray(Names);
		for (const FString& Name : Names) Release(Owner, *Name);
	}

	bool IsHeld(const TCHAR* Name) { return Entries().Contains(Name); }
}
