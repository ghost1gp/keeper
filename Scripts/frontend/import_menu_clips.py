"""Clips del menu (operadores, vestuario, armeria) de MWIII sobre el cuerpo de keeper: importa los .seanim que haya en Saved/ref/fe_anims2.
Commandlet. El importador consume la carpeta y no acepta espacios en la ruta: se le pasa una copia en la carpeta temporal."""
import unreal, os, shutil, tempfile
BODY = '/Game/_main/placeholder/agents/white_dummy/body_c_jup_mp_mike_28_LOD0/body_c_jup_mp_mike_28_LOD0.body_c_jup_mp_mike_28_LOD0'
DST = '/Game/_main/placeholder/anim/frontend'; SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'ref/fe_anims2'
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s); eal = unreal.EditorAssetLibrary
tmp = tempfile.mkdtemp(prefix='fecl_').replace(os.sep, '/'); new = [f for f in os.listdir(SRC) if not eal.does_asset_exist('%s/%s' % (DST, os.path.splitext(f)[0]))]
for f in new: shutil.copy(SRC + '/' + f, tmp)
run('cg_importKeepGun 1'); run('cg_importRaw 0'); run('cg_importWeaponAnims %s %s %s' % (tmp, BODY, DST)); shutil.rmtree(tmp, ignore_errors=True)
for f in new:
    x = unreal.load_asset('%s/%s' % (DST, os.path.splitext(f)[0]))
    unreal.log_warning('[FE] %s %s' % (os.path.splitext(f)[0], '%.2f s' % x.get_play_length() if x else 'NO SE IMPORTO'))
