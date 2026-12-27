"""El MP5 mostraba la silueta de la M4 (aviso de arma en el piso y armeria): icono propio de MW19."""
import unreal
k = unreal.AssetImportTask(); k.filename = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/hud_icon_weapon_sm_mpapa5.png'
k.destination_path = '/Game/_main/ui/hud/weapons'; k.automated = True; k.replace_existing = True; k.save = False; unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([k])
t = unreal.load_asset('/Game/_main/ui/hud/weapons/hud_icon_weapon_sm_mpapa5'); d = unreal.load_asset('/Game/_main/DA_Weapon_MP5'); unreal.log_warning('[FE] icono antes %s' % d.get_editor_property('hud_icon'))
for a, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, srgb=True).items(): t.set_editor_property(a, v)
unreal.EditorAssetLibrary.save_loaded_asset(t, False); d.set_editor_property('hud_icon', t); unreal.log_warning('[FE] guardado %s' % unreal.EditorAssetLibrary.save_loaded_asset(d, False))
