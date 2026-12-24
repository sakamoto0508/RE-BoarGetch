#include "UI/Common/BoarUITextSettings.h"

#define LOCTEXT_NAMESPACE "BoarUIText"

UBoarUITextSettings::UBoarUITextSettings()
{
	BoarTypeNames = {
		{EBoarArchetype::Normal, LOCTEXT("BoarTypeNormal", "Normal")},
		{EBoarArchetype::PlayerAttacker, LOCTEXT("BoarTypePlayerAttacker", "Player Attacker")},
		{EBoarArchetype::EscapeSpecialist, LOCTEXT("BoarTypeEscapeSpecialist", "Escape Specialist")},
		{EBoarArchetype::CageBreaker, LOCTEXT("BoarTypeCageBreaker", "Cage Breaker")},
	};

	// UIの操作表記はPlayStation式に合わせる（○決定・×戻る）。
	KeyLabels = {
		{EKeys::Gamepad_FaceButton_Right, NSLOCTEXT("BoarInputDisplay", "PadCircle", "○")},
		{EKeys::Gamepad_FaceButton_Bottom, NSLOCTEXT("BoarInputDisplay", "PadCross", "×")},
		{EKeys::Gamepad_FaceButton_Left, NSLOCTEXT("BoarInputDisplay", "PadSquare", "□")},
		{EKeys::Gamepad_FaceButton_Top, NSLOCTEXT("BoarInputDisplay", "PadTriangle", "△")},
		{EKeys::Gamepad_LeftShoulder, NSLOCTEXT("BoarInputDisplay", "PadL1", "L1")},
		{EKeys::Gamepad_RightShoulder, NSLOCTEXT("BoarInputDisplay", "PadR1", "R1")},
		{EKeys::Gamepad_LeftTrigger, NSLOCTEXT("BoarInputDisplay", "PadL2", "L2")},
		{EKeys::Gamepad_LeftTriggerAxis, NSLOCTEXT("BoarInputDisplay", "PadL2Axis", "L2")},
		{EKeys::Gamepad_RightTrigger, NSLOCTEXT("BoarInputDisplay", "PadR2", "R2")},
		{EKeys::Gamepad_RightTriggerAxis, NSLOCTEXT("BoarInputDisplay", "PadR2Axis", "R2")},
		{EKeys::Gamepad_LeftThumbstick, NSLOCTEXT("BoarInputDisplay", "PadL3", "L3")},
		{EKeys::Gamepad_RightThumbstick, NSLOCTEXT("BoarInputDisplay", "PadR3", "R3")},
		{EKeys::Gamepad_Left2D, NSLOCTEXT("BoarInputDisplay", "PadLeftStick", "左スティック")},
		{EKeys::Gamepad_LeftX, NSLOCTEXT("BoarInputDisplay", "PadLeftX", "左スティック")},
		{EKeys::Gamepad_LeftY, NSLOCTEXT("BoarInputDisplay", "PadLeftY", "左スティック")},
		{EKeys::Gamepad_Right2D, NSLOCTEXT("BoarInputDisplay", "PadRightStick", "右スティック")},
		{EKeys::Gamepad_RightX, NSLOCTEXT("BoarInputDisplay", "PadRightX", "右スティック")},
		{EKeys::Gamepad_RightY, NSLOCTEXT("BoarInputDisplay", "PadRightY", "右スティック")},
		{EKeys::Gamepad_DPad_Up, NSLOCTEXT("BoarInputDisplay", "PadUp", "方向キー↑")},
		{EKeys::Gamepad_DPad_Down, NSLOCTEXT("BoarInputDisplay", "PadDown", "方向キー↓")},
		{EKeys::Gamepad_DPad_Left, NSLOCTEXT("BoarInputDisplay", "PadLeft", "方向キー←")},
		{EKeys::Gamepad_DPad_Right, NSLOCTEXT("BoarInputDisplay", "PadRight", "方向キー→")},
		{EKeys::Gamepad_Special_Right, NSLOCTEXT("BoarInputDisplay", "PadOptions", "OPTIONS")},
		{EKeys::Gamepad_Special_Left, NSLOCTEXT("BoarInputDisplay", "PadTouch", "タッチパッド")},
		{EKeys::LeftMouseButton, NSLOCTEXT("BoarInputDisplay", "MouseLeft", "左クリック")},
		{EKeys::RightMouseButton, NSLOCTEXT("BoarInputDisplay", "MouseRight", "右クリック")},
		{EKeys::MiddleMouseButton, NSLOCTEXT("BoarInputDisplay", "MouseMiddle", "ホイールクリック")},
		{EKeys::MouseWheelAxis, NSLOCTEXT("BoarInputDisplay", "MouseWheel", "マウスホイール")},
		{EKeys::Mouse2D, NSLOCTEXT("BoarInputDisplay", "Mouse2D", "マウス")},
		{EKeys::MouseX, NSLOCTEXT("BoarInputDisplay", "MouseX", "マウス")},
		{EKeys::MouseY, NSLOCTEXT("BoarInputDisplay", "MouseY", "マウス")},
		{EKeys::SpaceBar, NSLOCTEXT("BoarInputDisplay", "Space", "Space")},
		{EKeys::Enter, NSLOCTEXT("BoarInputDisplay", "Enter", "Enter")},
		{EKeys::Escape, NSLOCTEXT("BoarInputDisplay", "Escape", "Esc")},
		{EKeys::LeftShift, NSLOCTEXT("BoarInputDisplay", "LeftShift", "Shift")},
		{EKeys::RightShift, NSLOCTEXT("BoarInputDisplay", "RightShift", "Shift")},
		{EKeys::Tab, NSLOCTEXT("BoarInputDisplay", "Tab", "Tab")},
		{EKeys::LeftControl, NSLOCTEXT("BoarInputDisplay", "LeftControl", "Ctrl")},
		{EKeys::RightControl, NSLOCTEXT("BoarInputDisplay", "RightControl", "Ctrl")},
		{EKeys::LeftAlt, NSLOCTEXT("BoarInputDisplay", "LeftAlt", "Alt")},
		{EKeys::Up, NSLOCTEXT("BoarInputDisplay", "ArrowUp", "↑")},
		{EKeys::Down, NSLOCTEXT("BoarInputDisplay", "ArrowDown", "↓")},
		{EKeys::Left, NSLOCTEXT("BoarInputDisplay", "ArrowLeft", "←")},
		{EKeys::Right, NSLOCTEXT("BoarInputDisplay", "ArrowRight", "→")},
	};
}

FText UBoarUITextSettings::GetBoarTypeName(EBoarArchetype Type)
{
	const FText* Name = GetDefault<UBoarUITextSettings>()->BoarTypeNames.Find(Type);
	return Name && !Name->IsEmpty() ? *Name : StaticEnum<EBoarArchetype>()->GetDisplayNameTextByValue(static_cast<int64>(Type));
}

#undef LOCTEXT_NAMESPACE
