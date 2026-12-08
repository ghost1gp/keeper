"""Vuelca las capas de disparo (FirstShot / LowAmmo / LastShot / sostenido / eco / atmo) de los DA de arma."""
import unreal

for path in ("/Game/_main/DA_Weapon_Kastov762", "/Game/_main/DA_Weapon_M4"):
    da = unreal.load_asset(path)
    unreal.log(f"[FIRELAYERS] === {path}: {da}")
    if not da:
        continue
    try:
        recv = da.get_editor_property("receiver") if "receiver" in [p for p in dir(da)] else None
    except Exception:
        recv = None
    # Buscar el DA de receptor con FireSounds
    cands = [da]
    for pn in dir(da):
        if pn.startswith("_"):
            continue
        try:
            v = da.get_editor_property(pn)
        except Exception:
            continue
        if isinstance(v, unreal.DataAsset):
            cands.append(v)
    for c in cands:
        try:
            fs = c.get_editor_property("fire_sounds")
        except Exception:
            continue
        unreal.log(f"[FIRELAYERS] receptor {c.get_path_name()}")
        for p in ("shot", "shot_lfe", "mech", "mech_ads", "first_shot", "first_shot_ads", "low_ammo", "low_ammo_ads",
                  "last_shot", "last_shot_ads", "last_shot_fire", "last_shot_mech", "last_shot_mech_ads", "dry_fire",
                  "echo_near", "echo_far", "atmo_exterior", "atmo_interior"):
            try:
                arr = fs.get_editor_property(p)
                names = [a.get_name() if a else "NULL" for a in arr]
                unreal.log(f"[FIRELAYERS]   {p}: {len(arr)} {names[:2]}{'...' if len(names) > 2 else ''}")
            except Exception as e:
                unreal.log(f"[FIRELAYERS]   {p}: ? {e}")
        for p in ("volume", "shot_volume", "lfe_volume", "mech_volume", "first_shot_volume", "low_ammo_volume",
                  "last_shot_volume", "sustained_shot_attenuation_db", "low_ammo_rounds", "atmo_volume",
                  "echo_near_delay", "echo_near_volume", "echo_far_delay", "echo_far_volume"):
            try:
                unreal.log(f"[FIRELAYERS]   {p} = {fs.get_editor_property(p)}")
            except Exception as e:
                unreal.log(f"[FIRELAYERS]   {p}: ? {e}")
