#include "UI/Common/BoarInputDisplayLibrary.h"

#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "Player/BoarPlayerController.h"
#include "UI/Common/BoarUITextSettings.h"

namespace
{
	bool MatchesDevice(const FKey& Key, bool bGamepad)
	{
		return Key.IsValid() && Key.IsGamepadKey() == bGamepad;
	}

	/** Actionの最初のキー（同じ機器）。Chordの相手を表示するときに使います。 */
	FKey FindFirstKey(const UInputAction* Action, TConstArrayView<const UInputMappingContext*> Contexts, bool bGamepad)
	{
		for (const UInputMappingContext* Context : Contexts)
		{
			if (!Context)
				continue;
			for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
				if (Mapping.Action == Action && MatchesDevice(Mapping.Key, bGamepad))
					return Mapping.Key;
		}
		return FKey();
	}
}

TArray<FBoarInputKeyDisplay> UBoarInputDisplayLibrary::ResolveActionKeys(const UInputAction* Action,
	TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad)
{
	TArray<FBoarInputKeyDisplay> Result;
	if (!Action)
		return Result;

	for (const UInputMappingContext* Context : ContextsInPriorityOrder)
	{
		if (!Context)
			continue;

		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Action != Action || !MatchesDevice(Mapping.Key, bGamepad))
				continue;

			FBoarInputKeyDisplay Display;
			Display.Key = Mapping.Key;
			// 同時押し（Chord）は、押しておく相手のActionのキーを前に付けて「L1 + □」のように見せる。
			for (const TObjectPtr<UInputTrigger>& Trigger : Mapping.Triggers)
			{
				const auto* Chord = Cast<UInputTriggerChordAction>(Trigger);
				if (Chord && Chord->ChordAction && Chord->ChordAction != Action)
				{
					Display.ChordKey = FindFirstKey(Chord->ChordAction, ContextsInPriorityOrder, bGamepad);
					break;
				}
			}

			// 同じキーが複数のContextにあっても、優先されるContextの1件だけを出す。
			if (Result.ContainsByPredicate([&Display](const FBoarInputKeyDisplay& Existing)
				{ return Existing.Key == Display.Key && Existing.ChordKey == Display.ChordKey; }))
				continue;

			Display.Label = Display.ChordKey.IsValid()
				? FText::Format(GetDefault<UBoarUITextSettings>()->ChordFormat, GetKeyLabel(Display.ChordKey), GetKeyLabel(Display.Key))
				: GetKeyLabel(Display.Key);
			Result.Add(MoveTemp(Display));
		}
	}

	return Result;
}

TArray<FBoarInputKeyDisplay> UBoarInputDisplayLibrary::ResolveActionKeysForPlayer(const APlayerController* Player,
	const UInputAction* Action, bool bGamepad)
{
	const auto* BoarPlayer = Cast<ABoarPlayerController>(Player);
	if (!BoarPlayer || !Action)
		return {};

	TArray<const UInputMappingContext*> Contexts;
	BoarPlayer->GetInputDisplayContexts(Contexts);
	return ResolveActionKeys(Action, Contexts, bGamepad);
}

FText UBoarInputDisplayLibrary::GetKeyLabel(const FKey& Key)
{
	if (!Key.IsValid())
		return GetDefault<UBoarUITextSettings>()->InvalidKeyLabel;

	if (const FText* Found = GetDefault<UBoarUITextSettings>()->KeyLabels.Find(Key))
		return *Found;

	// 未対応のキーも空欄にせず、エンジンの表示名で出す。
	const FText Name = Key.GetDisplayName(false);
	return Name.IsEmpty() ? FText::FromName(Key.GetFName()) : Name;
}

FText UBoarInputDisplayLibrary::JoinLabels(const TArray<FBoarInputKeyDisplay>& Keys)
{
	if (Keys.IsEmpty())
		return GetUnassignedLabel();

	TArray<FText> Labels;
	for (const FBoarInputKeyDisplay& Display : Keys)
		Labels.Add(Display.Label);

	return FText::Join(GetDefault<UBoarUITextSettings>()->KeySeparator, Labels);
}

FText UBoarInputDisplayLibrary::FormatActionLabel(const APlayerController* Player, const UInputAction* Action, bool bGamepad)
{
	return Action ? JoinLabels(ResolveActionKeysForPlayer(Player, Action, bGamepad)) : FText::GetEmpty();
}

FText UBoarInputDisplayLibrary::GetUnassignedLabel()
{
	return GetDefault<UBoarUITextSettings>()->UnassignedKeyLabel;
}

namespace
{
	/** 割り当て1件の方向（上0・左1・下2・右3）。方向を持たない割り当ては-1。2D入力の各方向キーは Swizzle（縦）と Negate（逆向き）で表される。 */
	int32 GetMappingDirection(const FEnhancedActionKeyMapping& Mapping)
	{
		if (!Mapping.Action || Mapping.Action->ValueType != EInputActionValueType::Axis2D || Mapping.Key.IsAxis2D() || Mapping.Key.IsAxis1D())
			return INDEX_NONE;

		bool bVertical = false;
		bool bNegative = false;
		for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
		{
			bVertical |= Modifier && Modifier->IsA<UInputModifierSwizzleAxis>();
			bNegative |= Modifier && Modifier->IsA<UInputModifierNegate>();
		}
		return bVertical ? (bNegative ? 2 : 0) : (bNegative ? 1 : 3);
	}

