"""Accesorios de IW que ofrece la armeria, por arma: carpeta de origen, patron del nombre y piezas."""
ASSETS = 'D:/Unreal Assets'; STAGE = 'D:/Unreal Projects/keeper/Saved/MapImport/parts'
SETS = {
    'mike4': ('M4 - V00 - Standard', 'att_vm_p01_ar_mike4_%s_v0', ['barshort', 'barlight', 'barlong', 'barhvy', 'barhvyshort', 'barmidhvy', 'xmag', 'xmaglrg', 'grpass', 'grpskel', 'grpsn', 'grpstdy', 'grptac', 'stockl', 'stockno', 'stocktac']),
    'kastov762': ('Kastov 762 - V00 - Standard', 'att_vm_p04_ar_akilo_%s_v0', ['barhvy', 'barhvy02', 'barhvylong', 'barhvyshort', 'smag', 'xmag', 'gripass', 'gripstdy', 'griptac', 'stockh', 'stocktac', 'stocktac02', 'stockwire']),
    'mpapa5': ('MP5 - V00 - Standard', 'attachment_vm_sm_mpapa5_%s', ['barshort', 'mag_xmag', 'stock_fullstock', 'stock_nostock', 'pistolgrip_tape', 'pistolgrip_tape02', 'pistolgrip_tape03']),
}
# Modelos sueltos de IW (no son piezas de la armeria): (carpeta o .7z, modelos). Van a /Game/_main/placeholder/weapon/<clave>/. Los .7z se abren en Saved/MapImport/equip_src.
L, T = ASSETS + '/Lethals MW/', ASSETS + '/Tacticals MW/'
EXTRA = [
    ('knife', ASSETS + '/Combat Knife 01 - V00 Default', ['att_vm_p33_me_tac_knife01_v0']),
    ('equip', L + 'Frag Grenade - V00 - Standard.7z', ['offhand_2h_vm_grenade_frag_v0', 'projectile_grenade_frag_v0']),
    ('equip', L + 'Semtex.7z', ['offhand_2h_vm_grenade_semtex_v0', 'projectile_grenade_semtex_v0_mp']),
    ('equip', L + 'Throwing Knife.7z', ['offhand_2h_vm_throwing_knife_v0', 'projectile_throwing_knife_v0_mp']),
    ('equip', T + 'Flash Grenade - V000 - Standard.7z', ['offhand_1h_vm_grenade_flash_v0', 'projectile_grenade_flash_v0_mp']),
    ('equip', T + 'Stun Grenade - V0000 - Default.7z', ['offhand_1h_vm_grenade_concussion_v0', 'projectile_grenade_concussion_v0_mp']),
    ('equip', T + 'Smoke Grenade.7z', ['offhand_1h_vm_grenade_smoke_v0', 'projectile_grenade_smoke_v0_mp']),
]
