"""M_PP_MenuBlurH y M_PP_MenuBlurV: el juego borroso detras de la pausa (UMW19LookSubsystem::SetMenuBlur). Dos pasadas de una campana de Gauss de 26 px a 1080p
(medido en la pausa de MW19), encadenadas por prioridad despues del tonemapper. Commandlet."""
import unreal
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; U = unreal; eal = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools(); FX = '/Game/_main/fx'
CODE = '''
// 53 muestras cada 0.1 sigma (2.6 px): mas separadas dejan rayas en los bordes fuertes.
float2 uv = GetViewportUV(Parameters), dir = %s;
float s = 26.0 / 1080.0 * 0.1;
float3 c = 0; float w = 0;
[loop] for (int i = -26; i <= 26; i++)
{
    float2 p = clamp(uv + dir * (i * s), 0.001, 0.999);
    float g = exp(-0.005 * i * i);
    c += SceneTextureLookup(ClampSceneTextureUV(ViewportUVToSceneTextureUV(p, 14), 14), 14, true).rgb * g; w += g;
}
return c / w;
'''
for i, (name, d) in enumerate((('M_PP_MenuBlurH', 'float2(View.ViewSizeAndInvSize.y * View.ViewSizeAndInvSize.z, 0)'), ('M_PP_MenuBlurV', 'float2(0, 1)'))):
    path = FX + '/' + name
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else AT.create_asset(name, FX, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(8): M.delete_all_material_expressions(m)
    m.set_editor_property('material_domain', U.MaterialDomain.MD_POST_PROCESS)
    m.set_editor_property('blendable_location', U.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    m.set_editor_property('blendable_priority', i)
    # Sin este nodo el motor no ata la imagen de entrada al material.
    scene = M.create_material_expression(m, U.MaterialExpressionSceneTexture, -700, 0); scene.set_editor_property('scene_texture_id', U.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    code = M.create_material_expression(m, U.MaterialExpressionCustom, -300, 0)
    code.set_editor_property('code', CODE % d); code.set_editor_property('output_type', U.CustomMaterialOutputType.CMOT_FLOAT3)
    k = U.CustomInput(); k.set_editor_property('input_name', 'Scene'); code.set_editor_property('inputs', [k])
    ok = M.connect_material_expressions(scene, 'Color', code, 'Scene') and M.connect_material_property(code, '', P.MP_EMISSIVE_COLOR)
    M.recompile_material(m); eal.save_loaded_asset(m, False)
    unreal.log_warning('[BLUR] %s %s prioridad %s' % (name, 'listo' if ok else 'NO CONECTA', m.get_editor_property('blendable_priority')))
