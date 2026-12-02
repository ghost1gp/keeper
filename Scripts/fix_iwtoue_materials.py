"""Arregla los masters de IWToUE (Plugins/IWToUE/Content/Shading/IW).

1. IW8_*, IW9_Eye/Glass/Hair/Skin y T10_* fueron copiados de otro plugin (SeImporter) y siguen apuntando a
   /SeImporter/Shading/... (NOG-Convert y texturas por defecto) que no existe en el proyecto: la llamada a la
   funcion queda vacia y el material no compila. Config/DefaultEngine.ini tiene un CoreRedirect
   /SeImporter/ -> /IWToUE/; aca se cargan y se vuelven a guardar para que la referencia quede directa.
2. IW9_Base / IW9_Cloth: el parametro de la textura NOG (unk_semantic_0x4) tenia sampler Color (sRGB) pero
   IWToUE importa las NOG en lineal (sRGB off) -> "sampler type mismatch" y la instancia cae al material por
   defecto. Se pasa a Linear Color con _identitypackednog (lineal, normal plana) por defecto.

Lanzar: UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=D:/Unreal Projects/keeper/Scripts/fix_iwtoue_materials.py
"""
import unreal, os

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.scan_paths_synchronous(['/IWToUE/'], True)
L = lambda s: unreal.log_warning('[IWFIX] ' + s)
ROOT = '/IWToUE/Shading/IW/'
plugin_content = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_plugins_dir()), 'IWToUE', 'Content')


def writable(asset_path):
    rel = asset_path.split('.')[0][len('/IWToUE/'):]
    fn = os.path.join(plugin_content, rel + '.uasset')
    if os.path.exists(fn):
        os.chmod(fn, 0o666)


opt = unreal.AssetRegistryDependencyOptions(True, True, True, True, True)
fixed = 0
for p in eal.list_assets(ROOT, True, False):
    m = eal.load_asset(p)
    if not isinstance(m, (unreal.Material, unreal.MaterialFunction)):
        continue
    pk = p.split('.')[0]
    deps = [str(d) for d in (ar.get_dependencies(pk, opt) or [])]
    fn_disk = os.path.join(plugin_content, pk[len('/IWToUE/'):] + '.uasset')
    old = ['/SeImporter/'] if b'/SeImporter/' in open(fn_disk, 'rb').read() else []   # el registro ya aplica el redirect
    changed = False
    broken = False
    for e in unreal.ObjectIterator(unreal.MaterialExpressionMaterialFunctionCall):
        if e.get_outer() == m:
            fn = e.get_editor_property('material_function')
            L('%s funcion -> %s' % (m.get_name(), fn.get_path_name() if fn else None))
            broken = broken or fn is None
    if broken:   # sin el redirect activo guardariamos la llamada vacia: no tocar
        L('NO SE GUARDA %s: funcion sin resolver (revisar [CoreRedirects])' % pk)
        continue
    if m.get_name() in ('IW9_Base', 'IW9_Cloth'):
        for e in unreal.ObjectIterator(unreal.MaterialExpressionTextureSampleParameter2D):
            if e.get_outer() == m and str(e.get_editor_property('parameter_name')) == 'unk_semantic_0x4':
                e.set_editor_property('texture', eal.load_asset('/IWToUE/Shading/BaseTextures/_identitypackednog'))
                e.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
                changed = True
                L('%s: NOG -> Linear Color (default srgb=%s)' % (m.get_name(), e.get_editor_property('texture').get_editor_property('srgb')))
    if old or changed:   # resave: deja grabada la referencia redirigida
        writable(pk)
        if isinstance(m, unreal.Material):
            mel.recompile_material(m)
        ok = eal.save_loaded_asset(m, False)
        fixed += 1
        L('%s guardado=%s (antes apuntaba a %s)' % (pk, ok, old))
ar.scan_paths_synchronous(['/IWToUE/'], True)
for p in eal.list_assets(ROOT, True, False):
    pk = p.split('.')[0]
    fn_disk = os.path.join(plugin_content, pk[len('/IWToUE/'):] + '.uasset')
    bad = os.path.exists(fn_disk) and b'/SeImporter/' in open(fn_disk, 'rb').read()
    if bad:
        L('SIGUE ROTO %s -> %s' % (pk, bad))
L('masters corregidos %d' % fixed)
L('FIN')
