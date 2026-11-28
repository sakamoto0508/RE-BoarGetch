#include "ACFTransitionLibrary.h"

#include "ACFTransitionPreset.h"
#include "ACFTransitionSubsystem.h"
#include "Misc/DataValidation.h"

UACFTransitionSubsystem* UACFTransitionLibrary::GetTransitionSubsystem(const UObject* WorldContextObject)
{
	return UACFTransitionSubsystem::Get(WorldContextObject);
}

FACFTransitionHandle UACFTransitionLibrary::PlayTransitionEffect(const UObject* WorldContextObject, EACFTransitionEffect Effect, EACFTransitionPhase Phase, float Duration, bool bLockInput)
{
	UACFTransitionSubsystem* Subsystem = UACFTransitionSubsystem::Get(WorldContextObject);
	if (!Subsystem)
	{
		return FACFTransitionHandle();
	}
	FACFTransitionSettings Settings = ACFTransition::MakeDefaultSettings(Effect, Phase);
	if (Duration >= 0.f)
	{
		Settings.Duration = Duration;
	}
	FACFTransitionOptions Options;
	Options.bLockInput = bLockInput;
	return Phase == EACFTransitionPhase::Open ? Subsystem->PlayOpen(Settings, Options) : Subsystem->PlayClose(Settings, Options);
}

FACFTransitionHandle UACFTransitionLibrary::PlayTransitionById(const UObject* WorldContextObject, int32 EffectId, EACFTransitionPhase Phase, float Duration)
{
	return PlayTransitionEffect(WorldContextObject, ACFTransition::FromId(EffectId), Phase, Duration, false);
}

FACFTransitionHandle UACFTransitionLibrary::PreviewTransitionPreset(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, float HoldSeconds)
{
	UACFTransitionSubsystem* Subsystem = UACFTransitionSubsystem::Get(WorldContextObject);
	return Subsystem && IsValid(Preset) ? Subsystem->PlayPreview(Preset->Close, Preset->Open, HoldSeconds) : FACFTransitionHandle();
}

FACFTransitionSettings UACFTransitionLibrary::MakeDefaultTransitionSettings(EACFTransitionEffect Effect, EACFTransitionPhase Phase)
{
	return ACFTransition::MakeDefaultSettings(Effect, Phase);
}

TArray<FACFTransitionEffectInfo> UACFTransitionLibrary::GetAllTransitionEffects()
{
	return ACFTransition::GetAllEffects();
}

FACFTransitionEffectInfo UACFTransitionLibrary::GetTransitionEffectInfo(EACFTransitionEffect Effect)
{
	return ACFTransition::GetEffectInfo(Effect);
}

EACFTransitionEffect UACFTransitionLibrary::TransitionEffectFromId(int32 EffectId)
{
	return ACFTransition::FromId(EffectId);
}

EACFTransitionEffect UACFTransitionLibrary::ParseTransitionEffect(const FString& Text)
{
	return ACFTransition::ParseEffect(Text);
}

// ------------------------------------------------------------------------------------------------ 非同期アクション

