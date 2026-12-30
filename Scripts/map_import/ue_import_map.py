"""Importa en UE un mapa convertido por c2m_convert.py (OBJ + manifest.json) + texturas TGA + _mats.json.

Fases (variable de entorno MAPIMPORT_PHASES, separadas por coma; por defecto todas):
  textures  -> /Game/Maps/<mapa>/Textures   (color sRGB, normal TC_Normalmap, gloss/reveal grises lineales)
  materials -> masters /Game/Maps/_IW/M_IW_Opaque y M_IW_Masked + una instancia por material del mapa
  meshes    -> /Game/Maps/<mapa>/Meshes     (importador OBJ clasico; Nanite en mallas opacas; colision compleja)
  layers    -> color de vertice y capas de mugre (antes: layers.py; despues de meshes)
  level     -> /Game/Maps/<mapa>/<mapa>     (geometria + 4263 props, luz, cielo, niebla, PlayerStart, GameMode)

Lanzar:
  UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/map_import/ue_import_map.py -nullrhi -unattended
"""
import unreal, json, os, re, math

MAP = os.environ.get('MAPIMPORT_MAP', 'mp_br_tut')
SRC = os.environ.get('MAPIMPORT_SRC', r'D:/Unreal Assets/Armistice Training Facility - mp_br_tut 2.2')
CONV = os.environ.get('MAPIMPORT_CONV', os.path.join(unreal.Paths.project_saved_dir(), 'MapImport', MAP))
PHASES = os.environ.get('MAPIMPORT_PHASES', 'textures,materials,meshes,level').split(',')

GAME = '/Game/Maps/' + MAP
TEX = GAME + '/Textures'
MATS = GAME + '/Materials'
MESH = GAME + '/Meshes'
IW = '/Game/Maps/_IW'

# Luz de cada mapa. sol = (inclinacion, rumbo, lux, angulo del disco: grande = sombras difusas de nublado), cielo = intensidad del SkyLight,
# piso = color que rebota desde abajo, niebla = densidad, bruma = dispersion Mie del cielo (blanco de nublado), nubes = VolumetricCloud,
# cielo_color = tinte del SkyLight (interiores calidos), volumen = niebla volumetrica (rayos de sol por las claraboyas),
# instancias = props repetidos esa cantidad de veces o mas quedan en un solo actor (cg_packInstances; 0 = no).
BASE = dict(sol=(-32, 135, 10.0, 0.5357), cielo=1.0, piso=(0.16, 0.152, 0.14), niebla=0.02, bruma=None, nubes=True, ev=(0.0, 3.5), instancias=0, cielo_color=(1, 1, 1), volumen=False)
LUZ = dict(BASE, **{
    'mp_shipment': dict(sol=(-33, 200, 9.0, 1.2), cielo=1.8, piso=(0.13, 0.12, 0.11), niebla=0.07, bruma=0.02, cielo_color=(1.0, 0.93, 0.82), ev=(-1.0, 3.5), instancias=6),
    'mp_m_king': dict(sol=(-38, 195, 13.0, 0.5357), cielo=3.0, piso=(0.17, 0.14, 0.11), ev=(-2.0, 3.5), instancias=6, cielo_color=(1.0, 0.86, 0.68), volumen=True),
    'mp_killhouse': dict(sol=(-40, 160, 13.0, 0.5357), cielo=3.0, piso=(0.17, 0.15, 0.125), ev=(-2.0, 3.5), instancias=6, cielo_color=(1.0, 0.90, 0.76), volumen=True),
}.get(MAP, {}))
LEVEL = GAME + '/' + MAP

IMG = os.path.join(SRC, 'exported_images', 'modern_warfare_4')
MATJSON = os.path.join(SRC, 'exported_maps', 'modern_warfare_4', MAP + '_mats.json')

at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(*a):
    unreal.log_warning('[MAPIMPORT] ' + ' '.join(str(x) for x in a))


def safe(n):
    return re.sub(r'[^A-Za-z0-9_]', '_', n)


def writable(path):
    """Los .uasset quedan en solo lectura tras cada commit (LFS lockable)."""
    try:
        fn = unreal.Paths.convert_relative_path_to_full(
            unreal.SystemLibrary.get_project_content_directory() + path[len('/Game/'):] + '.uasset')
        if os.path.exists(fn):
            os.chmod(fn, 0o666)
    except Exception:
        pass


mats = json.load(open(MATJSON))
man = json.load(open(os.path.join(CONV, 'manifest.json')))
have_img = {f[:-4].lower(): f for f in os.listdir(IMG) if f.lower().endswith('.tga')}

SKIP_MATS = ('cop_grid_scroll', 'cop_pulse_scroll')   # hologramas de punto de captura (modo Dominacion)


def mat_mode(name):
    v = mats.get(name)
    if not v:
        return 'opaque'
    tech = v['TechSet'].split('_')
    kind = tech[3] if len(tech) > 3 else 'rpl'
    if kind == 'alt':
        return 'masked'
    if kind in ('bad', 'bar'):
        return 'layer'          # capa de mezcla (moho, charcos, suciedad) encima de otra superficie
    if 'chain_link' in name:
        return 'masked'
    return 'opaque'


