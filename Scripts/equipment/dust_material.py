"""M_FX_Dust: polvo de bala, de golpe y humo de boca que dibuja AMW19SpriteFX (un plano con una hoja de cuadros). Commandlet.
Reemplaza a M_FX_Smoke / M_FX_SmokeInv, que daban siempre el mismo gris: negro al sol y claro en un lugar oscuro. Este recibe la luz del lugar.
La hoja trae la densidad en R (Invert = 1: al reves, humo oscuro sobre blanco).
"""
import unreal
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; U = unreal; eal = unreal.EditorAssetLibrary
OT = {1: U.CustomMaterialOutputType.CMOT_FLOAT1, 2: U.CustomMaterialOutputType.CMOT_FLOAT2, 3: U.CustomMaterialOutputType.CMOT_FLOAT3}
PATH = '/Game/_main/fx/M_FX_Dust'
if eal.does_asset_exist(PATH): eal.delete_asset(PATH)
m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_FX_Dust', '/Game/_main/fx', unreal.Material, unreal.MaterialFactoryNew())
for k, v in dict(blend_mode=U.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=U.TranslucencyLightingMode.TLM_VOLUMETRIC_DIRECTIONAL, two_sided=True).items(): m.set_editor_property(k, v)
Y = [-800]


def n(cls, x=-900, **props):
    Y[0] += 130; e = M.create_material_expression(m, getattr(U, 'MaterialExpression' + cls), x, Y[0])
    for k, v in props.items(): e.set_editor_property(k, v)
    return e


def link(a, out, b, inp):
    if not M.connect_material_expressions(a, out, b, inp): unreal.log_error('[DUST] no conecta %s -> %s' % (a.get_name(), inp))


def code(text, size, **inputs):
    e = n('Custom', -400, code=text, output_type=OT[size]); lst = []
    for k in inputs:
        i = U.CustomInput(); i.set_editor_property('input_name', k); lst.append(i)
    e.set_editor_property('inputs', lst)
    for k, a in inputs.items(): link(a, '', e, k)
    return e


def scalar(name, v): return n('ScalarParameter', parameter_name=name, default_value=v)


q = n('TextureCoordinate'); frame, cols, rows = scalar('Frame', 0), scalar('Cols', 1), scalar('Rows', 1)
uv = code('float f = floor(Frame); return (Q + float2(fmod(f, Cols), floor(f / Cols))) / float2(Cols, Rows);', 2, Q=q, Frame=frame, Cols=cols, Rows=rows)
tex = n('TextureSampleParameter2D', parameter_name='Tex', texture=unreal.load_asset('/Game/_main/fx/tex/T_vfx_vol_dust_impact_anim_1_c'), sampler_type=U.MaterialSamplerType.SAMPLERTYPE_COLOR); link(uv, '', tex, 'UVs')
inv, gain, op, inten = scalar('Invert', 0), scalar('Gain', 1.3), scalar('Opacity', 1), scalar('Intensity', 1)
color = n('VectorParameter', parameter_name='Color', default_value=U.LinearColor(1, 1, 1, 1)); pd = n('PixelDepth')
n0, n1 = scalar('Near0', 4), scalar('Near1', 30)
dens = code('return lerp(T.r, 1 - T.r, Invert);', 1, T=tex, Invert=inv)
base = code('return C.rgb * K * lerp(0.75, 1, saturate(D));', 3, C=color, K=inten, D=dens)       # lo mas denso devuelve mas luz
al = code('return saturate(D * Gain) * O * saturate((PD - Near0) / max(Near1, 1));', 1, D=dens, Gain=gain, O=op, PD=pd, Near0=n0, Near1=n1)
fade = n('DepthFade', -150); link(al, '', fade, 'Opacity'); link(scalar('Soft', 7), '', fade, 'FadeDistance')
nrm = code('float2 q = Q * 2 - 1; return normalize(float3(q.x, -q.y, sqrt(saturate(1 - dot(q, q))) + 0.7)) * Parameters.TwoSidedSign;', 3, Q=q)
one, zero = n('Constant', r=1.0), n('Constant', r=0.0)
for e, p in ((base, P.MP_BASE_COLOR), (fade, P.MP_OPACITY), (nrm, P.MP_NORMAL), (one, P.MP_ROUGHNESS), (zero, P.MP_SPECULAR)):
    if not M.connect_material_property(e, '', p): unreal.log_error('[DUST] propiedad %s' % p)
M.recompile_material(m); eal.save_loaded_asset(m, False); unreal.log_warning('[DUST] M_FX_Dust listo')
