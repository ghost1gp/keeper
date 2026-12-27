"""Importa lo que junto melee_stage.py: clips de brazos (crudos, 60 Hz, sin saltos), clips del cuerpo y sonidos.
Commandlet, con -AllowCommandletAudio. Saltea lo que ya existe. Despues: setup_melee.py.
"""
import unreal, os, re, shutil, sys, tempfile
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/melee')
from melee_list import ARMS, AUDIO, SOUNDS, STAGE, TP, WP
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[MELEE] ' + ' '.join(str(x) for x in a))
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s)
BODY = '/Game/_main/placeholder/agents/white_dummy/body_c_jup_mp_mike_28_LOD0/body_c_jup_mp_mike_28_LOD0.body_c_jup_mp_mike_28_LOD0'
ref = unreal.load_asset(WP + 'mike4/vm_p01_ar_mike4_idle'); skel = ref.get_editor_property('skeleton').get_path_name(); L('esqueleto de los brazos', skel)


def clips(src, target, dst, keep_gun, raw, prefix=None):
    todo = [f for f in sorted(os.listdir(src)) if not eal.does_asset_exist('%s/%s' % (dst, f[:-7]))]
    if not todo: L(dst, 'ya estaba'); return
    tmp = tempfile.gettempdir().replace(os.sep, '/') + '/keeper_melee'  # el comando separa por espacios: la ruta no puede tenerlos
    shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    for f in todo: shutil.copy('%s/%s' % (src, f), tmp)
    run('cg_importKeepGun %d' % keep_gun); run('cg_importRaw %d' % raw); run('cg_importSmooth 1'); run('cg_importOnly ""')
    run('cg_importWeaponAnims %s %s %s' % (tmp, target, dst))
    shutil.rmtree(tmp, ignore_errors=True)
    L(dst, 'pedidos', len(todo), 'importados', sum(eal.does_asset_exist('%s/%s' % (dst, f[:-7])) for f in todo))
    if prefix: run('cg_resampleAnims %s 60 %s' % (dst, prefix)); run('cg_fixAnimTeleports %s 1 45 %s' % (dst, prefix))


for gun in ARMS:
    pre = dict(mike4='vm_p01_ar_mike4_melee', mpapa5='vm_sm_mpapa5_gun_butt', kastov762='vm_ar_akilo47_gun_butt').get(gun, 'vm_')
    clips('%s/anims/arms_%s' % (STAGE, gun), skel, WP + gun, 0, 1, pre)
clips(STAGE + '/anims/tp', BODY, TP, 1, 0)

tasks = []
for d, pat in SOUNDS:
    for f in sorted(os.listdir(d)):
        n = os.path.splitext(f)[0]
        if not f.endswith('.wav') or not re.fullmatch(pat, n) or eal.does_asset_exist('%s/%s' % (AUDIO, n)): continue
        t = unreal.AssetImportTask()
        for k, v in dict(filename='%s/%s' % (d, f), destination_path=AUDIO, destination_name=n, automated=True, save=True, replace_existing=False).items(): t.set_editor_property(k, v)
        tasks.append(t)
at.import_asset_tasks(tasks); L('sonidos', len(tasks), 'en la carpeta', len(eal.list_assets(AUDIO)))
L('FIN')