def tex_role(t):
    return {'colorMap': 'color', 'normalMap': 'normal', 'glossMap': 'gloss', 'revealMap': 'reveal'}.get(t)


def needed_textures():
    need = {}
    used = {r for me in man['meshes'] for r in me['mats_raw']}     # un manifest recortado trae solo sus texturas
    for name, v in mats.items():
        if name not in used:
            continue
        mode = mat_mode(name)
        for t, x in v['Textures'].items():
            role = tex_role(t)
            if role == 'reveal' and mode == 'opaque':
                continue
            n = x['Name'].lower()
            if n in have_img:
                need[safe(x['Name'])] = (have_img[n], role)
    return need


# ---------------------------------------------------------------- texturas
def phase_textures():
    need = needed_textures()
    tasks = []
    for an, (fn, role) in need.items():
        if eal.does_asset_exist(TEX + '/' + an):
            continue
        t = unreal.AssetImportTask()
        t.filename = os.path.join(IMG, fn); t.destination_path = TEX; t.destination_name = an
        t.automated = True; t.replace_existing = True; t.save = False
        tasks.append((t, role))
    log('texturas a importar', len(tasks), 'de', len(need))
    B = 40
    for i in range(0, len(tasks), B):
        chunk = tasks[i:i + B]
        at.import_asset_tasks([t for t, _ in chunk])
        for t, role in chunk:
            for p in t.imported_object_paths:
                tx = unreal.load_asset(p)
                if not isinstance(tx, unreal.Texture2D):
                    continue
                if role == 'normal':
                    tx.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
                    tx.set_editor_property('srgb', False)
                    tx.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
                elif role in ('gloss', 'reveal'):
                    tx.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_GRAYSCALE)
                    tx.set_editor_property('srgb', False)
                    tx.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_SPECULAR)
                else:
                    tx.set_editor_property('srgb', True)
                    tx.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
                eal.save_loaded_asset(tx, False)
        log('texturas', min(i + B, len(tasks)), '/', len(tasks))


# ---------------------------------------------------------------- materiales
def first_tex(role):
    for an, (fn, r) in needed_textures().items():
        if r == role and eal.does_asset_exist(TEX + '/' + an):
            return unreal.load_asset(TEX + '/' + an)
    return None


def tex_param(m, name, role, x, y):
    e = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    e.set_editor_property('parameter_name', name)
    st = {'color': unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
          'normal': unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
          'gloss': unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE,
          'reveal': unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE}[role]
    e.set_editor_property('sampler_type', st)
    e.set_editor_property('texture', first_tex(role))
    return e


def switch(m, name, default, x, y):
    s = mel.create_material_expression(m, unreal.MaterialExpressionStaticSwitchParameter, x, y)
    s.set_editor_property('parameter_name', name)
    s.set_editor_property('default_value', default)
    return s


def const3(m, v, x, y):
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, x, y)
    c.set_editor_property('constant', unreal.LinearColor(v[0], v[1], v[2], 1))
    return c


def const(m, v, x, y):
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant, x, y)
    c.set_editor_property('r', v)
    return c


def scalar(m, name, v, x, y):
    c = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, x, y)
    c.set_editor_property('parameter_name', name)
    c.set_editor_property('default_value', v)
    return c


