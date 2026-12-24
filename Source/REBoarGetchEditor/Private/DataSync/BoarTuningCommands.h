#pragma once

#include "CoreMinimal.h"

class IConsoleObject;

/** ToolsメニューとコンソールコマンドからExport / Importを呼び出し、結果をMessage LogとOutput Logへ表示する。 */
class FBoarTuningCommands
{
public:
	/** メニュー、コンソールコマンド、Message Logを登録する。モジュールの開始時に1回だけ呼ぶ。 */
	void Register();

	/** Registerで登録したものをすべて解除する。 */
	void Unregister();

private:
	/** 登録したコンソールコマンド。Unregisterで解除する。 */
	TArray<IConsoleObject*> ConsoleCommands;
};
