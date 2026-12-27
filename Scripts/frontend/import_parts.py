"""Importa los accesorios de IW que preparo parts_stage.py (.cast, con el importador del plugin IWToUE) y sus iconos oficiales.
Necesita el editor completo, no un commandlet: el plugin abre el editor de cada malla. Saltea lo que ya existe.
Despues: setup_parts.py (Data Assets). Ver Docs/FRONTEND.md.
"""
import unreal, os, sys
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/frontend')
from parts_list import SETS, STAGE, EXTRA
W = '/Game/_main/placeholder/weapon/'
L = lambda *a: unreal.log_warning('[PARTS] ' + ' '.join(str(x) for x in a))
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools(); only = os.environ.get('PARTS_ONLY', '')
unreal.SystemLibrary.execute_console_command(None, 'cg_importSilent 1')
for gun, name, sub in [(g, pat % n, '/parts') for g, (_, pat, names) in SETS.items() for n in names] + [(g, n, '') for g, _, names in EXTRA for n in names]:
    dst = W + gun + sub; final = '%s/%s/%s_LOD0' % (dst, name, name)
    if (only and only not in name) or eal.does_asset_exist(final): continue
    t = unreal.AssetImportTask(); t.filename = '%s/%s/%s/%s_LOD0.cast' % (STAGE, gun, name, name); t.destination_path = dst; t.destination_name = name; t.automated = True; t.save = True; t.replace_existing = False
    if not os.path.exists(t.filename): L('falta', t.filename); continue
    at.import_asset_tasks([t]); L(name, eal.does_asset_exist(final))
eal.save_directory(W, True, True)
unreal.SystemLibrary.execute_console_command(None, 'cg_importSilent 0'); L('FIN')
unreal.SystemLibrary.quit_editor()
