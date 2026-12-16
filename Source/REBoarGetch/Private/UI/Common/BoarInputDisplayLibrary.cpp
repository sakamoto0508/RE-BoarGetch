#include "UI/Common/BoarInputDisplayLibrary.h"

#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Player/BoarPlayerController.h"

#define LOCTEXT_NAMESPACE "BoarInputDisplay"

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
				? FText::Format(LOCTEXT("Chord", "{0} + {1}"), GetKeyLabel(Display.ChordKey), GetKeyLabel(Display.Key))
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
		return LOCTEXT("InvalidKey", "?");

	// UIの操作表記はPlayStation式に合わせる（○決定・×戻る）。ここに無いキーはエンジンの表示名を使う。
	static const TMap<FKey, FText> Labels = {
		{EKeys::Gamepad_FaceButton_Right, LOCTEXT("PadCircle", "○")},
		{EKeys::Gamepad_FaceButton_Bottom, LOCTEXT("PadCross", "×")},
		{EKeys::Gamepad_FaceButton_Left, LOCTEXT("PadSquare", "□")},
		{EKeys::Gamepad_FaceButton_Top, LOCTEXT("PadTriangle", "△")},
		{EKeys::Gamepad_LeftShoulder, LOCTEXT("PadL1", "L1")},
		{EKeys::Gamepad_RightShoulder, LOCTEXT("PadR1", "R1")},
		{EKeys::Gamepad_LeftTrigger, LOCTEXT("PadL2", "L2")},
		{EKeys::Gamepad_LeftTriggerAxis, LOCTEXT("PadL2Axis", "L2")},
		{EKeys::Gamepad_RightTrigger, LOCTEXT("PadR2", "R2")},
		{EKeys::Gamepad_RightTriggerAxis, LOCTEXT("PadR2Axis", "R2")},
		{EKeys::Gamepad_LeftThumbstick, LOCTEXT("PadL3", "L3")},
		{EKeys::Gamepad_RightThumbstick, LOCTEXT("PadR3", "R3")},
		{EKeys::Gamepad_Left2D, LOCTEXT("PadLeftStick", "左スティック")},
		{EKeys::Gamepad_LeftX, LOCTEXT("PadLeftX", "左スティック")},
		{EKeys::Gamepad_LeftY, LOCTEXT("PadLeftY", "左スティック")},
		{EKeys::Gamepad_Right2D, LOCTEXT("PadRightStick", "右スティック")},
		{EKeys::Gamepad_RightX, LOCTEXT("PadRightX", "右スティック")},
		{EKeys::Gamepad_RightY, LOCTEXT("PadRightY", "右スティック")},
		{EKeys::Gamepad_DPad_Up, LOCTEXT("PadUp", "方向キー↑")},
		{EKeys::Gamepad_DPad_Down, LOCTEXT("PadDown", "方向キー↓")},
		{EKeys::Gamepad_DPad_Left, LOCTEXT("PadLeft", "方向キー←")},
		{EKeys::Gamepad_DPad_Right, LOCTEXT("PadRight", "方向キー→")},
		{EKeys::Gamepad_Special_Right, LOCTEXT("PadOptions", "OPTIONS")},
		{EKeys::Gamepad_Special_Left, LOCTEXT("PadTouch", "タッチパッド")},
		{EKeys::LeftMouseButton, LOCTEXT("MouseLeft", "左クリック")},
		{EKeys::RightMouseButton, LOCTEXT("MouseRight", "右クリック")},
		{EKeys::MiddleMouseButton, LOCTEXT("MouseMiddle", "ホイールクリック")},
		{EKeys::MouseWheelAxis, LOCTEXT("MouseWheel", "マウスホイール")},
		{EKeys::Mouse2D, LOCTEXT("Mouse2D", "マウス")},
		{EKeys::MouseX, LOCTEXT("MouseX", "マウス")},
		{EKeys::MouseY, LOCTEXT("MouseY", "マウス")},
		{EKeys::SpaceBar, LOCTEXT("Space", "Space")},
		{EKeys::Enter, LOCTEXT("Enter", "Enter")},
		{EKeys::Escape, LOCTEXT("Escape", "Esc")},
		{EKeys::LeftShift, LOCTEXT("LeftShift", "Shift")},
		{EKeys::RightShift, LOCTEXT("RightShift", "Shift")},
		{EKeys::Tab, LOCTEXT("Tab", "Tab")},
	};

	if (const FText* Found = Labels.Find(Key))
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

	return FText::Join(LOCTEXT("Separator", " / "), Labels);
}

FText UBoarInputDisplayLibrary::FormatActionLabel(const APlayerController* Player, const UInputAction* Action, bool bGamepad)
{
	return Action ? JoinLabels(ResolveActionKeysForPlayer(Player, Action, bGamepad)) : FText::GetEmpty();
}

FText UBoarInputDisplayLibrary::GetUnassignedLabel()
{
	return LOCTEXT("Unassigned", "未設定");
}

#undef LOCTEXT_NAMESPACE
