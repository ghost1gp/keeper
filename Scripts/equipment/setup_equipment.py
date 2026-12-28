"""Arma el equipo arrojadizo: DA_Equip_<Nombre> (fragmentacion, semtex, cuchillo, cegadora, aturdidora, humo), los juegos de clips de las que van
con las dos manos (DA_Anims_Equip_<Nombre>) y las submezclas SMX_World / SMX_Direct (oido aturdido) y SMX_Blast (explosiones).
Commandlet (con -AllowCommandletAudio); antes, equip_stage.py y equip_import.py. Config/DefaultEngine.ini tiene que decir
[/Script/Engine.AudioSettings] BaseDefaultSubmix=/Game/_main/audio/mix/SMX_World.SMX_World

De donde sale cada numero (Docs/EQUIPMENT.md):
  manos      marcas de los clips de IW (cuadros a 30 por segundo) y el video 2026-12-26 22-41-39 de MW19 (145-148 s), cuadro por cuadro.
  volumenes  el mismo video: cada sonido de la semtex ubicado por correlacion con su archivo (anilla -6,3 dB, tiro -11,8, titilar -19).
  mechas     video E7stg5wlWf4 (MWII 2022): 3,5 s desde la anilla; semtex 2,0 desde el tiro; tacticas 1,5.
  dano       fragmentacion y semtex: 140 en el centro, 75 en el borde, 8 m (datos de Warzone 2020, motor de MW19).
"""
import unreal, sys
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/equipment')
from equip_list import ARMS, AUDIO, ITEM, ITEMS, MESH
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[EQSET] ' + ' '.join(str(x) for x in a))
UI, MIX, F = '/Game/_main/ui/equipment/', '/Game/_main/audio/mix', 1 / 30.0
ZERO = '/Game/_main/placeholder/anim/wp/fists/vm_fists_zero_additive'
LOCO = ('walk', 'jog', 'sprint', 'super_sprint')
K, PH = unreal.MW19EquipmentKind, 'Stow In Hold Throw Cancel Return'.split()


def get(path):
    if not path or not EAL.does_asset_exist(path):
        L('FALTA', path)
        return None
    return unreal.load_asset(path)


def data_asset(name, cls):
    p = '/Game/_main/' + name
    if EAL.does_asset_exist(p): return unreal.load_asset(p)
    fac = unreal.DataAssetFactory()
    fac.set_editor_property('data_asset_class', cls)
    return AT.create_asset(name, '/Game/_main', cls, fac)


def trip(base, l=None, r=None):
    t = unreal.MW19AnimTriplet()  # sus campos no se dejan escribir sueltos (EditDefaultsOnly)
    t.import_text('(%s)' % ','.join('%s="%s"' % (f, c.get_path_name()) for f, c in ((f, get(n)) for f, n in (('Base', base), ('PoseL', l), ('PoseR', r)) if n) if c))
    return t


def anim_set(name, pre, clips):
    """Dos manos: Raise = sacar y quitar la anilla, reposo = sostener, golpe al aire = tirar, Drop = guardar. No tiene clips de caminar:
    va la misma pose con su respiracion (el vaiven de la camara y del cuerpo la mueven igual)."""
    a = data_asset('DA_Anims_Equip_' + name, unreal.WeaponAnimSet)
    hold = lambda: trip(ARMS + '/' + pre + 'idle', ARMS + '/' + pre + 'idle_active', ZERO)
    a.set_editor_property('idle', hold())
    for s in LOCO:
        a.set_editor_property(s + '_loop', hold())
        for d in LOCO:
            if s != d: a.set_editor_property('%s_to_%s' % (s, d), hold())
    for x in ('raise', 'raise_first', 'raise_quick'): a.set_editor_property(x, trip(ARMS + '/' + pre + 'hold_fire'))
    a.set_editor_property('melee_miss_variants', [trip(ARMS + '/' + pre + 'fire')])
    a.set_editor_property('melee_hit_variants', [trip(ARMS + '/' + pre + 'fire')])
    if 'cancel' in clips:
        for x in ('drop', 'drop_quick'): a.set_editor_property(x, trip(ARMS + '/' + pre + 'cancel'))
    EAL.save_loaded_asset(a, False)
    return a


def cue(phase, frame, group, vol, n=0):
    """n = cuantas variantes numeradas (0 = archivo suelto)."""
    paths = [AUDIO + '/' + group] if not n else ['%s/%s_%02d' % (AUDIO, group, i) for i in range(1, n + 1)]
    snd = [s for s in map(get, paths) if s]
    c = unreal.MW19EquipCue()
    c.set_editor_property('phase', getattr(unreal.MW19EquipPhase, phase.upper()))
    c.set_editor_property('time', frame * F)
    c.set_editor_property('sounds', snd)
    c.set_editor_property('volume', vol)
    return c


def hide(phase, frame, bone='None'):
    h = unreal.MW19EquipHide()
    h.set_editor_property('bone', bone)
    h.set_editor_property('phase', getattr(unreal.MW19EquipPhase, phase.upper()))
    h.set_editor_property('time', frame * F)
    return h


