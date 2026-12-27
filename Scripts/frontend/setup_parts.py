"""Data Assets de los accesorios de la armeria: pieza + icono oficial + multiplicadores, y clase/descripcion/piezas de cada arma.
Commandlet; se puede volver a correr. Antes: import_parts.py (mallas) y parts_icons (abajo, los .dds pasan a .png con parts_stage.py --icons).
Los multiplicadores son criterio propio (keeper no usa los numeros de MW19): cada mejora paga con otra cosa. La recarga no se toca.
"""
import unreal, os, sys
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/frontend')
from parts_list import SETS, STAGE
W, MAIN, ICONS = '/Game/_main/placeholder/weapon/', '/Game/_main/', '/Game/_main/ui/armory/parts'
L = lambda *a: unreal.log_warning('[PARTS] ' + ' '.join(str(x) for x in a))
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools(); S = unreal.WeaponPartSlot
def full(p): return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p[len('/Game/'):] + '.uasset'
def writable(p):
    if os.path.exists(full(p)): os.chmod(full(p), 0o666)

# recoil, spread, ads (tiempo), mov, rango (x), veloc. de bala, sprint a disparo, control, vaiven, mov. en ADS, balas
K = dict(r='recoil_multiplier', s='spread_multiplier', a='ads_speed_multiplier', m='movement_speed_multiplier', d='damage_range_multiplier', v='bullet_velocity_multiplier', f='action_to_fire_multiplier', c='recoil_control_multiplier', w='idle_sway_multiplier', n='ads_move_speed_multiplier', b='magazine_capacity_bonus')
BAR = dict(barshort=('Cañón corto', dict(r=1.06, a=.93, m=1.02, d=.88, v=.90, f=.95)), barlight=('Cañón liviano', dict(r=1.04, a=.95, m=1.02, d=.95)), barlong=('Cañón largo', dict(r=.98, a=1.08, m=.98, d=1.18, v=1.15)),
           barhvy=('Cañón pesado', dict(r=.90, a=1.08, m=.98, d=1.08, v=1.08)), barhvyshort=('Cañón pesado corto', dict(r=.95, a=1.01, d=.95, v=.95)), barmidhvy=('Cañón medio', dict(r=.94, a=1.04, d=1.05, v=1.04)),
           barhvy02=('Cañón con guardamanos RIS', dict(r=.93, a=1.05, m=.99, d=1.05, w=.92)), barhvylong=('Cañón largo de RPK', dict(r=.88, a=1.14, m=.96, d=1.22, v=1.18)))
GUNS = {
    'mike4': dict(da='AR15', cls='ASSAULT_RIFLE', desc='Fusil automático versátil. Controlando la ráfaga rinde muy bien a distancia.', base=dict(BARREL='DA_wp_M4_barrel', GRIP='DA_wp_M4_grip', MAGAZINE='DA_wp_M4_mag', STOCK='DA_wp_M4_stock'), icon='p01_ar_mike4_%s_v0',
        basei=dict(BARREL=('Cañón de fábrica', 'barrel'), GRIP=('Empuñadura de fábrica', 'pistolgrip'), MAGAZINE=('Cargador de 30', 'mag'), STOCK=('Culata de fábrica', 'stock')),
        parts=dict({k: ('BARREL',) + BAR[k] for k in ('barshort', 'barlight', 'barlong', 'barhvy', 'barhvyshort', 'barmidhvy')},
            xmag=('MAGAZINE', 'Cargador de 45', dict(a=1.04, m=.98, b=15)), xmaglrg=('MAGAZINE', 'Cargador de 60', dict(a=1.09, m=.96, f=1.05, b=30)),
            grpass=('GRIP', 'Empuñadura de asalto', dict(a=.95, f=.95, r=1.03)), grpskel=('GRIP', 'Empuñadura esqueleto', dict(a=.93, m=1.01, r=1.05)), grpsn=('GRIP', 'Empuñadura de precisión', dict(r=.95, w=.85, a=1.04)), grpstdy=('GRIP', 'Empuñadura estable', dict(r=.94, c=1.08, f=1.05)), grptac=('GRIP', 'Empuñadura táctica', dict(r=.97, f=.93, w=1.08)),
            stockl=('STOCK', 'Culata liviana', dict(a=.95, m=1.02, n=1.06, r=1.04)), stockno=('STOCK', 'Sin culata', dict(a=.88, m=1.04, f=.92, r=1.18, w=1.3, s=1.1)), stocktac=('STOCK', 'Culata táctica', dict(r=.93, w=.80, a=1.04, m=.99)))),
    'kastov762': dict(da='Kastov762', cls='ASSAULT_RIFLE', desc='Fusil de calibre pesado. Pega fuerte y patea en la misma medida: ráfagas cortas.', base=dict(BARREL='DA_wp_Kastov762_barrel', GRIP='DA_wp_Kastov762_grip', MAGAZINE='DA_wp_Kastov762_mag', STOCK='DA_wp_Kastov762_Stock'), icon='p04_ar_akilo_%s_v0',
        basei=dict(BARREL=('Cañón de fábrica', 'barrel'), GRIP=('Empuñadura de fábrica', 'pstlgrp'), MAGAZINE=('Cargador de 30', 'mag'), STOCK=('Culata de fábrica', 'stock')),
        parts=dict({k: ('BARREL',) + BAR[k] for k in ('barhvyshort', 'barhvy', 'barhvy02', 'barhvylong')},
            smag=('MAGAZINE', 'Cargador de 20', dict(a=.95, m=1.02, f=.95, b=-10)), xmag=('MAGAZINE', 'Cargador de 40', dict(a=1.04, m=.98, b=10)),
            gripass=('GRIP', 'Empuñadura de asalto', dict(a=.95, f=.95, r=1.03)), gripstdy=('GRIP', 'Empuñadura estable', dict(r=.94, c=1.08, f=1.05)), griptac=('GRIP', 'Empuñadura táctica', dict(r=.97, f=.93, w=1.08)),
            stockh=('STOCK', 'Culata pesada', dict(r=.89, w=.75, a=1.08, m=.97)), stocktac=('STOCK', 'Culata táctica', dict(r=.93, w=.80, a=1.04, m=.99)), stocktac02=('STOCK', 'Culata táctica regulable', dict(r=.95, w=.88, a=1.02)), stockwire=('STOCK', 'Culata de alambre', dict(a=.94, m=1.02, n=1.06, r=1.05)))),
    'mpapa5': dict(da='MP5', cls='SMG', desc='Subfusil de 9 mm muy controlable. Domina en interiores y pierde fuerza a media distancia.', base=dict(BARREL='DA_wp_MP5_barrel', MAGAZINE='DA_wp_MP5_mag', STOCK='DA_wp_MP5_stock'), icon='p02_sm_mpapa5_%s_v0',
        basei=dict(BARREL=('Cañón de fábrica', 'barrel'), MAGAZINE=('Cargador de 30', 'mag'), STOCK=('Culata de fábrica', 'stockno')),
        parts=dict(barshort=('BARREL',) + BAR['barshort'], mag_xmag=('MAGAZINE', 'Cargador de 45', dict(a=1.04, m=.98, b=15)),
            stock_fullstock=('STOCK', 'Culata fija', dict(r=.92, w=.80, a=1.05, m=.98)), stock_nostock=('STOCK', 'Sin culata', dict(a=.88, m=1.04, f=.92, r=1.18, w=1.3, s=1.1)),
            pistolgrip_tape=('GRIP', 'Cinta granulada', dict(r=.95, a=1.02)), pistolgrip_tape02=('GRIP', 'Cinta punteada', dict(f=.93, a=.97, r=1.02)), pistolgrip_tape03=('GRIP', 'Cinta engomada', dict(c=1.08, w=.90, f=1.03)))),
}
MP5_ICON = dict(mag_xmag='xmag', stock_fullstock='stock', stock_nostock='stockno', pistolgrip_tape='pstlgrp', pistolgrip_tape02='pstlgrp', pistolgrip_tape03='pstlgrp')
SOCKET = dict(BARREL='tag_barrel_attach', GRIP='tag_pistolgrip_attach', MAGAZINE='tag_mag_attach', STOCK='tag_stock_attach')

