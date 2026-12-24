"""エディタ起動時にPythonScriptPluginが自動で実行する。メニューの登録だけを行う。"""
import unreal

try:
    from project_doctor import editor
    editor.register_menu()
except Exception as error:  # 登録に失敗しても、プロジェクトの起動は妨げない
    unreal.log_error(f"[ProjectDoctor] メニューを登録できませんでした: {error}")