def build_master(name, masked):
    path = IW + '/' + name
    if eal.does_asset_exist(path) and not os.environ.get('MAPIMPORT_MASTERS'):
        return unreal.load_asset(path)     # ya armado por otro mapa: MAPIMPORT_MASTERS=1 lo rehace
    if eal.does_asset_exist(path):     # rehacer el grafo sin romper las referencias de las instancias
        writable(path)
        m = unreal.load_asset(path)
        mel.delete_all_material_expressions(m)
    else:
        m = at.create_asset(name, IW, unreal.Material, unreal.MaterialFactoryNew())
    col = tex_param(m, 'Color', 'color', -900, -300)
    mel.connect_material_property(col, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    # normal
    nrm = tex_param(m, 'Normal', 'normal', -900, 0)
    sn = switch(m, 'HasNormal', True, -400, 0)
    mel.connect_material_expressions(nrm, 'RGB', sn, 'True')
    mel.connect_material_expressions(const3(m, (0, 0, 1), -700, 150), '', sn, 'False')
    mel.connect_material_property(sn, '', unreal.MaterialProperty.MP_NORMAL)
    # gloss -> roughness
    gl = tex_param(m, 'Gloss', 'gloss', -900, 300)
    om = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, -600, 300)
    mel.connect_material_expressions(gl, 'R', om, '')
    sg = switch(m, 'HasGloss', True, -400, 300)
    mel.connect_material_expressions(om, '', sg, 'True')
    mel.connect_material_expressions(scalar(m, 'Roughness', 0.75, -700, 450), '', sg, 'False')
    mel.connect_material_property(sg, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(scalar(m, 'Specular', 0.5, -400, 550), '', unreal.MaterialProperty.MP_SPECULAR)
    if masked:
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
        m.set_editor_property('two_sided', True)
        m.set_editor_property('opacity_mask_clip_value', 0.4)
        rv = tex_param(m, 'Reveal', 'reveal', -900, 700)
        so = switch(m, 'UseReveal', False, -400, 750)
        mel.connect_material_expressions(rv, 'R', so, 'True')
        mel.connect_material_expressions(col, 'A', so, 'False')
        # capas de mezcla: tramado temporal (TSR lo suaviza) en vez de un corte duro que parece camuflaje
        di = mel.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, -200, 850)
        di.set_editor_property('material_function', unreal.load_asset(
            '/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
        mel.connect_material_expressions(so, '', di, 'Alpha Threshold')
        sd = switch(m, 'Dither', False, 0, 750)
        mel.connect_material_expressions(di, '', sd, 'True')
        mel.connect_material_expressions(so, '', sd, 'False')
        mel.connect_material_property(sd, '', unreal.MaterialProperty.MP_OPACITY_MASK)
    m.set_editor_property('used_with_nanite', True) if hasattr(m, 'used_with_nanite') else None
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


# Tinte: en IW el color de un contenedor es una textura casi blanca por un tinte del material, y Husky no exporta los tintes ("Settings" viene
# vacio). Se deduce del nombre: si el material dice un color que su textura no dice, se tine. Rojo, azul, verde y naranja: de las capturas de Shipment
# de Ghost (color de cada contenedor dividido por el de los de color crema, que no llevan tinte). El resto son estimados.
TINTES = dict(red=(.30, .035, .040), blue=(.060, .125, .34), green=(.13, .18, .12), orange=(.42, .11, .065), yellow=(.42, .27, .045),
              teal=(.16, .30, .30), brown=(.13, .08, .05), black=(.03, .03, .03), gray=(.20, .20, .20), grey=(.20, .20, .20))
SIN_TINTE = ('foliage', 'asphalt', 'sign', 'police', 'proto_', 'flag', 'sandbag')


def tint_of(name, tex_name):
    if any(k in name for k in SIN_TINTE):
        return None
    w = [k for k in TINTES if re.search('(^|_)%s(_|$)' % k, name) and k not in (tex_name or '')]
    if not w:
        return None
    w = w[-1] if w[-1] not in ('gray', 'grey') or len(w) == 1 else w[0]
    avg = tex_mean(tex_name)
    return [min(c / max(avg, 0.05), 3.0) for c in TINTES[w]] if avg else None


def tex_mean(tex_name):
    """Luminancia lineal media de un TGA sin comprimir (de 1 de cada 97 pixeles)."""
    fn = have_img.get(tex_name.lower())
    if not fn:
        return None
    b = open(os.path.join(IMG, fn), 'rb').read()
    bpp = b[16] // 8
    if b[2] != 2 or bpp < 3:
        return None
    o, n, t = 18 + b[0], 0, 0.0
    for i in range(o, len(b) - bpp, bpp * 97):
        t += sum(((b[i + k] / 255.0) ** 2.2) for k in range(3)) / 3; n += 1
    return t / max(n, 1)


def ensure_tint(m):
    """Agrega el parametro Tint (blanco = sin cambio) entre lo que ya entra a Base Color y la salida, sin tocar el resto del grafo."""
    writable(m.get_path_name().split('.')[0])
    if not m.get_editor_property('used_with_instanced_static_meshes'):     # sin esto, fuera del editor las instancias salen con el damero gris
        m.set_editor_property('used_with_instanced_static_meshes', True); mel.recompile_material(m); eal.save_loaded_asset(m, False)
    if 'Tint' in [str(x) for x in mel.get_vector_parameter_names(m)]:
        return
    P = unreal.MaterialProperty.MP_BASE_COLOR
    src, out = mel.get_material_property_input_node(m, P), mel.get_material_property_input_node_output_name(m, P)
    v = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, -480)
    v.set_editor_property('parameter_name', 'Tint'); v.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    mu = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, -350)
    mel.connect_material_expressions(src, out, mu, 'A'); mel.connect_material_expressions(v, '', mu, 'B')
    mel.connect_material_property(mu, '', P)
    mel.recompile_material(m); eal.save_loaded_asset(m, False)
    log('tinte agregado a', m.get_name(), 'entrada', src and src.get_name(), out)


def ensure_gloss(m):
    """Agrega GlossScale (1 = sin cambio) antes de Roughness: 1 - (1 - rugosidad) * GlossScale. Ver gloss_range.py."""
    if 'GlossScale' in [str(x) for x in mel.get_scalar_parameter_names(m)]:
        return
    writable(m.get_path_name().split('.')[0])
    P = unreal.MaterialProperty.MP_ROUGHNESS
    src, out = mel.get_material_property_input_node(m, P), mel.get_material_property_input_node_output_name(m, P)
    a = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, -250, 300)
    mu = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -150, 300)
    b = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, -50, 300)
    mel.connect_material_expressions(src, out, a, ''); mel.connect_material_expressions(a, '', mu, 'A')
    mel.connect_material_expressions(scalar(m, 'GlossScale', 1.0, -300, 420), '', mu, 'B'); mel.connect_material_expressions(mu, '', b, '')
    mel.connect_material_property(b, '', P)
    mel.recompile_material(m); eal.save_loaded_asset(m, False)
    log('brillo agregado a', m.get_name(), 'entrada', src and src.get_name(), out, 'ok', mel.get_material_property_input_node(m, P) == b)