# Dos manos: baja el arma 0,12 s, sale la anilla en el cuadro 12, suelta en el 9 y a los 0,435 s de soltar empieza a volver el arma (medido en la semtex).
TWO = dict(show_time=0.0, pin_time=12 * F, quick_in_time=12 * F, release_time=9 * F, recover_time=9 * F + 0.435, cancel_time=0.2)
GRENADE = dict(throw_speed=2540.0, throw_up=330.0, gravity=2032.0, bounce=0.36, slide=0.68, spin_rate=2.2, impact_damage=10.0)
BLAST = dict(inner_damage=140.0, outer_damage=75.0, damage_radius=800.0)
PIN, TOSS = 0.48, 0.26

DEFS = {
    'Frag': dict(item='frag', kind=K.FRAG, icon='frag', title='Granada de fragmentación', text='Granada de fragmentación que se puede cocinar: la mecha corre desde que sale la anilla.',
                 nums=dict(TWO, **GRENADE, **BLAST, radius=3.5, fuse=3.5, cookable=True),
                 cues=[('In', 1, 'grenade_pin_frag', PIN, 2), ('In', 1, 'grenade_pin_frag_cloth', PIN), ('Throw', 9, 'grenade_frag_throw', TOSS)], hides=[]),
    'Semtex': dict(item='semtex', kind=K.SEMTEX, icon='semtex', title='Semtex', text='Explosivo pegajoso con temporizador: se adhiere a lo primero que toca.',
                   nums=dict(TWO, **GRENADE, **BLAST, radius=3.0, fuse=2.0, sticks=True),
                   cues=[('In', 1, 'grenade_pin_semtex', PIN), ('In', 1, 'grenade_pin_semtex_cloth', PIN), ('Throw', 9, 'grenade_pin_semtex_fire', TOSS)], hides=[]),
    'ThrowingKnife': dict(item='knife', kind=K.THROWING_KNIFE, icon='throwing_knife', title='Cuchillo arrojadizo', text='Cuchillo que mata de un golpe y se puede recuperar.',
                          nums=dict(TWO, pin_time=0.3, quick_in_time=0.35, release_time=0.1, recover_time=0.535, throw_speed=3800.0, throw_up=120.0, gravity=1270.0, bounce=0.25, slide=0.55,
                                    radius=2.0, spin_rate=5.0, fuse=0.0, sticks=True, impact_damage=150.0),
                          cues=[('In', 3, 'iw9_weap_throwing_knife_pullout_blade', 0.4, 3), ('In', 3, 'iw9_weap_throwing_knife_pullout_cloth', 0.25, 3),
                                ('Throw', 3, 'iw9_weap_throwing_knife_throw_blade', 0.35, 3), ('Throw', 3, 'iw9_weap_throwing_knife_throw_cloth', 0.25, 3)], hides=[]),
    # Una mano. La anilla, la espoleta y la cuchara las esconde el clip de tirar (marcas hide de IW); al guardar desaparece todo el objeto.
    'Flash': dict(item='flash', kind=K.FLASH, icon='flash', title='Granada cegadora', text='Ciega y ensordece a los enemigos.',
                  nums=dict(GRENADE, show_time=9 * F, pin_time=14 * F, quick_in_time=14 * F, release_time=9 * F, throw_blend_out=(26 * F, 31 * F), radius=3.0, fuse=1.5, stun_radius=1371.6),
                  cues=[('In', 1, 'grenade_pin_flash', PIN), ('In', 1, 'grenade_pin_flash_cloth', PIN), ('Throw', 9, 'grenade_pin_flash_fire', TOSS, 2)],
                  hides=[('Throw', 0, 'j_ring'), ('Throw', 1, 'j_pin'), ('Throw', 4, 'j_spoon'), ('Cancel', 3)]),
    'Stun': dict(item='concussion', kind=K.STUN, icon='stun', title='Granada aturdidora', text='Frena el movimiento y la puntería de los enemigos.',
                 nums=dict(GRENADE, show_time=8 * F, pin_time=15 * F, quick_in_time=15 * F, release_time=9 * F, throw_blend_out=(26 * F, 28 * F), radius=3.0, fuse=1.5, stun_radius=1300.5),
                 cues=[('In', 1, 'grenade_pin_concussion', PIN), ('In', 1, 'grenade_pin_concussion_cloth', PIN), ('Throw', 9, 'grenade_pin_concussion_throw', TOSS, 2)],
                 hides=[('Throw', 4, 'j_ring1'), ('Throw', 4, 'j_pin_base1'), ('Throw', 5, 'j_pin_bend_dn1'), ('Throw', 5, 'j_pin_bend_up1'), ('Throw', 6, 'j_spoon'), ('Cancel', 5)]),
    'Smoke': dict(item='smoke', kind=K.SMOKE, icon='smoke', title='Granada de humo', text='Levanta una cortina de humo que tapa la vista.',
                  nums=dict(GRENADE, show_time=8 * F, pin_time=15 * F, quick_in_time=15 * F, release_time=10 * F, throw_blend_out=(25 * F, 28 * F), radius=3.2, fuse=1.5),
                  cues=[('In', 1, 'grenade_pin_smoke', PIN), ('In', 1, 'grenade_pin_smoke_cloth', PIN), ('Throw', 6, 'grenade_smoke_fire', TOSS, 2)],
                  hides=[('Throw', 0, 'j_pin'), ('Throw', 0, 'j_ring'), ('Throw', 4, 'j_spoon'), ('Cancel', 5)]),
}
ONE = dict(recover_time=24 * F, cancel_time=5 * F, cancel_blend_out=(6 * F, 11 * F))
RENAME = dict(cookable='cookable', sticks='sticks')

