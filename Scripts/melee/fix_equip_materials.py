"""Los modelos vm_ de las granadas comparten texturas con el proyectil, pero su lista de imagenes nombra otro material y el importador los
deja sin texturas (gris). Copia las del proyectil. Commandlet, despues de Scripts/frontend/import_parts.py. Se puede volver a correr.
"""
import unreal, os
M = unreal.MaterialEditingLibrary; eal = unreal.EditorAssetLibrary; W = '/Game/_main/placeholder/weapon/equip/'
L = lambda *a: unreal.log_warning('[EQ] ' + ' '.join(str(x) for x in a))
PAIRS = {'offhand_2h_vm_grenade_frag_v0': 'projectile_grenade_frag_v0', 'offhand_2h_vm_grenade_semtex_v0': 'projectile_grenade_semtex_v0_mp',
         'offhand_1h_vm_grenade_flash_v0': 'projectile_grenade_flash_v0_mp', 'offhand_1h_vm_grenade_smoke_v0': 'projectile_grenade_smoke_v0_mp'}
def inst(folder):
    return [a for a in (unreal.load_asset(p) for p in eal.list_assets(W + folder + '/', True, False) if '/Materials/' in p) if isinstance(a, unreal.MaterialInstanceConstant)]
for vm, pr in PAIRS.items():
    src = next((m for m in inst(pr) if m.get_editor_property('texture_parameter_values')), None)
    for mi in inst(vm):
        if not src or mi.get_editor_property('texture_parameter_values'): L(vm, mi.get_name(), 'ya tenia texturas' if src else 'SIN ORIGEN'); continue
        for t in src.get_editor_property('texture_parameter_values'): M.set_material_instance_texture_parameter_value(mi, t.parameter_info.name, t.parameter_value)
        for t in src.get_editor_property('scalar_parameter_values'): M.set_material_instance_scalar_parameter_value(mi, t.parameter_info.name, t.parameter_value)
        M.update_material_instance(mi); eal.save_loaded_asset(mi, False); L(vm, mi.get_name(), 'texturas de', src.get_name())
# El cuchillo arrojadizo en la mano trae capas de 1 x 1 pixel (192, 189, 149) que el maestro toma como color: quedaba verde palido.
# El que vuela tiene las mismas dos texturas buenas y nada mas: el mismo material para los dos.
vm = unreal.load_asset(W + 'offhand_2h_vm_throwing_knife_v0/offhand_2h_vm_throwing_knife_v0_LOD0'); pr = unreal.load_asset(W + 'projectile_throwing_knife_v0_mp/projectile_throwing_knife_v0_mp_LOD0')
good = pr.get_editor_property('materials')[0].get_editor_property('material_interface'); slots = []
for s in vm.get_editor_property('materials'):
    c = s.copy(); c.set_editor_property('material_interface', good); slots.append(c)
vm.set_editor_property('materials', slots); eal.save_loaded_asset(vm, False)
L('cuchillo', vm.get_editor_property('materials')[0].get_editor_property('material_interface').get_name())
# Aviso si a otro objeto le quedaron capas de 1 pixel.
for f in eal.list_assets(W, True, False):
    mi = unreal.load_asset(f) if '/Materials/' in f and '/Textures/' not in f else None
    if not isinstance(mi, unreal.MaterialInstanceConstant): continue
    tiny = [str(t.parameter_info.name) for t in mi.get_editor_property('texture_parameter_values') if isinstance(t.parameter_value, unreal.Texture2D) and t.parameter_value.blueprint_get_size_x() <= 4]
    L('capas de 1 px' if tiny else 'limpio', f.split('/')[-3], mi.get_name(), len(tiny))
L('FIN')
