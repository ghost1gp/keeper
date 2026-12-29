"""Vida al estar quieto: idles de cuerpo (sdr_mp_stand_idle01-04), gestos de las manos (vm_p01_ar_mike4_fidget_*) y sus sonidos.
Commandlet, con -AllowCommandletAudio. Origen: Saved/ref/idle_life/{tp,arms,snd}. Carga los gestos en las armas de clase AR (M4 y Kastov): la MP5 no
lleva, IW no trae gestos ni sonidos de subfusil."""
import unreal, os, re, shutil, stat, tempfile
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[IDLE] ' + ' '.join(str(x) for x in a))
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s)
P = unreal.Paths; full = lambda d: P.convert_relative_path_to_full(d)
SRC = full(P.project_saved_dir()) + 'ref/idle_life'
BODY = '/Game/_main/placeholder/agents/white_dummy/body_c_jup_mp_mike_28_LOD0/body_c_jup_mp_mike_28_LOD0.body_c_jup_mp_mike_28_LOD0'
ARMS = '/Game/_main/placeholder/anim/wp/mike4'; TP = '/Game/_main/placeholder/anim/tp'; SND = '/Game/_main/audio/foley/fidget'
skel = unreal.load_asset(ARMS + '/vm_p01_ar_mike4_idle').get_editor_property('skeleton').get_path_name()


def clips(src, target, dst, keep_gun, raw):
    todo = [f for f in sorted(os.listdir(src)) if not eal.does_asset_exist('%s/%s' % (dst, f[:-7]))]
    if not todo: return
    tmp = tempfile.mkdtemp()  # la consola corta en los espacios de la ruta
    for f in todo: shutil.copy('%s/%s' % (src, f), tmp)
    for c in ('KeepGun %d' % keep_gun, 'Raw %d' % raw, 'Smooth 1', 'Only ""'): run('cg_import' + c)
    run('cg_importWeaponAnims %s %s %s' % (tmp.replace(os.sep, '/'), target, dst)); shutil.rmtree(tmp, ignore_errors=True)
    L(dst, 'pedidos', len(todo), 'importados', sum(eal.does_asset_exist('%s/%s' % (dst, f[:-7])) for f in todo))


clips(SRC + '/tp', BODY, TP, 1, 0)
clips(SRC + '/arms', skel, ARMS, 0, 1)
run('cg_resampleAnims %s 60 vm_p01_ar_mike4_fidget' % ARMS)

todo = []
for f in sorted(os.listdir(SRC + '/snd')):
    if eal.does_asset_exist('%s/%s' % (SND, f[:-4])): continue
    t = unreal.AssetImportTask()
    for k, v in dict(filename='%s/snd/%s' % (SRC, f), destination_path=SND, destination_name=f[:-4], automated=True, save=True, replace_existing=False).items(): t.set_editor_property(k, v)
    todo.append(t)
if todo: at.import_asset_tasks(todo)
sounds = lambda size: [unreal.load_asset(a.split('.')[0]) for a in sorted(eal.list_assets(SND)) if 'fidget_' + size in a]
L('sonidos', len(sounds('large')), len(sounds('small')))

# Cuadro (a 30 por segundo) de cada nota ps_wfoly_plr_ar_fidget_* de los clips; los de apuntando no suenan.
NOTES = {'large_01': (0, 20), 'large_02': (4,), 'large_03': (3,), 'small_01': (10,), 'small_02': (11,), 'small_03': (8,)}
VOLUME = 0.35
clip = lambda n: unreal.load_asset('%s/vm_p01_ar_mike4_fidget_%s' % (ARMS, n))


def save(a):
    f = full(P.project_content_dir()) + a.get_path_name().split('.')[0][len('/Game/'):] + '.uasset'
    os.chmod(f, os.stat(f).st_mode | stat.S_IWRITE)  # los de LFS bajan de solo lectura
    L(a.get_name(), 'guardado', eal.save_loaded_asset(a, False))


for anims, gun in (('DA_Anims_M4', 'DA_Weapon_AR15'), ('DA_Anims_Kastov762', 'DA_Weapon_Kastov762')):
    a = unreal.load_asset('/Game/_main/' + anims); w = unreal.load_asset('/Game/_main/' + gun)
    a.set_editor_property('fidgets', [clip('small_0%d' % i) for i in (1, 2, 3)])
    a.set_editor_property('fidgets_large', [clip('large_0%d' % i) for i in (1, 2, 3)])
    a.set_editor_property('fidgets_ads', [clip('%s_0%d_ads' % (s, i)) for s in ('small', 'large') for i in (1, 2, 3)])
    cues = [c for c in w.get_editor_property('action_sounds') if '_fidget_' not in str(c.get_editor_property('clip_name'))]
    L(gun, 'volumenes de lo que ya suena', sorted({round(c.get_editor_property('volume'), 2) for c in cues}))
    for n, frames in NOTES.items():
        for f in frames:
            c = unreal.MW19ActionSoundCue()
            c.import_text('(ClipName="vm_p01_ar_mike4_fidget_%s",Time=%.4f,Volume=%.2f,Sounds=(%s))' % (n, f / 30.0, VOLUME, ','.join('"%s"' % s.get_path_name() for s in sounds(n[:5]))))
            cues.append(c)
    w.set_editor_property('action_sounds', cues)
    save(a); save(w)