	/** 4つそろうと1つの名前で呼ぶキーの組（矢印キー・方向キー）。 */
	struct FKeyGroup
	{
		FKey Keys[4];
		FText Label;
	};

	TArray<FKeyGroup> GetKeyGroups()
	{
		// 設定の変更がすぐ反映されるよう、表記は保持せず毎回読む。
		const UBoarUITextSettings* Settings = GetDefault<UBoarUITextSettings>();
		return {
			{{EKeys::Up, EKeys::Left, EKeys::Down, EKeys::Right}, Settings->ArrowKeysLabel},
			{{EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Right}, Settings->DPadLabel},
		};
	}

	/** 1つのActionの表記の部品を、優先するContextの順・割り当ての順に集める。同じキーは1回だけ。 */
	void CollectActionParts(const UInputAction* Action, TConstArrayView<const UInputMappingContext*> Contexts, bool bGamepad,
		TArray<FKey>& OutPlainKeys, TArray<FKey>& OutDirectionKeys, TArray<int32>& OutDirections)
	{
		for (const UInputMappingContext* Context : Contexts)
		{
			if (!Context || !Action)
				continue;
			for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
			{
				if (Mapping.Action != Action || !MatchesDevice(Mapping.Key, bGamepad)
					|| OutPlainKeys.Contains(Mapping.Key) || OutDirectionKeys.Contains(Mapping.Key))
					continue;

				const int32 Direction = GetMappingDirection(Mapping);
				if (Direction == INDEX_NONE)
				{
					OutPlainKeys.Add(Mapping.Key);
				}
				else
				{
					OutDirectionKeys.Add(Mapping.Key);
					OutDirections.Add(Direction);
				}
			}
		}
	}
}

bool UBoarInputDisplayLibrary::HasControlKeys(TConstArrayView<const UInputAction*> Actions, const UInputAction* HoldAction,
	TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad)
{
	if (HoldAction && !FindFirstKey(HoldAction, ContextsInPriorityOrder, bGamepad).IsValid())
		return false;

	for (const UInputAction* Action : Actions)
	{
		TArray<FKey> Plain, Directional;
		TArray<int32> Directions;
		CollectActionParts(Action, ContextsInPriorityOrder, bGamepad, Plain, Directional, Directions);
		if (!Plain.IsEmpty() || !Directional.IsEmpty())
			return true;
	}
	return false;
}

FText UBoarInputDisplayLibrary::FormatControlLabel(TConstArrayView<const UInputAction*> Actions, const UInputAction* HoldAction,
	TConstArrayView<const UInputMappingContext*> ContextsInPriorityOrder, bool bGamepad)
{
	if (!HasControlKeys(Actions, HoldAction, ContextsInPriorityOrder, bGamepad))
		return GetUnassignedLabel();

	// 単独のキー（方向を持たない割り当て）と、方向別のキーを分けて集める。
	TArray<FKey> PlainKeys;
	TArray<FKey> DirectionKeys;
	TArray<int32> Directions;
	for (const UInputAction* Action : Actions)
		CollectActionParts(Action, ContextsInPriorityOrder, bGamepad, PlainKeys, DirectionKeys, Directions);

	TArray<FText> Parts;
	// 4つそろった矢印キー・方向キーは、方向別でも単独のキー（スロット1〜4）でも1つの名前にまとめる。
	auto TakeGroups = [&Parts](TArray<FKey>& Keys, TArray<int32>* KeyDirections)
	{
		for (const FKeyGroup& Group : GetKeyGroups())
		{
			bool bComplete = true;
			for (const FKey& Key : Group.Keys)
				bComplete &= Keys.Contains(Key);
			if (!bComplete)
				continue;

			for (const FKey& Key : Group.Keys)
			{
				const int32 Index = Keys.IndexOfByKey(Key);
				Keys.RemoveAt(Index);
				if (KeyDirections)
					KeyDirections->RemoveAt(Index);
			}
			Parts.Add(Group.Label);
		}
	};

	TakeGroups(DirectionKeys, &Directions);
	TakeGroups(PlainKeys, nullptr);

	// 残った方向別のキーは、上・左・下・右の順に1つの表記へつなぐ（W・S・A・Dの登録順でも「WASD」）。
	// 同じ方向に2つ目のキーがあれば、別の組として後ろへ続ける。
	int32 InsertAt = 0;
	while (!DirectionKeys.IsEmpty())
	{
		FString Combined;
		for (int32 Direction = 0; Direction < 4; ++Direction)
		{
			const int32 Index = Directions.IndexOfByKey(Direction);
			if (Index == INDEX_NONE)
				continue;
			Combined += GetKeyLabel(DirectionKeys[Index]).ToString();
			DirectionKeys.RemoveAt(Index);
			Directions.RemoveAt(Index);
		}
		Parts.Insert(FText::FromString(Combined), InsertAt++);
	}

	for (const FKey& Key : PlainKeys)
		Parts.Add(GetKeyLabel(Key));

	FText Label = FText::Join(GetDefault<UBoarUITextSettings>()->KeySeparator, Parts);
	if (HoldAction)
		Label = FText::Format(GetDefault<UBoarUITextSettings>()->ChordFormat, GetKeyLabel(FindFirstKey(HoldAction, ContextsInPriorityOrder, bGamepad)), Label);
	return Label;
}
