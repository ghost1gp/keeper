"""Importa los operadores que preparo operators_stage.py (.cast, con el importador del plugin IWToUE) a /Game/_main/placeholder/agents/<clave>.
Necesita el editor completo (el plugin abre el editor de cada malla). Saltea lo que ya existe. Despues: operators_setup.py (materiales y Data Asset).
"""
import unreal, os, sys
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/frontend')
from operators_list import OPERATORS, PARTS, STAGE
A = '/Game/_main/placeholder/agents/'; L = lambda *a: unreal.log_warning('[OPER] ' + ' '.join(str(x) for x in a))
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools(); only = os.environ.get('OPER_ONLY', '')
unreal.SystemLibrary.execute_console_command(None, 'cg_importSilent 1')
for key in OPERATORS:
    for part in PARTS:
        name = f'{key}_{part}'; dst = A + key; final = f'{dst}/{name}/{name}_LOD0'
        if (only and only not in name) or eal.does_asset_exist(final): continue
        t = unreal.AssetImportTask(); t.filename = f'{STAGE}/{key}/{name}/{name}_LOD0.cast'; t.destination_path = dst; t.destination_name = name; t.automated = True; t.save = True; t.replace_existing = False
        if not os.path.exists(t.filename): L('falta', t.filename); continue
        at.import_asset_tasks([t]); L(name, eal.does_asset_exist(final))
    eal.save_directory(A + key, True, True)
unreal.SystemLibrary.execute_console_command(None, 'cg_importSilent 0'); L('FIN')
unreal.SystemLibrary.quit_editor()