def is_glass(name):
    """Vidrio de IW: capa de mezcla ('bad'/'bar') con la mascara en blanco. Opaco tapaba el cielo y el sol de ventanales y claraboyas."""
    r = (mats.get(name) or {}).get('Textures', {}).get('revealMap')
    return 'glass' in name and 'debris' not in name and mat_mode(name) == 'layer' and (r is None or r['Name'] == '$white')


def build_glass():
    """M_IW_Glass: translucido, mugre de la textura + 'Opacity' de base, con brillo de cielo ('Glow') para que el pano sucio se vea claro."""
    path = IW + '/M_IW_Glass'
    if eal.does_asset_exist(path) and not os.environ.get('MAPIMPORT_MASTERS'):
        return unreal.load_asset(path)
    if eal.does_asset_exist(path):
        writable(path); m = unreal.load_asset(path); mel.delete_all_material_expressions(m)
    else:
        m = at.create_asset('M_IW_Glass', IW, unreal.Material, unreal.MaterialFactoryNew())
    P = unreal.MaterialProperty
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property('two_sided', True)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    col = tex_param(m, 'Color', 'color', -900, -300)
    v = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -900, -100)
    v.set_editor_property('parameter_name', 'Tint'); v.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    mu = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, -250)
    mel.connect_material_expressions(col, 'RGB', mu, 'A'); mel.connect_material_expressions(v, '', mu, 'B')
    mel.connect_material_property(mu, '', P.MP_BASE_COLOR)
    ge = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 0)
    mel.connect_material_expressions(mu, '', ge, 'A'); mel.connect_material_expressions(scalar(m, 'Glow', 0.0, -500, 60), '', ge, 'B')
    mel.connect_material_property(ge, '', P.MP_EMISSIVE_COLOR)
    mel.connect_material_property(scalar(m, 'Opacity', 0.28, -500, 160), '', P.MP_OPACITY)
    mel.connect_material_property(scalar(m, 'Roughness', 0.25, -500, 260), '', P.MP_ROUGHNESS)
    mel.recompile_material(m); eal.save_loaded_asset(m, False)
    return m


def phase_materials():
    only = [k for k in os.environ.get('MAPIMPORT_ONLY', '').split(',') if k]     # MAPIMPORT_ONLY=glass,plywood: rehace solo esos materiales
    mg = build_glass()
    mo = build_master('M_IW_Opaque', False)
    mm = build_master('M_IW_Masked', True)
    for m in (mo, mm):
        ensure_tint(m); ensure_gloss(m)
    used = set()
    for me in man['meshes']:
        for r in me['mats_raw']:
            used.add(r)
    n = 0
    for name in sorted(used):
        if name.startswith(SKIP_MATS) or (only and not any(k in name for k in only)):
            continue
        an = 'MI_' + safe(name)
        path = MATS + '/' + an
        mode = mat_mode(name)
        if eal.does_asset_exist(path):
            writable(path)
            mi = unreal.load_asset(path)
        else:
            mi = at.create_asset(an, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if is_glass(name):
            mel.set_material_instance_parent(mi, mg)
            cn = (mats[name]['Textures'].get('colorMap') or {}).get('Name')
            p = TEX + '/' + safe(cn or '')
            if cn and eal.does_asset_exist(p):
                mel.set_material_instance_texture_parameter_value(mi, 'Color', unreal.load_asset(p))
            mel.set_material_instance_scalar_parameter_value(mi, 'Opacity', 0.6 if name.startswith('veh') else 0.28)
            mel.update_material_instance(mi); eal.save_loaded_asset(mi, False); n += 1; log('vidrio', name)
            continue
        mel.set_material_instance_parent(mi, mo if mode == 'opaque' else mm)
        tx = (mats.get(name) or {}).get('Textures', {})

        def tex(t):
            x = tx.get(t)
            if not x:
                return None
            p = TEX + '/' + safe(x['Name'])
            return unreal.load_asset(p) if eal.does_asset_exist(p) else None
        c, nm, g, rv = tex('colorMap'), tex('normalMap'), tex('glossMap'), tex('revealMap')
        if c:
            mel.set_material_instance_texture_parameter_value(mi, 'Color', c)
            ti = tint_of(name, tx['colorMap']['Name'])
            if ti:
                mel.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(*ti, 1))
                log('tinte', name, ['%.2f' % x for x in ti])
        mel.set_material_instance_static_switch_parameter_value(mi, 'HasNormal', nm is not None)
        if nm:
            mel.set_material_instance_texture_parameter_value(mi, 'Normal', nm)
        mel.set_material_instance_static_switch_parameter_value(mi, 'HasGloss', g is not None)
        if g:
            mel.set_material_instance_texture_parameter_value(mi, 'Gloss', g)
        if mode != 'opaque':
            mel.set_material_instance_static_switch_parameter_value(mi, 'UseReveal', rv is not None)
            mel.set_material_instance_static_switch_parameter_value(mi, 'Dither', mode == 'layer')
            if rv:
                mel.set_material_instance_texture_parameter_value(mi, 'Reveal', rv)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi, False)
        n += 1
    log('materiales', n)


