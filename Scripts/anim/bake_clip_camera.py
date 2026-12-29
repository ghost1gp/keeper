"""Clips de correr de MWIII: descuenta del arma el movimiento de la cámara del clip (tag_camera). Commandlet; se puede repetir.

En IW la cámara es tag_view x tag_camera y el arma cuelga de tag_view: en pantalla el arma se mueve lo que se mueve su hueso MENOS lo que
se mueve la cámara. En los clips *_sprint_loop y *_super_sprint_loop de MWIII (M4, Kastov, cuchillo, puños) las dos van juntas (en el
primer cuadro, tag_weapon y tag_camera están corridos igual: 0 / -5,0 / -1,3 cm). El juego no mueve su cámara con esos clips, así que
el arma se paseaba hasta 6 cm de más. Acá pasa a tag_ads (de donde cuelgan brazos y arma) con el signo cambiado, y tag_camera queda en cero.
Quitar antes el solo-lectura de los .uasset.
"""
import unreal
AL = unreal.AnimationLibrary
W = '/Game/_main/placeholder/anim/wp/'
CLIPS = ['%s_%s' % (p, s) for p in ('mike4/vm_p01_ar_mike4', 'kastov762/vm_p04_ar_akilo', 'knife/vm_p33_me_tac_knife', 'fists/vm_fists') for s in ('sprint_loop', 'super_sprint_loop')]
L = lambda *a: unreal.log_warning('[BAKE] ' + ' '.join(str(x) for x in a))
for c in CLIPS:
    seq = unreal.load_asset(W + c)
    names = [str(x) for x in AL.get_animation_track_names(seq)]
    if 'tag_camera' not in names or 'tag_ads' not in names:
        L('sin pistas', c)
        continue
    n = AL.get_num_keys(seq) if hasattr(AL, 'get_num_keys') else AL.get_num_frames(seq) + 1
    cam = [AL.get_bone_pose_for_frame(seq, 'tag_camera', f, False) for f in range(n)]
    ads = [AL.get_bone_pose_for_frame(seq, 'tag_ads', f, False) for f in range(n)]
    big = max(max(abs(k.translation.x), abs(k.translation.y), abs(k.translation.z)) for k in cam)
    if big < 0.05:
        L('ya estaba', c)
        continue
    V = unreal.Vector
    ctl = seq.controller
    ctl.open_bracket('camara del clip', False)
    one = [V(1, 1, 1)] * n
    ok1 = ctl.set_bone_track_keys('tag_ads', [V(a.translation.x - k.translation.x, a.translation.y - k.translation.y, a.translation.z - k.translation.z) for a, k in zip(ads, cam)], [a.rotation for a in ads], one, False)
    ok2 = ctl.set_bone_track_keys('tag_camera', [V(0, 0, 0)] * n, [k.rotation for k in cam], one, False)
    ctl.close_bracket(False)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(seq, False)
    a = AL.get_bone_pose_for_frame(seq, 'tag_ads', 0, False).translation
    L(c, 'claves', n, 'camara max %.1f cm' % big, 'pistas', ok1, ok2, 'guardado', saved, 'tag_ads[0] %.1f %.1f %.1f' % (a.x, a.y, a.z))
