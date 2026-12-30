# Estudio de materiales: arma cada arma/agente en un nivel vacio, con luces fijas y exposicion manual, y saca fotos.
# Sirve para comparar antes/despues y contra capturas de MW. Uso: Scripts/materials/studio.ps1 -Tag antes [-Only AR15,white]
import unreal, os, math
OUT = os.environ['STUDIO_OUT'].replace('\\', '/'); ONLY = [x for x in os.environ.get('STUDIO_ONLY', '').split(',') if x]
V, R = unreal.Vector, unreal.Rotator
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LES.new_level('/Game/_GENERATED/_studio_tmp') if False else unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(W, 'r.TextureStreaming 0')
def con(c): unreal.SystemLibrary.execute_console_command(W, c)
def light(loc, look, inten, w, h, col=(1, 1, 1)):
    a = EAS.spawn_actor_from_class(unreal.RectLight, V(*loc), unreal.MathLibrary.find_look_at_rotation(V(*loc), V(*look)))
    c = a.get_component_by_class(unreal.RectLightComponent)
    for k, v in dict(mobility=unreal.ComponentMobility.MOVABLE, intensity_units=unreal.LightUnits.CANDELAS, intensity=inten, source_width=w, source_height=h, attenuation_radius=3000.0, barn_door_length=0.0).items(): c.set_editor_property(k, v)
    c.set_light_color(unreal.LinearColor(*col, 1)); return a
sky = EAS.spawn_actor_from_class(unreal.SkyLight, V(0, 0, 0)); sc = sky.get_component_by_class(unreal.SkyLightComponent)
for k, v in dict(mobility=unreal.ComponentMobility.MOVABLE, source_type=unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP, cubemap=unreal.load_asset('/Engine/MapTemplates/Sky/DaylightAmbientCubemap'), intensity=0.35, lower_hemisphere_is_black=False).items(): sc.set_editor_property(k, v)
sc.recapture_sky()
cube = unreal.load_asset('/Engine/BasicShapes/Plane')
def wall(y, z):   # fondo gris oscuro como el de la armeria
    a = EAS.spawn_actor_from_object(cube, V(0, y, z), R(roll=90, pitch=0, yaw=0)); a.set_actor_scale3d(V(12, 12, 1)); return a
def comps(a): return a.get_components_by_class(unreal.SkeletalMeshComponent)
def weapon(name):
    d = unreal.load_asset('/Game/_main/DA_Weapon_' + name); a = EAS.spawn_actor_from_class(unreal.MW19WeaponActor, V(0, 0, 100)); a.initialize_weapon(d)
    lo, hi = V(1e9, 1e9, 1e9), V(-1e9, -1e9, -1e9); mag = None
    for c in comps(a):
        c.set_editor_property('first_person_primitive_type', unreal.FirstPersonPrimitiveType.NONE); c.set_editor_property('only_owner_see', False); c.set_editor_property('owner_no_see', False)
        if c.does_socket_exist('j_ammo_01'): mag = c
        c.hide_bone_by_name('j_mag2', unreal.PhysBodyOp.PBO_NONE)
    rm = d.get_editor_property('mag_round_mesh'); n = 0
    if mag and rm and name == 'AR15':
        for i in range(1, 40):
            b = 'j_ammo_%02d' % i
            if mag.does_socket_exist(b) and str(mag.get_parent_bone(b)) == 'j_mag1':
                t = mag.get_socket_transform(b); s = EAS.spawn_actor_from_object(rm, t.translation, t.rotation.rotator()); s.set_actor_scale3d(t.scale3d); ROUNDS.append((a, s)); n += 1
    unreal.log('[STUDIO] %s comps %d rounds %d' % (name, len(comps(a)), n)); return a, mag
def agent(name, parts):
    out = []
    for p in parts:
        m = unreal.load_asset(p); a = EAS.spawn_actor_from_object(m, V(0, 0, 0)); out.append(a)
        if out[0] is not a:   # la cabeza va pegada por el hueso que comparte con el cuerpo
            b, c = comps(out[0])[0], comps(a)[0]
            for k in ('j_neck', 'j_spine4', 'j_head'):
                if b.does_socket_exist(k) and c.does_socket_exist(k):
                    T = c.get_socket_transform(k).inverse().multiply(b.get_socket_transform(k)); a.set_actor_transform(T, False, False); unreal.log('[STUDIO] cabeza por ' + k); break
    unreal.log('[STUDIO] %s %s' % (name, [str(a.get_actor_bounds(False)) for a in out])); return out
def meshes(folder):
    R_ = unreal.AssetRegistryHelpers.get_asset_registry(); r = []
    for x in unreal.EditorAssetLibrary.list_assets(folder, True, False):
        if '/Materials' in x or '/Textures' in x: continue
        o = unreal.load_asset(x)
        if isinstance(o, unreal.SkeletalMesh): r.append(x)
    return r
