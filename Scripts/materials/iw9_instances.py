# Ghost (2026-12-27): instancias de arma. Ver Docs/IW9_MATERIALS.md.
import unreal, os
M = unreal.MaterialEditingLibrary; W = '/Game/_main/placeholder/weapon/'
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/'], True)
L = lambda s: unreal.log('[IW9I] ' + s); ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
def save(m):
    f = ROOT + m.get_path_name().split('.')[0][len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
    M.update_material_instance(m); L('%s guardado=%s' % (m.get_name(), unreal.EditorAssetLibrary.save_loaded_asset(m, False)))
# Culata AR15: usaba el material del MAPA (M_IW_Opaque) con la mascara de camuflaje (_cm) como gloss.
m = unreal.load_asset(W + 'mike4/att_vm_p01_ar_mike4_stock_v0_LOD0/Materials/wpn_p01_ar_mike4_stock_v0')
par = str(m.get_editor_property('parent').get_name())
if par != 'IW9_Base':
    t = {str(x.get_editor_property('parameter_info').get_editor_property('name')): x.get_editor_property('parameter_value') for x in m.get_editor_property('texture_parameter_values')}
    M.clear_all_material_instance_parameters(m); M.set_material_instance_parent(m, unreal.load_asset('/IWToUE/Shading/IW/IW9/IW9_Base'))
    M.set_material_instance_texture_parameter_value(m, 'unk_semantic_0x0', t['Color']); M.set_material_instance_texture_parameter_value(m, 'unk_semantic_0x4', t['Normal'])
    M.set_material_instance_scalar_parameter_value(m, 'Default Spec', 0.0); L('culata %s -> IW9_Base %s %s' % (par, t['Color'].get_name(), t['Normal'].get_name())); save(m)
# Receiver Kastov: Default Spec 1 apagaba el metal (el resto del arma lo tiene en 0). Cerrojo, pernos y desgaste son acero (alpha 255).
m = unreal.load_asset(W + 'kastov762/receiver/att_vm_p04_ar_akilo_rec_v0_LOD0/Materials/wpn_p04_ar_akilo_receiver_v0')
M.set_material_instance_scalar_parameter_value(m, 'Default Spec', 0.0); save(m)
# Ventana del cargador AR15
m = unreal.load_asset(W + 'mike4/att_vm_p01_ar_mike4_mag_v0_LOD0/Materials/wpn_p01_ar_mike4_mag_556n_trans_v0')
for k, v in dict([('Glass Opacity', 0.22), ('Glass Edge Opacity', 0.55), ('Glass Roughness', 1.6)]).items(): M.set_material_instance_scalar_parameter_value(m, k, v)
save(m)
# Cargador AR15: detras del vidrio hay una pared interior que mira hacia adentro (y = +-0.94; el vidrio esta en +-1.07). Con el
# master de doble cara se dibujaba del reves y tapaba los cartuchos. En MW es de una cara.
m = unreal.load_asset(W + 'mike4/att_vm_p01_ar_mike4_mag_v0_LOD0/Materials/wpn_p01_ar_mike4_mag_556n_v0')
b = m.get_editor_property('base_property_overrides'); b.set_editor_property('override_two_sided', True); b.set_editor_property('two_sided', False)
m.set_editor_property('base_property_overrides', b); save(m)
# Pulido (Ghost, 2026-12-30): el acero al 0,8 de rugosidad y un poco más de reflejo en lo gastado, para que cantos y guardamanos corten la luz.
# El polímero (culatas, empuñaduras, tapas de riel, cargadores plásticos) queda mate: es lo que separa un material del otro.
ACERO = {'kastov762': ('receiver', 'barrel', 'barhvy', 'brake', 'rail', '_mag_', 'xmag', 'stockwire'), 'mike4': ('receiver', 'barrel', 'barhvy', 'barlgt', 'barlong', 'barmidhvy', 'barshort', 'brake', 'sights', 'slingmount'),
         'mpapa5': ('upper', 'sight', 'suppressor', 'mag')}
for arma, partes in ACERO.items():
    for a in unreal.EditorAssetLibrary.list_assets(W + arma, True, False):
        if '/Materials/' not in a: continue
        m = unreal.load_asset(a)
        if not isinstance(m, unreal.MaterialInstanceConstant) or not m.get_editor_property('parent') or m.get_editor_property('parent').get_name() != 'IW9_Base': continue
        if arma == 'mpapa5' and 'mpapa5' not in m.get_name(): continue
        acero = any(x in m.get_name() for x in partes)
        M.set_material_instance_scalar_parameter_value(m, 'Roughness Scale', 0.8 if acero else 1.0)
        M.set_material_instance_scalar_parameter_value(m, 'Rough Specular', 0.5 if acero else 0.38)
        save(m)
L('fin')
