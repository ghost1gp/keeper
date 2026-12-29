"""Arma los puños y el cuchillo (DA_Weapon_Fists / DA_Weapon_Knife con su juego de clips) y les pone el culatazo a las armas de fuego.
Commandlet; antes, melee_stage.py y melee_import.py (clips, modelos y sonidos). Quitar el solo-lectura de los .uasset que toca.

De dónde sale cada número:
  cuchillo   tabla de sym.gg del Combat Knife de MW3 (captura de Ghost, 2026-12-27) y, en lo que ella no trae (agachado, alcance por
             postura, 0,8 / 1,1 s entre golpes), la ficha KNIFE / MELEE que mandó antes. Donde las dos hablan de lo mismo manda la tabla.
  culatazo   daño y alcance estimados (dos golpes para bajar a alguien, como dice la guía oficial de MW19); los tiempos son las marcas de
             los clips de IW: silbido, impacto (viewmodel_large) y manos otra vez en el arma (ik_in_end).
  puños      daño estimado; tiempos de los clips; se mueven como el cuchillo (no hay ficha).
"""
import unreal
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[MELEE] ' + ' '.join(str(x) for x in a))
WP, SND, F = '/Game/_main/placeholder/anim/wp/', '/Game/_main/audio/melee/', 1 / 30.0
LOCO = ('walk', 'jog', 'sprint', 'super_sprint')


def clip(folder, name):
    p = '%s%s/%s' % (WP, folder, name) if not name.startswith('../') else WP + name[3:]
    if not EAL.does_asset_exist(p):
        L('FALTA clip', p)
        return None
    return unreal.load_asset(p)


def trip(folder, base, l=None, r=None):
    t = unreal.MW19AnimTriplet()  # sus campos no se dejan escribir sueltos (EditDefaultsOnly)
    t.import_text('(%s)' % ','.join('%s="%s"' % (f, c.get_path_name()) for f, c in ((f, clip(folder, n)) for f, n in (('Base', base), ('PoseL', l), ('PoseR', r)) if n) if c))
    return t


def data_asset(name, cls):
    p = '/Game/_main/' + name
    if EAL.does_asset_exist(p): return unreal.load_asset(p)
    fac = unreal.DataAssetFactory()
    fac.set_editor_property('data_asset_class', cls)
    return AT.create_asset(name, '/Game/_main', cls, fac)


def anim_set(name, folder, pre, hit, miss, fatal):
    a = data_asset(name, unreal.WeaponAnimSet)
    # Reposo: la pose + idle_active (respiración, dedos). La capa que no se usa lleva el clip que suma cero (ver melee_stage.py).
    a.set_editor_property('idle', trip(folder, pre + 'idle', pre + 'idle_active', '../fists/vm_fists_zero_additive'))
    for s in LOCO:
        a.set_editor_property(s + '_loop', trip(folder, pre + 'idle', pre + s + '_loop', pre + s + '_offset_additive'))
        for d in LOCO:
            if s != d: a.set_editor_property('%s_to_%s' % (s, d), trip(folder, pre + 'idle', '%s%s_to_%s' % (pre, s, d), pre + s + '_offset_additive'))
    for x in ('raise', 'raise_first', 'raise_quick', 'drop', 'drop_quick', 'inspect'):
        src = x if EAL.does_asset_exist(WP + folder + '/' + pre + x) else x.replace('_quick', '')
        a.set_editor_property(x, trip(folder, pre + src))
    for prop, names in (('melee_hit_variants', hit), ('melee_miss_variants', miss), ('melee_fatal_variants', fatal)):
        a.set_editor_property(prop, [trip(folder, pre + n) for n in names])
    EAL.save_loaded_asset(a, False)
    return a


def cue(clipname, frame, sound, vol=1.0):
    p = SND + sound
    if not EAL.does_asset_exist(p):
        L('FALTA sonido', p)
        return None
    c = unreal.MW19ActionSoundCue()
    c.import_text('(ClipName="%s",Time=%f,Sounds=("%s"),Volume=%f)' % (clipname, frame * F, unreal.load_asset(p).get_path_name(), vol))
    return c


def melee_stats(**kw):
    m = unreal.MW19MeleeStats()
    for k, v in kw.items(): m.set_editor_property(k, v)
    return m


ABOUT = {'DA_Weapon_Knife': 'Hoja corta de acero con mango de compuesto. Un solo tajo alcanza, y se corre más rápido que con cualquier arma de fuego.',
         'DA_Weapon_Fists': 'Sin nada en las manos: rápido para moverse, pero hacen falta dos golpes.'}


