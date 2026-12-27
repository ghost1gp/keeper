"""Clips del escuadron del inicio y de operadores (frontend_mp_*, Saved/ref/fe_anims) sobre el cuerpo de keeper.
Editor completo. El importador consume la carpeta: se le pasa una copia."""
import unreal, shutil
def full(d): return unreal.Paths.convert_relative_path_to_full(d)
BODY = '/Game/_main/placeholder/agents/white_dummy/body_c_jup_mp_mike_28_LOD0/body_c_jup_mp_mike_28_LOD0.body_c_jup_mp_mike_28_LOD0'
DST = '/Game/_main/placeholder/anim/frontend'; SRC = full(unreal.Paths.project_saved_dir()) + 'ref/fe_anims'; TMP = full(unreal.Paths.project_intermediate_dir()) + 'fe_anims_tmp'
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s)
run('cg_importKeepGun 1'); run('cg_importRaw 0')
shutil.rmtree(TMP, ignore_errors=True); shutil.copytree(SRC, TMP)
run('cg_importWeaponAnims %s %s %s' % (TMP, BODY, DST)); shutil.rmtree(TMP, ignore_errors=True)
for a in unreal.EditorAssetLibrary.list_assets(DST):
    x = unreal.load_asset(a)
    if isinstance(x, unreal.AnimSequence): unreal.log_warning('[FE] %s %.2f s' % (x.get_name(), x.get_play_length()))