# ---------------------------------------------------------------- brillo
def phase_gloss():
    """GlossScale por material (gloss_range.py): el rango de brillo que Husky no exporta."""
    f = os.path.join(os.path.dirname(os.path.abspath(__file__)), MAP + '_gloss.json')
    sc, n = json.load(open(f)), 0
    for m in ('M_IW_Opaque', 'M_IW_Masked'):
        ensure_gloss(unreal.load_asset(IW + '/' + m))
    for name, v in sc.items():
        path = MATS + '/MI_' + safe(name)
        if is_glass(name) or not eal.does_asset_exist(path):
            continue
        writable(path)
        mi = unreal.load_asset(path)
        mel.set_material_instance_scalar_parameter_value(mi, 'GlossScale', v)
        mel.update_material_instance(mi); eal.save_loaded_asset(mi, False); n += 1
    log('brillo', n, 'de', len(sc))


# ---------------------------------------------------------------- capas de mugre
# Pesos pintados en los vértices (layers.py + cg_vertexColors). Husky no exporta las texturas de las capas de arriba, así que lo que hace cada una es
# un estimado; dónde va cada una es el dato real: verde = suciedad oscura (lo que queda sin pintar es piso seco, más claro), azul = humedad, alfa = mugre de los rincones. Un ruido de 2,6 m a 10 cm le
# quita el borde liso de la interpolación entre vértices, como hace la altura de la textura en IW.
HLSL_CAPAS = """
float3 P = WSDemote(WPos);
float up = saturate(NW.z * 1.6 - 0.3);
float2 q = (up > 0.5 ? P.xy : float2(P.x + P.y, P.z)) / 260.0;
float n = 0, a = 0.42;
[unroll] for (int i = 0; i < 6; i++)
{
  float2 c = floor(q), f = frac(q); f = f * f * (3 - 2 * f);
  float4 h = float4(dot(c, float2(12.99, 78.23)), dot(c + float2(1, 0), float2(12.99, 78.23)), dot(c + float2(0, 1), float2(12.99, 78.23)), dot(c + 1, float2(12.99, 78.23)));
  h = frac(sin(h) * 43758.55);
  n += a * lerp(lerp(h.x, h.y, f.x), lerp(h.z, h.w, f.x), f.y);
  q = float2(q.x * 1.93 - q.y * 0.92, q.x * 0.92 + q.y * 1.93) + 17.3; a *= 0.66;
}
n = (n - 0.56) * 1.9;
float3 w = VC.yzw * (min(VC.y, min(VC.z, VC.w)) < 0.99 ? 1 : 0);
float dirt = smoothstep(0.25, 0.75, w.x + n * 0.9);
float damp = smoothstep(0.30, 0.55, w.y + n * 0.8 - 0.08) * DampAmount * lerp(0.35, 1.0, up);
float grime = smoothstep(0.25, 0.75, w.z + n * 0.6) * DirtAmount;
float3 B = lerp(Base, dot(Base, float3(0.3, 0.59, 0.11)).xxx, 0.45 * up);
B *= lerp(1.0, lerp(1.0 + 0.32 * up, 0.66, dirt), DirtAmount);
B *= lerp(1.0, 0.52, damp) * lerp(1.0, 0.5, grime);
float R = saturate(Rough + n * RoughVar);
OutRough = clamp(lerp(R, R * 0.35, damp), 0.12, 1.0);
float3 N3 = Nrm; N3.xy *= NormalBoost * lerp(1.0, 0.4, damp);
OutNormal = normalize(N3);
return B;
"""
# Capas sueltas: IW compara el alfa del vértice con la altura de la capa (sale primero lo alto y los bordes siguen el dibujo). Logos y calcos: máscara.
HLSL_SUELTA = "return lerp(Mask * Alpha, saturate((Mask - (1.0 - Alpha * 1.2)) / 0.2), HeightBlend);"


def custom(m, name, code, inputs, outputs, x, y):
    e = mel.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property('description', name); e.set_editor_property('code', code.strip())
    e.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3 if outputs else unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for k, _, _ in inputs:
        i = unreal.CustomInput(); i.set_editor_property('input_name', k); ins.append(i)
    e.set_editor_property('inputs', ins)
    outs = []
    for k, t in outputs:
        o = unreal.CustomOutput(); o.set_editor_property('output_name', k); o.set_editor_property('output_type', t); outs.append(o)
    e.set_editor_property('additional_outputs', outs)
    for k, src, out in inputs:
        if not mel.connect_material_expressions(src, out, e, k):
            log('FALLO conexion', name, k)
    return e


