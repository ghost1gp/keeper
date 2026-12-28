"""Materiales de explosiones, humo y marcas de impacto: maestros M_FXB_* y una instancia por hoja (fx/sheet/MI_*).
Los dibuja MW19BurstFX.cpp en tandas de sprites. Commandlet, despues de equip_import.py. Vuelve a armar lo que exista.

Lo que trae cada vertice (UMW19SpriteBatchComponent): UV0 = cuadro actual, UV1 = cuadro siguiente, UV2.x = distancia de borde suave (cm, parte
entera) + mezcla entre los dos cuadros (parte decimal), UV2.y = luz propia, UV3 = posicion dentro del sprite, color = tinte y opacidad.
"""
import unreal, sys
sys.path.insert(0, 'D:/Unreal Projects/keeper/Scripts/equipment')
from equip_list import DECALS, SHEETS, TEX
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; U = unreal; eal = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools(); FX = '/Game/_main/fx'; SHEET = FX + '/sheet'
L = lambda *a: unreal.log_warning('[FXM] ' + ' '.join(str(x) for x in a))
ST = unreal.MaterialSamplerType; BM = unreal.BlendMode; TL = unreal.TranslucencyLightingMode
OT = {1: U.CustomMaterialOutputType.CMOT_FLOAT1, 3: U.CustomMaterialOutputType.CMOT_FLOAT3, 4: U.CustomMaterialOutputType.CMOT_FLOAT4}


class Mat:
    """Un material nuevo (o vaciado) y atajos para armar su grafo."""
    def __init__(s, name, **props):
        path = '%s/%s' % (FX, name)
        s.m = unreal.load_asset(path) if eal.does_asset_exist(path) else AT.create_asset(name, FX, unreal.Material, unreal.MaterialFactoryNew())
        for _ in range(8): M.delete_all_material_expressions(s.m)
        for k, v in props.items(): s.m.set_editor_property(k, v)
        s.y = -800

    def n(s, cls, x=-900, **props):
        s.y += 130; e = M.create_material_expression(s.m, getattr(U, 'MaterialExpression' + cls), x, s.y)
        for k, v in props.items(): e.set_editor_property(k, v)
        return e

    def link(s, a, out, b, inp):
        if not M.connect_material_expressions(a, out, b, inp): unreal.log_error('[FXM] no conecta %s.%s -> %s.%s' % (a.get_name(), out, b.get_name(), inp))

    def out(s, a, prop, out=''):
        if not M.connect_material_property(a, out, prop): unreal.log_error('[FXM] propiedad %s' % prop)

    def tex(s, name, default, uv=None, kind=ST.SAMPLERTYPE_COLOR):
        e = s.n('TextureSampleParameter2D', parameter_name=name, texture=unreal.load_asset(default), sampler_type=kind)
        if uv is not None: s.link(uv, '', e, 'UVs')
        return e

    def scalar(s, name, v): return s.n('ScalarParameter', parameter_name=name, default_value=v)

    def code(s, text, size, **inputs):
        """Nodo Custom: inputs = nombre -> (nodo, salida)."""
        e = s.n('Custom', -400, code=text, output_type=OT[size]); lst = []
        for k in inputs:
            i = U.CustomInput(); i.set_editor_property('input_name', k); lst.append(i)
        e.set_editor_property('inputs', lst)
        for k, (a, o) in inputs.items(): s.link(a, o, e, k)
        return e

    def save(s):
        M.recompile_material(s.m); eal.save_loaded_asset(s.m, False); L(s.m.get_name(), 'listo')


def sheet_inputs(m, default):
    uv = [m.n('TextureCoordinate', coordinate_index=i) for i in range(4)]
    a, b = m.tex('Sheet', default, uv[0]), m.tex('Sheet', default, uv[1])
    return uv, a, b, m.n('VertexColor'), m.n('PixelDepth')


FADE = ' * saturate((PD - Near0) / max(Near1, 1))'   # pegado a la camara se apaga: un sprite cortado por la pantalla se nota


