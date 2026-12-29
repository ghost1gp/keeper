"""Importa en UE un mapa convertido por c2m_convert.py (OBJ + manifest.json) + texturas TGA + _mats.json.

Fases (variable de entorno MAPIMPORT_PHASES, separadas por coma; por defecto todas):
  textures  -> /Game/Maps/<mapa>/Textures   (color sRGB, normal TC_Normalmap, gloss/reveal grises lineales)
  materials -> masters /Game/Maps/_IW/M_IW_Opaque y M_IW_Masked + una instancia por material del mapa
  meshes    -> /Game/Maps/<mapa>/Meshes     (importador OBJ clasico; Nanite en mallas opacas; colision compleja)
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


def phase_materials():
    mo = build_master('M_IW_Opaque', False)
    mm = build_master('M_IW_Masked', True)
    used = set()
    for me in man['meshes']:
        for r in me['mats_raw']:
            used.add(r)
    n = 0
    for name in sorted(used):
        if name.startswith(SKIP_MATS):
            continue
        an = 'MI_' + safe(name)
        path = MATS + '/' + an
        mode = mat_mode(name)
        if eal.does_asset_exist(path):
            writable(path)
            mi = unreal.load_asset(path)
        else:
            mi = at.create_asset(an, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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
    sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=-32, yaw=135), False)
    lc = sun.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(10.0)
    lc.set_editor_property('atmosphere_sun_light', True)
    lc.set_editor_property('dynamic_shadow_distance_movable_light', 20000.0)
    sun.set_actor_label('Sun'); sun.set_folder_path('Lighting')
    sky = eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    sky.set_actor_label('SkyAtmosphere'); sky.set_folder_path('Lighting')
    sl = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, 0, 0))
    slc = sl.light_component
    slc.set_mobility(unreal.ComponentMobility.MOVABLE)
    slc.set_editor_property('real_time_capture', True)
    sl.set_actor_label('SkyLight'); sl.set_folder_path('Lighting')
    fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    fc = fog.component
    fc.set_editor_property('fog_density', 0.02)
    fc.set_editor_property('fog_height_falloff', 0.2)
    fog.set_actor_label('HeightFog'); fog.set_folder_path('Lighting')
    try:
        cl = eas.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        cl.set_actor_label('Clouds'); cl.set_folder_path('Lighting')
    except Exception as e:
        log('sin nubes', e)
    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    ppv.set_editor_property('unbound', True)
    s = ppv.settings
    s.set_editor_property('override_auto_exposure_min_brightness', True); s.set_editor_property('auto_exposure_min_brightness', 0.0)
    s.set_editor_property('override_auto_exposure_max_brightness', True); s.set_editor_property('auto_exposure_max_brightness', 3.5)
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
    unreal.EditorLoadingAndSavingUtils.save_map(world, LEVEL)
    log('nivel guardado', LEVEL)


for ph in PHASES:
    ph = ph.strip()
    log('fase', ph)
    {'textures': phase_textures, 'materials': phase_materials, 'meshes': phase_meshes, 'level': phase_level}[ph]()
log('FIN')
