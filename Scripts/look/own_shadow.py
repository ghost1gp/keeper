"""M_OwnShadow: material del cuerpo, la cabeza y el arma propios mientras se juega en primera persona (AMW19Character::UpdateOwnShadow).
Esas mallas estan ocultas para el dueño y solo dan su sombra. Lo que queda entre la camara y el sol se aplasta, sobre la linea de la luz,
en un plano del otro lado de la camara: la silueta de la sombra es la misma, pero ya no cae sobre los brazos ni el arma. Commandlet."""
import unreal
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; U = unreal; eal = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools(); FX = '/Game/_main/fx'; name = 'M_OwnShadow'; path = FX + '/' + name
CODE = '''
// Solo en la sombra del sol: con las luces del lugar el cuerpo queda entero.
if (dot(-ResolvedView.ViewForward, Sol) < 0.9995) return 0;
float3 d = Parameters.WorldPosition - ResolvedView.TranslatedWorldCameraOrigin;
float t = dot(d, Sol);
return (t > -Margen && length(d - t * Sol) < Radio) ? -Sol * (t + Margen) : float3(0, 0, 0);
'''
m = unreal.load_asset(path) if eal.does_asset_exist(path) else AT.create_asset(name, FX, unreal.Material, unreal.MaterialFactoryNew())
for _ in range(8): M.delete_all_material_expressions(m)
m.set_editor_property('shading_model', U.MaterialShadingModel.MSM_UNLIT)
code = M.create_material_expression(m, U.MaterialExpressionCustom, -300, 0)
code.set_editor_property('code', CODE); code.set_editor_property('output_type', U.CustomMaterialOutputType.CMOT_FLOAT3)
ins = []
for n in ('Sol', 'Radio', 'Margen'):
    k = U.CustomInput(); k.set_editor_property('input_name', n); ins.append(k)
code.set_editor_property('inputs', ins)
sol = M.create_material_expression(m, U.MaterialExpressionVectorParameter, -700, -100); sol.set_editor_property('parameter_name', 'Sol'); sol.set_editor_property('default_value', U.LinearColor(0, 0, 0, 0))
rad = M.create_material_expression(m, U.MaterialExpressionScalarParameter, -700, 100); rad.set_editor_property('parameter_name', 'Radio'); rad.set_editor_property('default_value', 18.0)
mar = M.create_material_expression(m, U.MaterialExpressionScalarParameter, -700, 200); mar.set_editor_property('parameter_name', 'Margen'); mar.set_editor_property('default_value', 14.0)
ok = M.connect_material_expressions(sol, '', code, 'Sol') and M.connect_material_expressions(rad, '', code, 'Radio') and M.connect_material_expressions(mar, '', code, 'Margen')
# Python no ofrece el desplazamiento de vertices como salida del material: lo conecta cg_matWpo.
code.set_editor_property('desc', 'WPO'); eal.save_loaded_asset(m, False)
unreal.SystemLibrary.execute_console_command(None, 'cg_matWpo ' + path)
for u in (U.MaterialUsage.MATUSAGE_SKELETAL_MESH,): M.set_material_usage(m, u)
M.recompile_material(m); eal.save_loaded_asset(m, False)
unreal.log_warning('[OWNSHADOW] %s' % ('listo' if ok else 'NO CONECTA'))