def smoke(name, lighting, **props):
    m = Mat(name, blend_mode=BM.BLEND_TRANSLUCENT, translucency_lighting_mode=lighting, two_sided=True, **props)
    uv, a, b, v, pd = sheet_inputs(m, TEX + '/T_fx_billow')
    lift, gain, n0, n1, flat = m.scalar('ShadeLift', 0.0), m.scalar('AlphaGain', 1.0), m.scalar('Near0', 12.0), m.scalar('Near1', 90.0), m.scalar('Flat', 0.6)
    col = m.code('float4 t = lerp(A, B, frac(P.x)); return lerp(t.rgb, 1, Lift) * V.rgb;', 3, A=(a, 'RGBA'), B=(b, 'RGBA'), P=(uv[2], ''), V=(v, ''), Lift=(lift, ''))
    al = m.code('return saturate(lerp(A, B, frac(P.x)) * Gain) * V' + FADE + ';', 1, A=(a, 'A'), B=(b, 'A'), P=(uv[2], ''), V=(v, 'A'), Gain=(gain, ''), PD=(pd, ''), Near0=(n0, ''), Near1=(n1, ''))
    soft = m.code('return max(floor(P.x), 0.5);', 1, P=(uv[2], '')); fade = m.n('DepthFade', -150); m.link(al, '', fade, 'Opacity'); m.link(soft, '', fade, 'FadeDistance')
    # cada sprite se ilumina como una bola, no como un plano
    nrm = m.code('float2 q = Q * 2 - 1; return normalize(float3(q, sqrt(saturate(1 - dot(q, q))) + Flat)) * Parameters.TwoSidedSign;', 3, Q=(uv[3], ''), Flat=(flat, ''))
    em = m.code('return C * P.y;', 3, C=(col, ''), P=(uv[2], ''))
    one, zero = m.n('Constant', r=1.0), m.n('Constant', r=0.0)
    for e, p in ((col, P.MP_BASE_COLOR), (fade, P.MP_OPACITY), (nrm, P.MP_NORMAL), (em, P.MP_EMISSIVE_COLOR), (one, P.MP_ROUGHNESS), (zero, P.MP_SPECULAR)): m.out(e, p)
    m.save(); return m.m


def add(name):
    m = Mat(name, blend_mode=BM.BLEND_ADDITIVE, shading_model=U.MaterialShadingModel.MSM_UNLIT, two_sided=True, enable_responsive_aa=True)
    uv, a, b, v, pd = sheet_inputs(m, TEX + '/T_fx_bright')
    n0, n1 = m.scalar('Near0', 5.0), m.scalar('Near1', 30.0)
    al = m.code('return V' + FADE + ';', 1, V=(v, 'A'), PD=(pd, ''), Near0=(n0, ''), Near1=(n1, ''))
    soft = m.code('return max(floor(P.x), 0.5);', 1, P=(uv[2], '')); fade = m.n('DepthFade', -150); m.link(al, '', fade, 'Opacity'); m.link(soft, '', fade, 'FadeDistance')
    em = m.code('return lerp(A, B, frac(P.x)) * V.rgb * P.y * K;', 3, A=(a, 'RGB'), B=(b, 'RGB'), P=(uv[2], ''), V=(v, ''), K=(fade, ''))
    m.out(em, P.MP_EMISSIVE_COLOR); m.save(); return m.m