def ensure_layers(mo, mm):
    """Agrega las capas a los masters sin tocar lo que ya hay: interruptor 'Layers' en el opaco y 'VertexBlend' en el de recorte (apagados)."""
    P = unreal.MaterialProperty
    node = lambda m, p: (mel.get_material_property_input_node(m, p), mel.get_material_property_input_node_output_name(m, p))
    if 'Layers' not in [str(x) for x in mel.get_static_switch_parameter_names(mo)]:
        writable(IW + '/M_IW_Opaque')
        base, rough, nrm = node(mo, P.MP_BASE_COLOR), node(mo, P.MP_ROUGHNESS), node(mo, P.MP_NORMAL)
        E = lambda c, x, y: mel.create_material_expression(mo, c, x, y)
        vc = E(unreal.MaterialExpressionVertexColor, 100, 700)
        rgba = E(unreal.MaterialExpressionAppendVector, 250, 700)
        mel.connect_material_expressions(vc, '', rgba, 'A'); mel.connect_material_expressions(vc, 'A', rgba, 'B')
        ins = [('Base',) + base, ('Rough',) + rough, ('Nrm',) + nrm, ('VC', rgba, ''), ('WPos', E(unreal.MaterialExpressionWorldPosition, 100, 850), ''),
               ('NW', E(unreal.MaterialExpressionVertexNormalWS, 100, 950), '')]
        ins += [(k, scalar(mo, k, v, 100, 1050 + 80 * i), '') for i, (k, v) in enumerate(
            (('DirtAmount', 1.0), ('DampAmount', 1.0), ('RoughVar', 0.3), ('NormalBoost', 1.3)))]
        cu = custom(mo, 'Capas IW', HLSL_CAPAS, ins, [('OutRough', unreal.CustomMaterialOutputType.CMOT_FLOAT1), ('OutNormal', unreal.CustomMaterialOutputType.CMOT_FLOAT3)], 450, 500)
        for i, (p, old, out) in enumerate(((P.MP_BASE_COLOR, base, 'return'), (P.MP_ROUGHNESS, rough, 'OutRough'), (P.MP_NORMAL, nrm, 'OutNormal'))):
            sw = switch(mo, 'Layers', False, 800, 200 * i)
            ok = mel.connect_material_expressions(cu, out, sw, 'True') and mel.connect_material_expressions(old[0], old[1], sw, 'False')
            log('capa', out, 'ok', ok and mel.connect_material_property(sw, '', p))
        mel.recompile_material(mo); eal.save_loaded_asset(mo, False)
    else:                                   # ya estaba: pone al dia el codigo si cambio
        cu = mel.get_inputs_for_material_expression(mo, mel.get_material_property_input_node(mo, P.MP_BASE_COLOR))[0]
        if cu.get_editor_property('code') != HLSL_CAPAS.strip():
            writable(IW + '/M_IW_Opaque')
            cu.set_editor_property('code', HLSL_CAPAS.strip()); mel.recompile_material(mo); eal.save_loaded_asset(mo, False); log('codigo de capas al dia')
    if 'VertexBlend' not in [str(x) for x in mel.get_static_switch_parameter_names(mm)]:
        writable(IW + '/M_IW_Masked')
        dither = mel.get_material_property_input_node(mm, P.MP_OPACITY_MASK)
        di, so = mel.get_inputs_for_material_expression(mm, dither)[:2]
        vc = mel.create_material_expression(mm, unreal.MaterialExpressionVertexColor, -700, 950)
        cu = custom(mm, 'Capa suelta', HLSL_SUELTA, [('Mask', so, ''), ('Alpha', vc, 'A'), ('HeightBlend', scalar(mm, 'HeightBlend', 0.0, -700, 1050), '')], [], -400, 950)
        sw = switch(mm, 'VertexBlend', False, -300, 750)
        ok = [mel.connect_material_expressions(cu, '', sw, 'True'), mel.connect_material_expressions(so, '', sw, 'False'),
              mel.connect_material_expressions(sw, '', di, 'Alpha Threshold'), mel.connect_material_expressions(sw, '', dither, 'False')]
        log('capa suelta', so.get_name(), di.get_name(), 'ok', ok)
        mel.recompile_material(mm); eal.save_loaded_asset(mm, False)


def phase_layers():
    if os.environ.get('MAPIMPORT_LAYERS') == 'codigo':      # solo refrescar el codigo del master
        return ensure_layers(unreal.load_asset(IW + '/M_IW_Opaque'), unreal.load_asset(IW + '/M_IW_Masked'))
    alt = json.load(open(os.path.join(CONV, 'layers.json')))
    tasks = []
    for r in alt:
        an = safe(r)
        if not eal.does_asset_exist(TEX + '/' + an):
            continue
        writable(TEX + '/' + an)
        t = unreal.AssetImportTask()
        t.filename = os.path.join(CONV, 'reveal', an + '.tga'); t.destination_path = TEX; t.destination_name = an
        t.automated = True; t.replace_existing = True; t.save = False
        tasks.append(t)
    at.import_asset_tasks(tasks)
    for t in tasks:
        tx = unreal.load_asset(TEX + '/' + t.destination_name)
        tx.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_GRAYSCALE); tx.set_editor_property('srgb', False)
        tx.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_SPECULAR); eal.save_loaded_asset(tx, False)
    mo, mm = unreal.load_asset(IW + '/M_IW_Opaque'), unreal.load_asset(IW + '/M_IW_Masked')
    ensure_layers(mo, mm)
    capas = sueltas = 0
    for name in sorted({r for me in man['meshes'] for r in me['mats_raw']}):
        path, mode, tech = MATS + '/MI_' + safe(name), mat_mode(name), (mats.get(name) or {}).get('TechSet', '')
        multi = mode == 'opaque' and ('_0_2_2_' in tech or '_0_3_3_' in tech)
        if is_glass(name) or not (multi or mode == 'layer') or not eal.does_asset_exist(path):
            continue
        writable(path); mi = unreal.load_asset(path)
        if multi:
            mel.set_material_instance_static_switch_parameter_value(mi, 'Layers', True); capas += 1
        else:
            rv = ((mats[name]['Textures'].get('revealMap')) or {}).get('Name')
            mel.set_material_instance_static_switch_parameter_value(mi, 'VertexBlend', True)
            mel.set_material_instance_scalar_parameter_value(mi, 'HeightBlend', 1.0 if alt.get(rv) == 'altura' else 0.0); sueltas += 1
        mel.update_material_instance(mi); eal.save_loaded_asset(mi, False)
    log('capas', capas, 'sueltas', sueltas, 'mascaras', len(tasks))
    unreal.SystemLibrary.execute_console_command(None, 'cg_vertexColors MapImport/%s/colors %s' % (MAP, MESH))


