#pragma once

#include "CoreMinimal.h"

class IConsoleObject;

/** Toolsメニューとコンソールコマンドから、ボア調整値と表示テキストのExport / Importを呼び出す。結果はMessage LogとOutput Logへ表示する。 */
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
