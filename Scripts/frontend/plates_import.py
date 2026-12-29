"""Importa los fondos de las paginas de operadores y de armamentos (Saved/MapImport/fe_ops/T_FE_*.png) a /Game/Maps/frontend/Textures
y la lamina del cuerpo de la ficha (T_Ficha_Cuerpo.png) a /Game/_main/ui. Commandlet."""
import unreal, os, glob
SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/fe_ops/'; 
for f in sorted(glob.glob(SRC + 'T_FE_*.png') + glob.glob(SRC + 'T_Ficha_*.png')):
    DST = '/Game/Maps/frontend/Textures' if 'T_FE_' in f else '/Game/_main/ui'
    n = os.path.splitext(os.path.basename(f))[0]; disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + DST[6:] + '/' + n + '.uasset'
    if os.path.exists(disk): os.chmod(disk, 0o666)
    t = unreal.AssetImportTask(); t.filename = f; t.destination_path = DST; t.destination_name = n; t.automated = True; t.replace_existing = True; t.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); a = unreal.load_asset(DST + '/' + n)
    a.set_editor_property('srgb', True); a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7); a.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    a.set_editor_property('never_stream', True); a.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP); a.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    unreal.log_warning('[FE] %s %dx%d guardado %s' % (n, a.blueprint_get_size_x(), a.blueprint_get_size_y(), unreal.EditorAssetLibrary.save_loaded_asset(a, False)))
