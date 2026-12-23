"""Read-only: actor class histogram and gadget/archive related actors in a lobby level. Writes Logs/ue_survey_lobby_classes.json."""
import os, json, collections, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = os.environ.get('HUBGATE_LEVEL', '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
hist, hits = collections.Counter(), []
for a in ea.get_all_level_actors():
    cls = a.get_class().get_name()
    hist[cls] += 1
    lab = a.get_actor_label()
    if any(k in (lab + cls).lower() for k in ('gadget', 'archive', 'encyc', 'portal', 'gate', 'sign')):
        o, e = a.get_actor_bounds(False)
        hits.append([lab, cls, str(a.get_folder_path()), [round(v) for v in (o.x, o.y, o.z)], [round(v) for v in (e.x, e.y, e.z)],
                     round(a.get_actor_rotation().yaw)])
open(os.path.join(ROOT, 'Logs', 'ue_survey_lobby_classes_%s.json' % LEVEL.rsplit('/', 1)[1]), 'w').write(
    json.dumps({'level': unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_path_name(),
                'hist': hist.most_common(), 'hits': hits}, indent=0))
unreal.log_warning('[HubGate] classes COMPLETE')