ROUNDS = []; SHOTS = []   # (nombre, que mostrar, camara, mira, fov)
A = '/Game/_main/placeholder/agents/'
def build():
    for w in ('AR15', 'Kastov762', 'MP5'):
        if ONLY and w not in ONLY: continue
        a, mag = weapon(w); o, e = a.get_actor_bounds(False); g = a.get_actor_location()
        rc = comps(a)[0]; f = rc.get_socket_location('tag_weapon') if rc.does_socket_exist('tag_weapon') else g
        m = mag.get_socket_location('j_mag1') if mag else f
        unreal.log('[STUDIO] %s centro %s ext %s j_mag1 %s' % (w, o, e, m))
        for side, sg in (('izq', -1), ('der', 1)):
            SHOTS.append((w + '_' + side, [a], V(m.x, m.y + sg * 100, m.z + 6), V(m.x, m.y, m.z + 6), 28.0))
        SHOTS.append((w + '_mag', [a], V(m.x, m.y - 45, m.z + 2), V(m.x, m.y, m.z - 6), 28.0))
        SHOTS.append((w + '_tras', [a], V(m.x - 62, m.y - 38, m.z + 38), V(m.x + 2, m.y, m.z + 6), 32.0))
    for n, fo in (('white', 'white_dummy'), ('red', 'red_dummy'), ('ghost', 'ghost'), ('milsim', 'specgru'), ('barrage', 'barrage'), ('thirst', 'thirst'), ('ghostc', 'ghostc'), ('bale', 'bale')):
        if ONLY and n not in ONLY: continue
        ms = [x for x in meshes(A + fo) if '/vm_' not in x and '_vm_' not in x]; ag = agent(n, ms)
        SHOTS.append((n + '_busto', ag, V(0, 0, 0), V(0, 0, 138), 30.0)); SHOTS.append((n + '_cabeza', ag, V(0, 0, 0), V(0, 0, 162), 14.0))
build()
ALL = {id(x): x for s in SHOTS for x in s[1]}
key = [light((-120, -170, 230), (0, 0, 110), 26, 120, 60), light((150, -150, 150), (0, 0, 105), 9, 60, 120, (.80, .88, 1)), light((60, 190, 240), (0, 0, 110), 26, 120, 40, (.85, .92, 1)), light((-150, 120, 120), (0, 0, 110), 8, 60, 120)]
cam = EAS.spawn_actor_from_class(unreal.CameraActor, V(0, 0, 0)); cc = cam.camera_component
pp = cc.get_editor_property('post_process_settings')
for k, v in dict(override_auto_exposure_method=True, auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL, override_auto_exposure_bias=True, auto_exposure_bias=float(os.environ.get('STUDIO_EV', '0')), override_auto_exposure_apply_physical_camera_exposure=True, auto_exposure_apply_physical_camera_exposure=False, override_bloom_intensity=True, bloom_intensity=0.2, override_motion_blur_amount=True, motion_blur_amount=0.0, override_vignette_intensity=True, vignette_intensity=0.0).items(): pp.set_editor_property(k, v)
cc.set_editor_property('post_process_settings', pp); cc.set_editor_property('constrain_aspect_ratio', False)
st = dict(i=-1, wait=0, task=None, t=0)
def frame():
    st['i'] += 1
    if st['i'] >= len(SHOTS): unreal.log('[STUDIO] fin'); unreal.unregister_slate_post_tick_callback(H); unreal.SystemLibrary.quit_editor(); return
    n, acts, c, look, fov = SHOTS[st['i']]
    for x in ALL.values():
        on = any(x == y for y in acts); x.set_is_temporarily_hidden_in_editor(not on); x.set_actor_hidden_in_game(not on)
        for y in x.get_attached_actors(): y.set_is_temporarily_hidden_in_editor(not on); y.set_actor_hidden_in_game(not on)
    for x, y in ROUNDS: on = any(x == z for z in acts); y.set_is_temporarily_hidden_in_editor(not on)
    if c.x == 0 and c.y == 0 and c.z == 0:   # agente: de frente (mira a -Y o +X segun la malla)
        ang = math.radians(float(os.environ.get('STUDIO_YAW', '-25'))); d = 210.0; c = V(look.x + d * math.cos(ang), look.y + d * math.sin(ang), look.z + 4)
    cam.set_actor_location_and_rotation(c, unreal.MathLibrary.find_look_at_rotation(c, look), False, False); cc.set_editor_property('field_of_view', fov)
    LES.pilot_level_actor(cam); unreal.EditorLevelLibrary.set_level_viewport_camera_info(c, unreal.MathLibrary.find_look_at_rotation(c, look)); st['wait'] = 40; st['task'] = None
def tick(dt):
    st['t'] += dt
    if st['t'] > 420: unreal.log_error('[STUDIO] tiempo agotado'); unreal.SystemLibrary.quit_editor(); return
    if st['i'] < 0:
        if st['t'] > 6: frame()
        return
    if st['i'] >= len(SHOTS): return
    if st['wait'] > 0: st['wait'] -= 1; return
    if st['task'] is None: st['task'] = unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + '/' + SHOTS[st['i']][0] + '.png', cam); return
    if st['task'].is_task_done(): frame()
H = unreal.register_slate_post_tick_callback(tick)