UACFPlayTransitionAction* UACFPlayTransitionAction::PlayTransitionAsync(const UObject* WorldContextObject, const FACFTransitionSettings& Settings, EACFTransitionPhase Phase, const FACFTransitionOptions& Options)
{
	UACFPlayTransitionAction* Action = NewObject<UACFPlayTransitionAction>();
	Action->Subsystem = UACFTransitionSubsystem::Get(WorldContextObject);
	Action->Starter = [Settings, Phase, Options](UACFTransitionSubsystem& S)
	{
		return Phase == EACFTransitionPhase::Open ? S.PlayOpen(Settings, Options) : S.PlayClose(Settings, Options);
	};
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

UACFPlayTransitionAction* UACFPlayTransitionAction::PlayTransitionPresetAsync(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, EACFTransitionPhase Phase, const FACFTransitionOptions& Options)
{
	UACFPlayTransitionAction* Action = NewObject<UACFPlayTransitionAction>();
	Action->Subsystem = UACFTransitionSubsystem::Get(WorldContextObject);
	TWeakObjectPtr<const UACFTransitionPreset> WeakPreset = Preset;
	Action->Starter = [WeakPreset, Phase, Options](UACFTransitionSubsystem& S) { return S.PlayPreset(WeakPreset.Get(), Phase, Options); };
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

UACFPlayTransitionAction* UACFPlayTransitionAction::PlayLevelTransitionAsync(const UObject* WorldContextObject, const UACFTransitionPreset* Preset, FName LevelName, const FACFTransitionOptions& Options)
{
	UACFPlayTransitionAction* Action = NewObject<UACFPlayTransitionAction>();
	Action->Subsystem = UACFTransitionSubsystem::Get(WorldContextObject);
	TWeakObjectPtr<const UACFTransitionPreset> WeakPreset = Preset;
	Action->Starter = [WeakPreset, LevelName, Options](UACFTransitionSubsystem& S) { return S.PlayLevelTransitionPreset(WeakPreset.Get(), Options, LevelName, FString()); };
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UACFPlayTransitionAction::Activate()
{
	UACFTransitionSubsystem* S = Subsystem.Get();
	if (!S || !Starter)
	{
		Failed.Broadcast(FACFTransitionHandle());
		SetReadyToDestroy();
		return;
	}
	// 先に登録する。新しいハンドルのイベントは、開始処理の途中で送られることがあるため。
	Binding = S->OnTransitionEventNative.AddUObject(this, &UACFPlayTransitionAction::HandleEvent);
	MyHandle = FACFTransitionHandle(); // Starter が戻るまでは不明。それより前のイベントは下で照合する
	const FACFTransitionHandle Handle = Starter(*S);
	if (!MyHandle.IsValid())
	{
		MyHandle = Handle;
	}
	// Starter の中で既に終わった要求（例: 覆われた画面への Close は次の Tick ですぐ終わる）は、通常のイベントで追う。
	// 同期的に終わったものは GetTransitionInfo で拾う。
	const FACFTransitionInfo Info = S->GetTransitionInfo(Handle);
	if (!Info.bActive && !Info.bQueued && ACFTransition::IsTerminal(Info.LastEvent) && Binding.IsValid())
	{
		HandleEvent(Handle, Info.LastEvent);
	}
}

void UACFPlayTransitionAction::HandleEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event)
{
	if (!MyHandle.IsValid() && Event == EACFTransitionEvent::Started)
	{
		MyHandle = Handle; // 登録後に最初に届く Started がこのアクションのもの（Starter は同期的に動く）
	}
	if (Handle != MyHandle || !Binding.IsValid())
	{
		return;
	}
	switch (Event)
	{
	case EACFTransitionEvent::Covered: Covered.Broadcast(Handle); break;
	case EACFTransitionEvent::LoadCompleted: LoadCompleted.Broadcast(Handle); break;
	case EACFTransitionEvent::Finished: Completed.Broadcast(Handle); break;
	case EACFTransitionEvent::Failed:
	case EACFTransitionEvent::Cancelled:
	case EACFTransitionEvent::Interrupted: Failed.Broadcast(Handle); break;
	default: break;
	}
	if (ACFTransition::IsTerminal(Event))
	{
		if (UACFTransitionSubsystem* S = Subsystem.Get())
		{
			S->OnTransitionEventNative.Remove(Binding);
		}
		Binding.Reset();
		SetReadyToDestroy();
	}
}

// ------------------------------------------------------------------------------------------------ プリセット

FPrimaryAssetId UACFTransitionPreset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("ACFTransitionPreset"), GetFName());
}

#if WITH_EDITOR
EDataValidationResult UACFTransitionPreset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	auto Check = [&](const FACFTransitionSettings& S, const TCHAR* Which)
	{
		if (!S.IsValid())
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: no effect selected."), Which)));
			Result = EDataValidationResult::Invalid;
		}
		if (S.Duration < 0.f || S.Duration > 30.f)
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Duration %.2f is outside 0..30 s."), Which, S.Duration)));
			Result = EDataValidationResult::Invalid;
		}
		if (S.Easing == EACFTransitionEasing::Curve && !S.Curve)
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Easing is Curve but no curve is set (linear is used)."), Which)));
		}
	};
	Check(Close, TEXT("Close"));
	Check(Open, TEXT("Open"));
	return Result;
}
#endif
