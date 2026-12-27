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
L('FIN')
