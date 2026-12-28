"""Importa lo que junto equip_stage.py: clips de brazos (crudos), clips de cada objeto en su esqueleto (horneados), cuerpo, sonidos y texturas.
Commandlet, con -AllowCommandletAudio. Saltea lo que ya existe. Despues: fx_materials.py y setup_equipment.py.
"""
import unreal, json, os, re, shutil, sys, tempfile
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/equipment')
from equip_list import ARMS, AUDIO, ITEM, ITEMS, LOOPS, MESH, SOUNDS, STAGE, TEX, TP
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[EQUIP] ' + ' '.join(str(x) for x in a))
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s)
BODY = '/Game/_main/placeholder/agents/white_dummy/body_c_jup_mp_mike_28_LOD0/body_c_jup_mp_mike_28_LOD0.body_c_jup_mp_mike_28_LOD0'
skel = unreal.load_asset('/Game/_main/placeholder/anim/wp/mike4/vm_p01_ar_mike4_idle').get_editor_property('skeleton').get_path_name()


def clips(src, target, dst, keep_gun, raw, prefix=None):
    todo = [f for f in sorted(os.listdir(src)) if not eal.does_asset_exist('%s/%s' % (dst, f[:-7]))]
    if not todo: L(dst, 'ya estaba'); return
    tmp = tempfile.gettempdir().replace(os.sep, '/') + '/keeper_equip'  # el comando separa por espacios: la ruta no puede tenerlos
    shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    for f in todo: shutil.copy('%s/%s' % (src, f), tmp)
    run('cg_importKeepGun %d' % keep_gun); run('cg_importRaw %d' % raw); run('cg_importSmooth 1'); run('cg_importOnly ""')
    run('cg_importWeaponAnims %s %s %s' % (tmp, target, dst))
    shutil.rmtree(tmp, ignore_errors=True)
    L(dst, 'pedidos', len(todo), 'importados', sum(eal.does_asset_exist('%s/%s' % (dst, f[:-7])) for f in todo))
    if prefix: run('cg_resampleAnims %s 60 %s' % (dst, prefix)); run('cg_fixAnimTeleports %s 1 45 %s' % (dst, prefix))


def tasks(items):
    out = []
    for fn, dst, name in items:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=fn, destination_path=dst, destination_name=name, automated=True, save=True, replace_existing=False).items(): t.set_editor_property(k, v)
        out.append(t)
    if out: at.import_asset_tasks(out)
    return len(out)


clips(STAGE + '/anims/arms', skel, ARMS, 0, 1, 'vm_')
for k, it in ITEMS.items():
    m = '%s/%s/%s_LOD0' % (MESH, it['vm'], it['vm'])
    clips('%s/anims/item_%s' % (STAGE, k), '%s.%s_LOD0' % (m, it['vm']), ITEM, 0, 0)
clips(STAGE + '/anims/tp', BODY, TP, 1, 0)

todo, groups = [], {}
for folder, pat, group, top in SOUNDS:
    found = sorted((int(m.group(1)) if m.groups() else 0, f) for f in os.listdir(folder) for m in [re.fullmatch(pat, f[:-4])] if f.endswith('.wav') and m)
    if not found: L('FALTA sonido', group, folder, pat); continue
    series = '(' in pat.replace('(?:', '')
    for i, (_, f) in enumerate(found[:top], 1):
        n = '%s_%02d' % (group, i) if series else group
        if not eal.does_asset_exist('%s/%s' % (AUDIO, n)): todo.append(('%s/%s' % (folder, f), AUDIO, n))
    groups[group] = min(len(found), top)
L('sonidos', tasks(todo), 'grupos', len(groups))
for n in LOOPS:
    s = unreal.load_asset('%s/%s' % (AUDIO, n))
    if s and not s.get_editor_property('looping'): s.set_editor_property('looping', True); eal.save_loaded_asset(s, False)
    if not s: L('FALTA bucle', n)

info = json.load(open(STAGE + '/tex.json')); C = unreal.TextureCompressionSettings
L('texturas', tasks([('%s/tex/%s.png' % (STAGE, n), TEX, n) for n in info if not eal.does_asset_exist('%s/%s' % (TEX, n))]))
for n, i in info.items():
    t = unreal.load_asset('%s/%s' % (TEX, n))
    if not t: L('FALTA textura', n); continue
    want = dict(srgb=i['kind'] != 'n', compression_settings=C.TC_NORMALMAP if i['kind'] == 'n' else C.TC_BC7, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if i['kind'] == 'n' else unreal.TextureGroup.TEXTUREGROUP_EFFECTS,
                address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP, never_stream=n.startswith('T_fx_'))
    ch = {k: v for k, v in want.items() if t.get_editor_property(k) != v}
    if ch:
        for k, v in ch.items(): t.set_editor_property(k, v)
        eal.save_loaded_asset(t, False)
L('FIN')
