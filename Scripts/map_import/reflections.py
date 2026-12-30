# Ghost (2026-12-30): capturas de reflexion de los mapas techados. Va DESPUES de la fase "level" de ue_import_map.py y en el editor con placa de
# video (no -nullrhi). Con r.ReflectionMethod 0 lo unico que se refleja es el SkyLight, tambien bajo techo: todo parecia mojado.
#   UnrealEditor.exe keeper.uproject -ExecCmds="py exec(open(r'...reflections.py').read())" -nosound -unattended    (MAPIMPORT_MAP=mp_m_king)
import unreal, os
MAP = os.environ['MAPIMPORT_MAP']; BR = float(os.environ.get('REFL_BRIGHT', '0.35'))
L = lambda s: unreal.log('[REFLPY] ' + s)
# techo: (medio x, medio y, medio z del galpon jugable, centro), y grilla de esferas (paso, radio) para que lo cercano se parezca a lo de al lado
CAP = {'mp_m_king':    dict(c=(0, 0, 350), e=(3400, 2300, 900), nx=4, ny=3),
       'mp_killhouse': dict(c=(-75, -190, 350), e=(2500, 4000, 900), nx=3, ny=5)}[MAP]
P = '/Game/Maps/%s/%s' % (MAP, MAP)
unreal.EditorLoadingAndSavingUtils.load_map(P)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.ReflectionCapture): eas.destroy_actor(a)
def put(cls, x, y, z, tag):
    a = eas.spawn_actor_from_class(cls, unreal.Vector(x, y, z)); a.set_actor_label(tag); a.set_folder_path('Lighting'); return a
c, e = CAP['c'], CAP['e']
b = put(unreal.BoxReflectionCapture, c[0], c[1], 260, 'Refl_Galpon'); b.set_actor_scale3d(unreal.Vector(e[0], e[1], e[2]))
cc = b.get_component_by_class(unreal.BoxReflectionCaptureComponent); cc.set_editor_property('box_transition_distance', 200.0); cc.set_editor_property('brightness', BR)
n = 1; sx, sy = 2 * e[0] / CAP['nx'], 2 * e[1] / CAP['ny']
for i in range(CAP['nx']):
    for j in range(CAP['ny']):
        s = put(unreal.SphereReflectionCapture, c[0] - e[0] + sx * (i + .5), c[1] - e[1] + sy * (j + .5), 230, 'Refl_%d_%d' % (i, j))
        k = s.get_component_by_class(unreal.SphereReflectionCaptureComponent); k.set_editor_property('influence_radius', max(sx, sy) * 0.95); k.set_editor_property('brightness', BR); n += 1
T = {'t': 0.0, 'paso': 0}     # recien puestas todavia no estan en la escena: se espera antes de hornear
def tick(dt):
    T['t'] += dt
    if T['paso'] == 0 and T['t'] > 12: T['paso'] = 1; unreal.SystemLibrary.execute_console_command(None, 'cg_buildReflections'); T['t'] = 0.0
    elif T['paso'] == 1 and T['t'] > 2:
        T['paso'] = 2
        f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + 'Maps/%s/%s' % (MAP, MAP)
        for x in ('.umap', '_BuiltData.uasset'):
            if os.path.exists(f + x): os.chmod(f + x, 0o666)
        L('%d capturas, guardado=%s' % (n, unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)))
        unreal.unregister_slate_post_tick_callback(H); unreal.SystemLibrary.quit_editor()
H = unreal.register_slate_post_tick_callback(tick)