# ---------------------------------------------------------------- mallas
NOCOLLIDE = ('foliage_grass', 'grass_', 'weeds', 'foliage_strip', 'feather_grass', 'shell_casings', 'jumbled_electrical_wire',
             'electrical_wires', 'wire_', '_wires', 'barbed_wire', 'ivy', 'moss', 'debris_paper', 'trash', 'leaves',
             'decal', 'cable', 'puddle', 'ee_periph')


def collides(mesh_name, mat_names):
    n = mesh_name.lower()
    if any(k in n for k in NOCOLLIDE):
        return False
    if all(mat_mode(m) == 'layer' for m in mat_names):
        return False
    return True


def phase_meshes():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.OBJ 0')
    todo = []
    for me in man['meshes']:
        if all(r.startswith(SKIP_MATS) for r in me['mats_raw']):
            continue
        if eal.does_asset_exist(MESH + '/' + me['name']) and not os.environ.get('MAPIMPORT_FORCE'):
            continue
        writable(MESH + '/' + me['name'])
        todo.append(me)
    log('mallas a importar', len(todo))
    B = 20
    for i in range(0, len(todo), B):
        chunk = todo[i:i + B]
        tasks = []
        for me in chunk:
            opaque = all(mat_mode(r) == 'opaque' for r in me['mats_raw'])
            ui = unreal.FbxImportUI()
            ui.set_editor_property('import_mesh', True)
            ui.set_editor_property('import_materials', False)
            ui.set_editor_property('import_textures', False)
            ui.set_editor_property('import_as_skeletal', False)
            sd = ui.static_mesh_import_data
            sd.set_editor_property('combine_meshes', True)
            sd.set_editor_property('generate_lightmap_u_vs', False)
            sd.set_editor_property('auto_generate_collision', False)
            sd.set_editor_property('remove_degenerates', True)
            sd.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            sd.set_editor_property('build_nanite', opaque)
            t = unreal.AssetImportTask()
            t.filename = os.path.join(CONV, 'meshes', me['name'] + '.obj')
            t.destination_path = MESH; t.destination_name = me['name']
            t.automated = True; t.replace_existing = True; t.save = False; t.options = ui
            tasks.append(t)
        at.import_asset_tasks(tasks)
        for me, t in zip(chunk, tasks):
            sm = None
            for p in t.imported_object_paths:
                o = unreal.load_asset(p)
                if isinstance(o, unreal.StaticMesh):
                    sm = o
            if not sm:
                log('FALLO', me['name']); continue
            setup_mesh(sm, me)
        log('mallas', min(i + B, len(todo)), '/', len(todo))


