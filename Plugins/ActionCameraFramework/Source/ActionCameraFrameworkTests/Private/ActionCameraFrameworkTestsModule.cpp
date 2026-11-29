#include "Modules/ModuleManager.h"

// Action Camera Framework の自動テスト（README のテストの章）。テストはこのモジュールが読み込まれたときに自分を登録する（Editor、
// Editor のバイナリでの -game、Debug / Development のゲームのビルド）。このモジュールに実行時の役割は無い。
IMPLEMENT_MODULE(FDefaultModuleImpl, ActionCameraFrameworkTests)
