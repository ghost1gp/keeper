"""Accesorios de la MP5 (MW19 / IW8): ahi el normal+gloss viaja en la semantica 0x9 y IW9_Base lo espera en la 0x4; sin eso quedaban negros.
Mismos ajustes que las piezas de fabrica (Scripts/fix_mp5_1210.py). Commandlet, despues de import_parts.py.
"""
import unreal, os
M = unreal.MaterialEditingLibrary; eal = unreal.EditorAssetLibrary; T = '/IWToUE/Shading/' ; n = 0
def tex(name):
    for m in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path('/IWToUE', True):
        if str(m.asset_name) == name: return m.get_asset()
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/'], True); white, black = tex('_white_multimask'), tex('_black_color')
for p in eal.list_assets('/Game/_main/placeholder/weapon/mpapa5/parts', True, False):
    mi = unreal.load_asset(p) if '/Materials/' in p else None
    if not isinstance(mi, unreal.MaterialInstanceConstant): continue
    tx = {str(t.parameter_info.name): t.parameter_value for t in mi.get_editor_property('texture_parameter_values')}
    if not tx.get('unk_semantic_0x9'): continue
    for k, v in (('unk_semantic_0x4', tx['unk_semantic_0x9']), ('unk_semantic_0xC', white), ('unk_semantic_0x8', black)): M.set_material_instance_texture_parameter_value(mi, k, v)
    M.set_material_instance_scalar_parameter_value(mi, 'Roughness Scale', 0.8 if any(s in mi.get_name() for s in ('upper', 'sight', 'barrel', 'mag')) else 1.0)
    M.update_material_instance(mi); f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p.split('.')[0][len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
    eal.save_loaded_asset(mi, False); n += 1
unreal.log_warning('[FE] materiales corregidos %d %s %s' % (n, white, black))