def fog(name):
    """Bola de humo pareja: cuanto humo cruza el rayo de cada pixel hasta lo que hay detras, con densidad (1 - r2/R2). UV0 = radio y densidad (1/cm), UV1 = aplastado en Z y sol que devuelve."""
    m = Mat(name, blend_mode=BM.BLEND_TRANSLUCENT, translucency_lighting_mode=TL.TLM_VOLUMETRIC_NON_DIRECTIONAL, two_sided=True, disable_depth_test=True)
    pos = m.n('WorldPosition', world_position_shader_offset=U.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    cen = m.n('ActorPositionWS', origin_type=U.PositionOrigin.CAMERA_RELATIVE); sd, pd = m.n('SceneDepth'), m.n('PixelDepth')
    u0, u1, v = m.n('TextureCoordinate', coordinate_index=0), m.n('TextureCoordinate', coordinate_index=1), m.n('VertexColor')
    al = m.code('''float len = length(X); float3 d = X / len; float back = SD * len / max(PD, 0.01);
float3 k = float3(1, 1, Z.x); float3 o = -C * k; float3 v = d * k; float s = length(v); v /= s;
float R = RD.x; float tc = -dot(o, v); float b2 = dot(o, o) - tc * tc; float h2 = R * R - b2; if (h2 <= 0) return 0;
float h = sqrt(h2); float t0 = max(-h, -tc); float t1 = min(h, back * s - tc); if (t1 <= t0) return 0;
float I = (1 - b2 / (R * R)) * (t1 - t0) - (t1 * t1 * t1 - t0 * t0 * t0) / (3 * R * R);
return (1 - exp(-RD.y * max(I, 0) / s)) * V;''', 1, X=(pos, ''), C=(cen, ''), SD=(sd, ''), PD=(pd, ''), RD=(u0, ''), Z=(u1, ''), V=(v, 'A'))
    one, zero = m.n('Constant', r=1.0), m.n('Constant', r=0.0)
    em = m.code('return V.rgb * Z.y;', 3, V=(v, ''), Z=(u1, ''))   # UV1.y = sol que devuelve
    m.out(em, P.MP_EMISSIVE_COLOR)
    m.out(v, P.MP_BASE_COLOR); m.out(al, P.MP_OPACITY); m.out(one, P.MP_ROUGHNESS); m.out(zero, P.MP_SPECULAR); m.save(); return m.m


def decal(name, scorch):
    m = Mat(name, material_domain=U.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=BM.BLEND_TRANSLUCENT)
    t = m.tex('Tex', TEX + ('/T_decal_scorch_1' if scorch else '/T_decal_concrete_1')); life = m.n('DecalLifetimeOpacity')
    op, ro = m.scalar('Opacity', 0.9), m.scalar('Rough', 0.95 if scorch else 0.85); tint = m.n('VectorParameter', parameter_name='Tint', default_value=U.LinearColor(0.012, 0.0105, 0.009, 1) if scorch else U.LinearColor(1, 1, 1, 1))
    al = m.code('return saturate(A * K) * F;', 1, A=(t, 'A'), K=(op, ''), F=(life, '')); col = m.code('return T * C;', 3, T=(t, 'RGB'), C=(tint, ''))
    if not scorch: m.out(m.tex('TexN', TEX + '/T_decal_concrete_1_n', kind=ST.SAMPLERTYPE_NORMAL), P.MP_NORMAL, 'RGB')
    m.out(col, P.MP_BASE_COLOR); m.out(al, P.MP_OPACITY); m.out(ro, P.MP_ROUGHNESS); m.save(); return m.m


S = smoke('M_FXB_Smoke', TL.TLM_VOLUMETRIC_DIRECTIONAL)
D = smoke('M_FXB_Debris', TL.TLM_VOLUMETRIC_DIRECTIONAL, enable_responsive_aa=True)
A = add('M_FXB_Add'); fog('M_FXB_Fog'); DE, SC = decal('M_FXB_Decal', 0), decal('M_FXB_Scorch', 1)


def inst(name, parent, tex, scalars={}):
    path = '%s/%s' % (SHEET, name)
    i = unreal.load_asset(path) if eal.does_asset_exist(path) else AT.create_asset(name, SHEET, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, parent)
    for k, t in tex.items():
        a = unreal.load_asset('%s/%s' % (TEX, t))
        if not a: L('FALTA', t); continue
        M.set_material_instance_texture_parameter_value(i, k, a)
    for k, v in scalars.items(): M.set_material_instance_scalar_parameter_value(i, k, v)
    M.update_material_instance(i); eal.save_loaded_asset(i, False)


count = 0
for n, (kind, files, side) in SHEETS.items():
    if not n.startswith('T_fx_'): continue
    chunks = 'debris' in n; inst('MI_' + n[2:], A if kind == 'e' else D if chunks else S, dict(Sheet=n), dict(Flat=0.2) if chunks else {}); count += 1
for k, names in DECALS.items():
    for i in range(1, len(names) + 1):
        n = 'T_decal_%s_%d' % (k, i); inst('MI_' + n[2:], SC if k == 'scorch' else DE, dict(Tex=n) if k == 'scorch' else dict(Tex=n, TexN=n + '_n')); count += 1
L('instancias', count, 'FIN')
