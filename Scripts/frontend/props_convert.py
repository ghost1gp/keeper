"""Utileria del galpon del menu (cajas, valijas, bidones, carretes) exportada con Wraith/Greyhound de varios juegos -> OBJ + TGA + manifest.
  python Scripts/frontend/props_convert.py      (Python del sistema, con Pillow)
Despues: Scripts/frontend/props_import.py en un commandlet. Cada juego empaqueta distinto las texturas; 'kind' elige el material padre:
  iw9 (MWII/MWIII) 0x0 color + 0x4 NOG · iw8 (MW19) 0x0 color + 0x9 NOG · t10 (BO6) 0x57 color + 0x58 NOG · t7 (BO3) _c/_n sueltas
"""
import os, glob, json, csv, re
from PIL import Image
U = 'D:/Unreal Assets/'; G = 'D:/greyhound/exported_files/modern_warfare_5/xmodels/'; N = U + 'Nacht Der Untoten - zm_prototype/C2M/'
OUT = 'Saved/MapImport/fe_props'
SRC = [('iw9', U + 'Loot Crate/' + n) for n in ('military_dmz_loot_crate', 'military_dmz_loot_crate_02', 'art_dmz_loot_crate_wood_01', 'green_military_loot_crate_01_br')]
SRC += [('iw9', G + 'ee_storage_pelican_case_rifle_01'), ('iw9', G + 'jup_military_chemical_weapon_canister_01'), ('t10', U + 'MWIII Gear Parts/parts_jup_bags_backpack_drybag')]
SRC += [('iw8', U + 'Military Crate Crafting/military_cp_crafting_crate_' + n) for n in ('metal', 'military', 'wood')]
SRC += [('t10', U + 'Random Props/' + n) for n in ('t10_zm_large_ammo_crate_01_fxanim', 't10_zm_ammo_box_01')]
SRC += [('t7', N + 'xmodels/' + n) for n in ('static_peleliu_crate01', 'p7_crate_wood_01', 'p7_zm_nac_jerrycan_fuel_red', 'p7_zm_nac_spool_wire_electric')]
SEM = {'iw9': {'0x0': 'color', '0x4': 'nog'}, 'iw8': {'0x0': 'color', '0x9': 'nog'}, 't10': {'0x57': 'color', '0x58': 'nog'}}
safe = lambda n: re.sub(r'[^A-Za-z0-9_]', '_', re.sub(r'~\d+$', '', n))[:60]
def find(d, m, i):
    for b in (d + '/_images/', os.path.dirname(d) + '/_images/'):
        for e in ('.dds', '.png', '.tga', '.tif'):
            if os.path.exists(b + m + '/' + i + e): return b + m + '/' + i + e
os.makedirs(OUT + '/meshes', exist_ok=True); os.makedirs(OUT + '/textures', exist_ok=True)
man = {'meshes': [], 'materials': {}, 'textures': {}}
def tex(f, i, role):
    n = safe(i)
    if n not in man['textures']:
        im = Image.open(f)
        if max(im.size) <= 4: return None               # relleno liso
        im.convert('RGBA').save(f'{OUT}/textures/{n}.tga'); man['textures'][n] = role
    return n
for kind, d in SRC:
    name = os.path.basename(d)
    for p in sorted(glob.glob(d + '/*_LOD*.obj')):
        txt = open(p, errors='ignore').read()
        if '\nf ' in txt: break
    else: print('sin caras', name); continue
    mats = list(dict.fromkeys(l.split()[1] for l in txt.splitlines() if l.startswith('usemtl')))
    with open(f'{OUT}/meshes/{name}.obj', 'w') as f:
        for l in txt.splitlines():
            if l.startswith(('mtllib', 'g ', 'o ', 'usemap')): continue
            if l.startswith('usemtl'): print('g ' + l.split()[1], file=f)
            print(l, file=f)
    man['meshes'].append({'name': name, 'mats': mats})
    for m in mats:
        if m in man['materials']: continue
        sem = {r['semantic']: r['image_name'] for r in csv.DictReader(open(f'{d}/{m}_images.txt'))}; t = {}
        if kind == 't7':
            for s, role in (('colorMap', 'color'), ('normalMap', 'normal')):
                i = sem.get(s, '$'); f = N + 'ximages/' + i + '.dds'
                if i[0] != '$' and os.path.exists(f): t[role] = tex(f, i, role)
            if 'spool' in m: t['color'] = tex(N + 'ximages/i_mtl_p7_zm_nac_spool_wire_electric_set_m.dds', 'spool_mask', 'color')
        else:
            for s, role in SEM[kind].items():
                i = sem.get('unk_semantic_' + s, '$'); f = None if i[0] == '$' else find(d, m, i)
                if f: t[s] = tex(f, i, role)
                elif i[0] != '$': print('falta', name, m, s, i)
        man['materials'][m] = {'kind': kind, 'tex': t, 'mesh': name}
json.dump(man, open(OUT + '/manifest.json', 'w'), indent=1)
print(len(man['meshes']), 'mallas', len(man['materials']), 'materiales', len(man['textures']), 'texturas')
for k, v in man['materials'].items(): print(k[:44], v['kind'], v['tex'])