for name, d in DEFS.items():
    it = ITEMS[d['item']]
    a = data_asset('DA_Equip_' + name, unreal.MW19EquipmentDataAsset)
    lethal = it['two'] == 1
    mesh = lambda n: get('%s/%s/%s_LOD0' % (MESH, n, n))
    a.set_editor_property('display_name', unreal.Text(d['title']))
    a.set_editor_property('description', unreal.Text(d['text']))
    a.set_editor_property('slot', unreal.MW19EquipmentSlot.LETHAL if lethal else unreal.MW19EquipmentSlot.TACTICAL)
    a.set_editor_property('kind', d['kind'])
    a.set_editor_property('max_count', 1)
    a.set_editor_property('icon', get(UI + 'hud_icon_equipment_' + d['icon']))
    a.set_editor_property('icon_color', get(UI + 'icon_equipment_' + d['icon']))
    a.set_editor_property('two_handed', lethal)
    a.set_editor_property('view_mesh', mesh(it['vm']))
    a.set_editor_property('projectile_mesh', mesh(it['proj']))
    a.set_editor_property('arms_anim_set', anim_set(name, it['pre'], it['clips']) if lethal else None)
    phases = dict(in_='hold_fire', hold='idle', throw='fire', cancel='cancel') if lethal else dict(in_='in', hold='loop', throw='out_toss', cancel='out_cancel')
    for ph, c in phases.items():
        prop = ph.rstrip('_').capitalize() + 'Clip'  # nombres de C++: el de Python le saca el "In" a InClip
        clip = '%s%s' % (it['pre'], c)
        have = c in it['clips']
        a.set_editor_property(prop, get(ARMS + '/' + clip) if have else None)
        a.set_editor_property(prop + 'Gun', get(ARMS + '/' + clip + '_r') if have and not lethal else None)
        a.set_editor_property(prop + 'Item', get(ITEM + '/' + clip) if have and EAL.does_asset_exist(ITEM + '/' + clip) else None)
    for k, v in dict({} if lethal else ONE, **d['nums']).items():
        a.set_editor_property(RENAME.get(k, k), unreal.Vector2D(*v) if isinstance(v, tuple) else v)
    a.set_editor_property('cues', [cue(*c) for c in d['cues']])
    a.set_editor_property('hides', [hide(*h) for h in d['hides']])
    EAL.save_loaded_asset(a, False)
    L(name, 'in %.2f hold %.2f throw %.2f' % tuple(c.get_play_length() if c else -1 for c in (a.get_editor_property(p + 'Clip') for p in ('In', 'Hold', 'Throw'))), 'suelta', round(a.get_editor_property('release_time'), 3))


# ---------------- Submezclas ----------------
def submix(name):
    p = MIX + '/' + name
    if EAL.does_asset_exist(p): return unreal.load_asset(p)
    s = AT.create_asset(name, MIX, unreal.SoundSubmix, unreal.SoundSubmixFactory())
    EAL.save_loaded_asset(s, False)
    L('creada', p)
    return s


world, direct, blast = submix('SMX_World'), submix('SMX_Direct'), submix('SMX_Blast')
if world.get_editor_property('auto_disable'):
    # Dormida no engancha a sus hijas: los buses de las armas y de las explosiones quedaban mudos hasta que sonara algo directo en ella.
    world.set_editor_property('auto_disable', False); EAL.save_loaded_asset(world, False)
MASTER = '/Engine/EngineSounds/Submixes/MasterSubmixDefault.MasterSubmixDefault'
if direct.get_editor_property('parent_submix') != unreal.load_asset(MASTER):
    # ParentSubmix es de solo lectura desde Python: lo cambia el comando del juego.
    unreal.SystemLibrary.execute_console_command(None, 'snd_setSubmixParent %s %s' % (direct.get_path_name(), MASTER))
    EAL.save_loaded_asset(direct, False)
if blast.get_editor_property('parent_submix') != world:
    unreal.SystemLibrary.execute_console_command(None, 'snd_setSubmixParent %s %s' % (blast.get_path_name(), world.get_path_name()))
    EAL.save_loaded_asset(blast, False)
tone = get(AUDIO + '/weap_flashbang_tone')
if tone and tone.get_editor_property('sound_submix_object') != direct:
    tone.set_editor_property('sound_submix_object', direct)
    tone.set_editor_property('enable_base_submix', True)
    EAL.save_loaded_asset(tone, False)
L('SMX_World padre', world.get_editor_property('parent_submix'), '| SMX_Direct padre', direct.get_editor_property('parent_submix'), '| FIN')