def icon(name):
    n = 'icon_attachment_' + name; p = '%s/%s' % (ICONS, n)
    if not eal.does_asset_exist(p):
        t = unreal.AssetImportTask(); t.filename = '%s/icons/%s.png' % (STAGE, n); t.destination_path = ICONS; t.automated = True; t.save = False
        if not os.path.exists(t.filename): L('falta icono', t.filename); return None
        at.import_asset_tasks([t]); x = unreal.load_asset(p)
        for a, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, srgb=True).items(): x.set_editor_property(a, v)
        eal.save_loaded_asset(x, False)
    return unreal.load_asset(p)

def name_icon(d, text, ic):
    d.set_editor_property('display_name', text); d.set_editor_property('icon', icon(ic))

for gun, (src, pat, names) in SETS.items():
    G = GUNS[gun]; avail = []; short = G['da']
    for slot, da in G['base'].items():
        writable(MAIN + da); d = unreal.load_asset(MAIN + da); nm, ic = G['basei'][slot]; name_icon(d, nm, G['icon'] % ic); L(da, eal.save_loaded_asset(d, False))
    for n in names:
        slot, nm, mul = G['parts'][n]; mesh = '%s%s/parts/%s/%s_LOD0' % (W, gun, pat % n, pat % n); da = 'DA_wp_%s_%s' % (short, n); p = MAIN + 'parts/' + da
        m = unreal.load_asset(mesh)
        if not m: L('FALTA', mesh); continue
        if eal.does_asset_exist(p): writable(p); d = unreal.load_asset(p)
        else:
            f = unreal.DataAssetFactory(); f.set_editor_property('data_asset_class', unreal.WeaponPartDataAsset); d = at.create_asset(da, MAIN + 'parts', unreal.WeaponPartDataAsset, f)
        base = unreal.load_asset(MAIN + G['base'][slot]) if slot in G['base'] else None
        d.set_editor_property('slot', getattr(S, slot)); d.set_editor_property('part_mesh', m)
        d.set_editor_property('attach_to_slot', base.get_editor_property('attach_to_slot') if base else S.RECEIVER); d.set_editor_property('attach_socket_name', base.get_editor_property('attach_socket_name') if base else SOCKET[slot])
        if base: d.set_editor_property('relative_offset', base.get_editor_property('relative_offset'))
        for k, prop in K.items(): d.set_editor_property(prop, mul.get(k, 0 if k == 'b' else 1.0))
        name_icon(d, nm, G['icon'] % (MP5_ICON.get(n, n) if gun == 'mpapa5' else n)); L(da, eal.save_loaded_asset(d, False)); avail.append(d)
    q = MAIN + 'DA_Weapon_' + short; writable(q); w = unreal.load_asset(q)
    w.set_editor_property('available_parts', avail); w.set_editor_property('weapon_class', getattr(unreal.MW19WeaponClass, G['cls'])); w.set_editor_property('description', G['desc']); L(q, len(avail), eal.save_loaded_asset(w, False))
L('FIN')
