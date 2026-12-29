"""Clips de la cara de IW (Saved/ref/face_anims) sobre el esqueleto de la cabeza. Commandlet.

- iw9_mp_facial_*: estados en partida (idle, aim, fire_ads, reload, run, pain, angry, death, talk, infil).
- chr_menu_* / iw9_fe_* / fe_lobby_*: los mismos clips del cuerpo en el menu; de ellos UMW19FaceMeshComponent usa solo los huesos de la cara.
Sin suavizado: un pestaneo dura 2 a 4 cuadros."""
import unreal, shutil, tempfile, os
def full(d): return unreal.Paths.convert_relative_path_to_full(d)
HEAD = '/Game/_main/placeholder/agents/ghost/head_c_jup_mp_ghost_22_LOD0/head_c_jup_mp_ghost_22_LOD0.head_c_jup_mp_ghost_22_LOD0'
DST = '/Game/_main/placeholder/anim/face'
run = lambda s: unreal.SystemLibrary.execute_console_command(None, s)
run('cg_importSmooth 0'); run('cg_importRaw 0'); run('cg_importKeepGun 0')
tmp = os.path.join(tempfile.mkdtemp(), 'face')      # la consola corta en los espacios de la ruta del proyecto
shutil.copytree(full(unreal.Paths.project_saved_dir()) + 'ref/face_anims', tmp)
run('cg_importWeaponAnims %s %s %s' % (tmp.replace(os.sep, '/'), HEAD, DST)); shutil.rmtree(os.path.dirname(tmp), ignore_errors=True)
run('cg_importSmooth 1')
