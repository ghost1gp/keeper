# Ghost (2026-12-27): el SkyLight tenia el hemisferio inferior en negro y el proyecto no usa reflejos (r.ReflectionMethod=0): los
# metales lisos reflejaban negro hacia abajo. Se pone la luz que devuelve el piso (albedo x sol / pi, tirando a bajo).
import unreal, os
COL = {'/Game/proto': (0.18, 0.17, 0.155), '/Game/Maps/mp_br_tut/mp_br_tut': (0.16, 0.152, 0.14)}
for mp, c in COL.items():
    unreal.EditorLoadingAndSavingUtils.load_map(mp)
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if not isinstance(a, unreal.SkyLight): continue
        k = a.get_component_by_class(unreal.SkyLightComponent); a.modify(); k.set_editor_property('lower_hemisphere_color', unreal.LinearColor(*c, 1)); k.set_editor_property('lower_hemisphere_is_black', True)
        p = a.get_outermost() if not a.get_package() else a.get_package(); f = unreal.SystemLibrary.get_system_path(p) if False else None
        n = p.get_name(); rel = n[len('/Game/'):]; root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
        for ext in ('.uasset', '.umap'):
            if os.path.exists(root + rel + ext): os.chmod(root + rel + ext, 0o666)
        unreal.log('[SKY] %s %s guardado=%s' % (a.get_name(), n, unreal.EditorLoadingAndSavingUtils.save_packages([p], False)))
unreal.SystemLibrary.quit_editor()
