"""M_PP_Blast: lo que se ve cegado o aturdido (UMW19LookSubsystem::SetBlast). Va despues del tonemapper, sobre la imagen ya terminada.
Parametros de 0 a 1: White (pantalla blanca), Ghost (imagen del fogonazo pegada, GhostTex), Blur, Double (se ve doble) y Desat (sin color). Commandlet.
"""
import unreal
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; U = unreal; eal = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools(); FX, NAME = '/Game/_main/fx', 'M_PP_Blast'; PATH = FX + '/' + NAME
L = lambda *a: unreal.log_warning('[BLAST] ' + ' '.join(str(x) for x in a))
m = unreal.load_asset(PATH) if eal.does_asset_exist(PATH) else AT.create_asset(NAME, FX, unreal.Material, unreal.MaterialFactoryNew())
for _ in range(8): M.delete_all_material_expressions(m)
m.set_editor_property('material_domain', U.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property('blendable_location', U.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
y = -800


def node(cls, x=-900, **props):
    global y
    y += 130; e = M.create_material_expression(m, getattr(U, 'MaterialExpression' + cls), x, y)
    for k, v in props.items(): e.set_editor_property(k, v)
    return e


scene = node('SceneTexture', scene_texture_id=U.SceneTextureId.PPI_POST_PROCESS_INPUT0)
ghost = node('TextureObjectParameter', parameter_name='GhostTex', texture=unreal.load_asset('/Engine/EngineResources/Black'), sampler_type=U.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
ins = dict(Scene=(scene, 'Color'), Tex=(ghost, ''), T=(node('Time'), ''))
for k in ('White', 'Ghost', 'Blur', 'Double', 'Desat'): ins[k] = (node('ScalarParameter', parameter_name=k, default_value=0.0), '')
CODE = '''
#define SC(p) SceneTextureLookup(ClampSceneTextureUV(ViewportUVToSceneTextureUV(p, 14), 14), 14, true).rgb
float2 uv = GetViewportUV(Parameters);
float3 c = Scene.rgb;
if (Blur + Double > 0.003)
{
    // Doble: dos copias que se separan y se juntan despacio. Borroso: dos anillos de muestras alrededor de cada una.
    float2 sep = float2(cos(T * 1.7) * 0.75 + 0.55, sin(T * 1.1) * 0.35) * 0.030 * Double;
    float2 asp = float2(View.ViewSizeAndInvSize.y * View.ViewSizeAndInvSize.z, 1);
    c = 0;
    [loop] for (int k = 0; k < 2; k++)
    {
        float2 p = uv + (k ? sep : -sep);
        float3 a = SC(p) * 2; float w = 2;
        if (Blur > 0.003)
        {
            [loop] for (int i = 0; i < 12; i++)
            {
                float an = i * 0.5236 + (i & 1) * 0.26, r = (i & 1) ? 0.012 : 0.0055;
                a += SC(p + float2(cos(an), sin(an)) * asp * r * Blur); w += 1;
            }
        }
        c += a / w * (k ? 0.42 : 0.58);
    }
}
float lum = dot(c, float3(0.3, 0.59, 0.11));
c = lerp(c, lum.xxx, saturate(Desat));
if (Ghost > 0.003)
{
    // La foto del momento del fogonazo, sobreexpuesta y casi sin color, con las sombras lavadas: es lo que queda quemado en la vista.
    float3 g = Texture2DSampleLevel(Tex, TexSampler, uv, 0.8).rgb;
    float3 avg = Texture2DSampleLevel(Tex, TexSampler, float2(0.5, 0.5), 9).rgb;
    g = lerp(g, dot(g, float3(0.3, 0.59, 0.11)).xxx, 0.65) / max(dot(avg, float3(0.3, 0.59, 0.11)), 0.0001) * 0.55;
    g = pow(saturate(g / (1 + g) * 1.25), 0.4545);
    g = lerp(g, 1, 0.22) * float3(1.0, 0.985, 0.94);
    c = lerp(c, g, saturate(Ghost));
}
return lerp(c, float3(1.0, 0.995, 0.98), saturate(White));
'''
code = node('Custom', -400, code=CODE, output_type=U.CustomMaterialOutputType.CMOT_FLOAT3)
lst = []
for k in ins:
    i = U.CustomInput(); i.set_editor_property('input_name', k); lst.append(i)
code.set_editor_property('inputs', lst)
for k, (a, o) in ins.items():
    if not M.connect_material_expressions(a, o, code, k): unreal.log_error('[BLAST] no conecta ' + k)
if not M.connect_material_property(code, '', P.MP_EMISSIVE_COLOR): unreal.log_error('[BLAST] emisivo')
M.recompile_material(m); eal.save_loaded_asset(m, False); L('listo', M.get_num_material_expressions(m))