def weapon(name, title, mesh, anims, icon, melee, cues):
    w = data_asset(name, unreal.WeaponReceiverDataAsset)
    w.set_editor_property('weapon_name', unreal.Text(title))
    w.set_editor_property('description', unreal.Text(ABOUT.get(name, '')))
    w.set_editor_property('weapon_class', unreal.MW19WeaponClass.MELEE)
    w.set_editor_property('receiver_mesh', unreal.load_asset(mesh) if mesh else None)
    w.set_editor_property('arms_anim_set', anims)
    w.set_editor_property('hud_icon', unreal.load_asset('/Game/_main/ui/hud/weapons/' + icon))
    w.set_editor_property('has_left_hand_grip', False)
    w.set_editor_property('hip_viewmodel_fov', 85.0)  # el encuadre de MW19 a cg_fov 90 (medido con la MP5 y la M4): entran las dos manos
    w.set_editor_property('base_magazine_capacity', 1)
    w.set_editor_property('action_sounds', [c for c in cues if c])
    w.set_editor_property('melee', melee)
    st = w.get_editor_property('stats')
    mob = st.get_editor_property('mobility')
    # m/s medidos en el gráfico de movimiento de la tabla (±0,005; calibrado con el 6,216 que muestra). Agachado: la ficha.
    for k, v in dict(move_speed=5.16, crouch_speed=3.0, sprint_speed=6.216, super_sprint_speed=7.46, super_sprint_duration_sec=3.5, strafe_speed=3.61,
                     strafe_speed_multiplier=0.70, back_speed_multiplier=0.77, ads_move_speed=3.72, ads_strafe_speed_multiplier=0.80, ads_back_speed_multiplier=0.88).items():
        mob.set_editor_property(k, v)
    st.set_editor_property('mobility', mob)
    han = st.get_editor_property('handling')
    for k, v in dict(ads_time_ms=150.0, ads_out_time_ms=150.0, sprint_to_fire_ms=120.0, super_sprint_to_fire_ms=180.0, raise_time_ms=600.0, drop_time_ms=533.0).items():
        han.set_editor_property(k, v)
    st.set_editor_property('handling', han)
    w.set_editor_property('stats', st)
    EAL.save_loaded_asset(w, False)
    L(title, melee.export_text())


K = unreal.MW19MeleeKind
num = lambda p, n: ['%s%02d' % (p, i) for i in range(1, n + 1)]

# ---------------- Puños ----------------
P = 'vm_fists_'
fists = anim_set('DA_Anims_Fists', 'fists', P, num('melee_hit_', 8), num('melee_miss_', 8), num('melee_fatal_', 2))
weapon('DA_Weapon_Fists', 'Puños', None, fists, 'hud_icon_weapon_me_fist',
       melee_stats(kind=K.FISTS, damage=50.0, attack_time=0.6, alternate_attack_time=0.6, swing_time=5 * F, hit_time=7 * F, sound_set='fist', sound_material=''),
       [cue(P + 'raise', 1, 'iw9_melee_fists_raise', 0.6), cue(P + 'raise_first', 2, 'iw9_melee_fists_raise', 0.6)] +
       [cue(P + 'inspect', f, 'iw9_me_fists_inspect_%02d' % (i + 1), 0.6) for i, f in enumerate((3, 36, 76, 93))])

# ---------------- Cuchillo ----------------
P = 'vm_p33_me_tac_knife_'
knife = anim_set('DA_Anims_Knife', 'knife', P, num('stab_', 2), num('swipe_', 3), num('stab_', 2))
INSPECT = dict(zip(('01a', '01b', '01c', '01d', '02a', '02b', '03a', '03b', '04a', '04b', '05', '06a', '06b'), (1, 16, 25, 34, 50, 71, 88, 104, 119, 146, 189, 216, 243)))
weapon('DA_Weapon_Knife', 'Cuchillo de combate', '/Game/_main/placeholder/weapon/knife/att_vm_p33_me_tac_knife01_v0/att_vm_p33_me_tac_knife01_v0_LOD0', knife, 'hud_icon_weapon_me_knife',
       melee_stats(kind=K.KNIFE, damage=150.0, stand_range=1.27, crouch_range=1.22, prone_range=0.91, alternate_range=1.27, lunge_range=1.27, attack_time=0.8, alternate_attack_time=1.1,
                   swing_time=1 * F, hit_time=7.5 * F, sound_set='knife', sound_material=''),
       [cue(P + 'raise', 4, 'iw9_knife_raise_01'), cue(P + 'raise_first', 2, 'iw9_knife_pullout_01', 0.7)] +
       [cue(P + 'inspect', f, 'iw9_weap_knife_inspect_' + n) for n, f in INSPECT.items()])

# ---------------- Culatazo de las armas de fuego ----------------
# (juego de clips, carpeta, prefijo, cuántos hay de cada uno); armas: sonidos de IW por tamaño y material, y fin = manos de vuelta en el arma
SETS = (('DA_Anims_M4', 'mike4', 'vm_p01_ar_mike4_melee_', 3, 2, 1), ('DA_Anims_MP5', 'mpapa5', 'vm_sm_mpapa5_gun_butt_', 3, 3, 2), ('DA_Anims_Kastov762', 'kastov762', 'vm_ar_akilo47_gun_butt_', 3, 3, 2))
for name, folder, pre, h, m, k in SETS:
    a = unreal.load_asset('/Game/_main/' + name)
    for prop, names in (('melee_hit_variants', num(pre + 'hit_', h)), ('melee_miss_variants', num(pre + 'miss_', m)), ('melee_fatal_variants', num(pre + 'fatal_', k))):
        a.set_editor_property(prop, [trip(folder, n) for n in names])
    EAL.save_loaded_asset(a, False)
    L(name, 'culatazo', h, m, k)
for name, size, mat, end in (('DA_Weapon_AR15', 'gun_lrg', 'polymer', 27), ('DA_Weapon_MP5', 'gun_med', 'polymer', 29), ('DA_Weapon_Kastov762', 'gun_lrg', 'steel', 30)):
    if not EAL.does_asset_exist('/Game/_main/' + name):
        L('no está', name)
        continue
    w = unreal.load_asset('/Game/_main/' + name)
    w.set_editor_property('melee', melee_stats(kind=K.GUN, damage=50.0, attack_time=end * F, alternate_attack_time=end * F, swing_time=4 * F, hit_time=7 * F, sound_set=size, sound_material=mat))
    EAL.save_loaded_asset(w, False)
    L(name, w.get_editor_property('arms_anim_set').get_name(), w.get_editor_property('melee').export_text())
L('FIN')