def setup_mesh(sm, me):
    raw_by_safe = {safe(r): r for r in me['mats_raw']}
    smats = sm.get_editor_property('static_materials')
    new = []
    for s in smats:
        slot = str(s.material_slot_name)
        base = slot[:-3] if slot.endswith('Mat') else slot
        raw = raw_by_safe.get(base, base)
        p = MATS + '/MI_' + safe(raw)
        mat = unreal.load_asset(p) if eal.does_asset_exist(p) else None
        s.set_editor_property('material_interface', mat)
        new.append(s)
    sm.set_editor_property('static_materials', new)
    bs = sm.get_editor_property('body_setup')
    if bs:
        bs.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    ns = sm.get_editor_property('nanite_settings')
    if ns.enabled:
        # colision compleja = malla de respaldo: que sea la malla completa
        ns.set_editor_property('fallback_target', unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
        ns.set_editor_property('fallback_percent_triangles', 1.0)
        sm.set_editor_property('nanite_settings', ns)
    sm.post_edit_change() if hasattr(sm, 'post_edit_change') else None
    eal.save_loaded_asset(sm, False)


# ---------------------------------------------------------------- nivel
def phase_level():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if eal.does_asset_exist(LEVEL):
        writable(LEVEL)
        eal.delete_asset(LEVEL)
    les.new_level(LEVEL, False)
    world = unreal.EditorLevelLibrary.get_editor_world()
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    byname = {me['name']: me for me in man['meshes']}

    def spawn_mesh(name, loc, rot, scale, folder):
        p = MESH + '/' + name
        if not eal.does_asset_exist(p):
            return None
        sm = unreal.load_asset(p)
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        c = a.static_mesh_component
        c.set_static_mesh(sm)
        c.set_world_scale3d(unreal.Vector(scale, scale, scale))
        c.set_mobility(unreal.ComponentMobility.STATIC)
        me = byname[name]
        if not collides(name, me['mats_raw']):
            c.set_collision_profile_name('NoCollision')
            c.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
        a.set_actor_label(name)
        a.set_folder_path(folder)
        return a

    n = 0
    for me in man['meshes']:
        if me['world']:
            if spawn_mesh(me['name'], unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0), 1.0, 'Geometry'):
                n += 1
    for inst in man['instances']:
        q = inst['quat']
        rot = unreal.Quat(q[0], q[1], q[2], q[3]).rotator()
        l = inst['loc']
        if spawn_mesh(inst['mesh'], unreal.Vector(l[0], l[1], l[2]), rot, inst['scale'], 'Props'):
            n += 1
    log('actores de malla', n)

    # luz y ambiente (Lumen): sol bajo de invierno, cielo, niebla
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 2000), unreal.Rotator(-0, -35, 135))
    sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=LUZ['sol'][0], yaw=LUZ['sol'][1]), False)
    lc = sun.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(LUZ['sol'][2])
    lc.set_editor_property('light_source_angle', LUZ['sol'][3])
    lc.set_editor_property('atmosphere_sun_light', True)
    lc.set_editor_property('dynamic_shadow_distance_movable_light', 20000.0)
    sun.set_actor_label('Sun'); sun.set_folder_path('Lighting')
    sky = eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if LUZ['bruma'] is not None:
        sky.get_component_by_class(unreal.SkyAtmosphereComponent).set_editor_property('mie_scattering_scale', LUZ['bruma'])
    sky.set_actor_label('SkyAtmosphere'); sky.set_folder_path('Lighting')
    sl = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, 0, 0))
    slc = sl.light_component
    slc.set_mobility(unreal.ComponentMobility.MOVABLE)
    slc.set_editor_property('real_time_capture', True)
    slc.set_editor_property('intensity', LUZ['cielo'])
    slc.set_light_color(unreal.LinearColor(*LUZ['cielo_color'], 1))
    slc.set_editor_property('lower_hemisphere_is_black', True)      # con color propio: el piso
    slc.set_editor_property('lower_hemisphere_color', unreal.LinearColor(*LUZ['piso'], 1))
    sl.set_actor_label('SkyLight'); sl.set_folder_path('Lighting')
    fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    fc = fog.component
    fc.set_editor_property('fog_density', LUZ['niebla'])
    if LUZ['volumen']:
        fc.set_volumetric_fog(True)
        fc.set_volumetric_fog_scattering_distribution(0.55)
        fc.set_volumetric_fog_extinction_scale(2.0)
        fc.set_volumetric_fog_distance(9000.0)
    fc.set_editor_property('fog_height_falloff', 0.2)
    fog.set_actor_label('HeightFog'); fog.set_folder_path('Lighting')
    try:
        if not LUZ['nubes']:
            raise RuntimeError('apagadas en este mapa')
        cl = eas.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        cl.set_actor_label('Clouds'); cl.set_folder_path('Lighting')
    except Exception as e:
        log('sin nubes', e)
    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    ppv.set_editor_property('unbound', True)
    s = ppv.settings
    s.set_editor_property('override_auto_exposure_min_brightness', True); s.set_editor_property('auto_exposure_min_brightness', LUZ['ev'][0])
    s.set_editor_property('override_auto_exposure_max_brightness', True); s.set_editor_property('auto_exposure_max_brightness', LUZ['ev'][1])
    s.set_editor_property('override_auto_exposure_method', True); s.set_editor_property('auto_exposure_method', unreal.AutoExposureMethod.AEM_HISTOGRAM)
    ppv.set_editor_property('settings', s)
    ppv.set_actor_label('PostProcess'); ppv.set_folder_path('Lighting')

    # PlayerStarts (posiciones medidas en el suelo del mapa por find_spawns.py)
    sp = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'Scripts', 'map_import', MAP + '_spawns.json')   # medido con find_spawns.py
    spawns = json.load(open(sp)) if os.path.exists(sp) else [[0, 0, 200, 0]]
    for i, (x, y, z, yaw) in enumerate(spawns):
        ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, y, z + 100), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        ps.set_actor_label('PlayerStart_%d' % i); ps.set_folder_path('Gameplay')

    ws = world.get_world_settings()
    gm = unreal.load_class(None, '/Game/_main/BP_GameMode.BP_GameMode_C')
    if gm:
        ws.set_editor_property('default_game_mode', gm)
    ws.set_editor_property('kill_z', -3000.0)
    if LUZ['instancias']:
        unreal.SystemLibrary.execute_console_command(world, 'cg_packInstances %d' % LUZ['instancias'])
    unreal.EditorLoadingAndSavingUtils.save_map(world, LEVEL)
    log('nivel guardado', LEVEL)


for ph in PHASES:
    ph = ph.strip()
    log('fase', ph)
    {'textures': phase_textures, 'materials': phase_materials, 'gloss': phase_gloss, 'layers': phase_layers, 'meshes': phase_meshes, 'level': phase_level}[ph]()
log('FIN')
