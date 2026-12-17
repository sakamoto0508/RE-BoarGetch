"""CRT UI: HUD Widgetを透明背景のPNGへ描画する検証スクリプト（PIEを使わない比較用）。

実行（実GPU・オフスクリーンのエディタ）:
  sh Tools/Verification/run_ue_gui.sh SourceArt/CRTUI/Scripts/render_hud.py -CRTRenderJob=<job.json>
job.json: {"out_dir": "...", "background": "<ゲーム画面のPNG（任意）>", "shots": [{"name": "...", "widget": "/Game/REBoarGetch/BP/Widget/WBP_PlayerHUD", "level": 0,
           "health": [5,5], "capture": [0,3], "slot": 0, "signal": "Transition", "after": 0.1, "events": [...]}]}
events: [["health", 4, 5], ["capture", 1, 3], ["slot", 2]] は描画直前に順に適用します（Focus・Warningの演出確認用）。
出力PNGは SourceArt/CRTUI/Scripts/composite.js で背景画像に重ねて比較します。
"""
import json
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0


def job_path():
    for token in unreal.SystemLibrary.get_command_line().split():
        if token.startswith("-CRTRenderJob="):
            return token.split("=", 1)[1].strip('"')
    return None


def set_level(level):
    unreal.SystemLibrary.execute_console_command(None, "Boar.UI.CRT %d" % level)


def apply(widget, key, args, gadgets):
    if key == "health":
        widget.update_health(float(args[0]), float(args[1]))
    elif key == "capture":
        widget.update_capture_count(int(args[0]), int(args[1]))
    elif key == "slot":
        widget.update_gadget_slots(gadgets, int(args[0]))


def render(shot, out_dir, world, gadgets, background):
    # size: 物理ピクセル（既定1920x1080）、scale: DPI Scale（720pなら0.6667）。
    size = unreal.Vector2D(*shot.get("size", [1920, 1080]))
    scale = float(shot.get("scale", 1.0))
    set_level(shot.get("level", 1))
    cls = unreal.load_class(None, shot["widget"] + "." + shot["widget"].split("/")[-1] + "_C")
    widget = L.create_verification_widget(cls)
    path = os.path.join(out_dir, shot["name"] + ".png")
    # 1回目の描画でNativeConstructが走り、Widget参照が揃う。
    L.render_widget_to_png(widget, size, path, DT, 1, background, scale)
    health = shot.get("health", [5, 5])
    capture = shot.get("capture", [0, 3])
    widget.update_health(float(health[0]), float(health[1]))
    widget.update_capture_count(int(capture[0]), int(capture[1]))
    widget.update_gadget_slots(gadgets, int(shot.get("slot", 0)))
    # 表示開始の演出（Transition）が終わるまで進めてから、指定のイベントを起こす。
    L.render_widget_to_png(widget, size, path, DT, int(shot.get("settle", 1.0) / DT), background, scale)
    for event in shot.get("events", []):
        apply(widget, event[0], event[1:], gadgets)
    if shot.get("signal"):
        L.play_crt_signal_on_widget(widget, getattr(unreal.BoarCRTSignal, shot["signal"].upper()))
    frames = max(1, int(round(shot.get("after", 0.0) / DT)))
    ok = L.render_widget_to_png(widget, size, path, DT, frames, background, scale)
    widget.remove_from_parent()
    unreal.log_warning("[CRTRender] %s -> %s (%s)" % (shot["name"], path, ok))


def main():
    with open(job_path(), encoding="utf-8") as f:
        job = json.load(f)
    if job.get("tune_overlay"):
        # 保存せずにtune_overlay.pyの値を当てて試し描きする（エディタ起動中でも比較できる）。
        import sys
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import tune_overlay
        tune_overlay.apply(save=False)
    out_dir = job["out_dir"]
    os.makedirs(out_dir, exist_ok=True)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    net = unreal.load_class(None, "/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C")
    gadgets = [net, net, net, net] if job.get("full_slots") else [net, None, None, None]
    for shot in job["shots"]:
        try:
            render(shot, out_dir, world, gadgets, shot.get("background", job.get("background", "")))
        except Exception as e:  # 1枚の失敗で残りの撮影を止めない
            unreal.log_error("[CRTRender] %s failed: %s" % (shot.get("name"), e))
    set_level(-1)
    unreal.log_warning("[CRTRender] COMPLETE")


try:
    main()
finally:
    if "-RetroQuit" in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
