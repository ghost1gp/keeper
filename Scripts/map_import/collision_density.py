"""Mallas de colision mas livianas para un mapa importado.

La colision de un mapa de IW es la malla entera (CTF_USE_COMPLEX_AS_SIMPLE). En los adornos chicos y muy detallados (pilas de casquillos, bolsas de
arena, neumaticos) son miles de triangulos por metro cuadrado: un cuerpo o un arma que cae encima tardaba 20-40 ms en un solo cuadro. Aca se baja la
malla de colision a DENS triangulos por m2; lo que se ve (Nanite o el LOD 0) no cambia.

Necesita el editor entero (los LOD se hacen con StaticMeshEditorSubsystem, que en el commandlet no existe):
  UnrealEditor keeper.uproject -unattended -ExecCmds="py Scripts/map_import/collision_density.py"   (se cierra solo)
"""
import collections
import unreal

MAPA = '/Game/Maps/mp_br_tut'
DENS, MIN_TRIS = 250.0, 400      # triangulos por m2 de la caja, y piso por malla
log = lambda *a: unreal.log('[COLDENS] ' + ' '.join(str(x) for x in a))


def used_with_collision():
    unreal.EditorLoadingAndSavingUtils.load_map(MAPA + '/' + MAPA.split('/')[-1])
    use = collections.Counter()
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.get_editor_property('static_mesh')
            if m and c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                use[m.get_path_name().split('.')[0]] += 1
    return use


def main():
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    n = before = after = 0
    for path, count in sorted(used_with_collision().items()):
        if not path.startswith(MAPA):
            continue
        m = unreal.load_asset(path)
        b = m.get_bounding_box(); s = b.max - b.min
        area = 2 * (s.x * s.y + s.x * s.z + s.y * s.z) / 1e4
        lod = m.get_editor_property('lod_for_collision')
        t = m.get_num_triangles(lod)
        want = max(DENS * area, MIN_TRIS)
        if t < want * 1.5:
            continue
        k = want / t
        ns = m.get_editor_property('nanite_settings')
        if ns.enabled:
            ns.set_editor_property('fallback_target', unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
            ns.set_editor_property('fallback_percent_triangles', k * ns.get_editor_property('fallback_percent_triangles'))
            sms.set_nanite_settings(m, ns, True)
        else:
            o = unreal.StaticMeshReductionOptions(auto_compute_lod_screen_size=False, reduction_settings=[
                unreal.StaticMeshReductionSettings(1.0, 1.0), unreal.StaticMeshReductionSettings(k, 0.0)])   # el LOD 1 no se dibuja nunca
            sms.set_lods(m, o)
            m.set_editor_property('lod_for_collision', 1)
        now = m.get_num_triangles(m.get_editor_property('lod_for_collision'))
        unreal.EditorAssetLibrary.save_loaded_asset(m, False)
        n += 1; before += t; after += now
        log('%6d -> %5d tri (%.0f -> %.0f por m2) x%d %s %s' % (t, now, t / area, now / area, count, 'nanite' if ns.enabled else 'lod 1', m.get_name()))
    log('mallas', n, 'triangulos', before, '->', after)


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
