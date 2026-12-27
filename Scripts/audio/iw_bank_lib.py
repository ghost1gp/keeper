# Generador de bancos de alias IW para cualquier arma de MW19 (2026-12-11). Lo usan iw_weapon_bank.py (MP5) e
# iw_bank_<arma>.py. Ver Docs/IW_WEAPON_AUDIO.md, "Agregar un arma".
#
# build_bank(code="mike4", ...) hace todo:
#   1. Lee la tabla de alias de IW (greyhound xrawfiles/weapon_<clase>_<code>.all.sabs.csv) y toma los alias de disparo del
#      jugador de esa arma (weap_<code>_fire_*_plr*, dryfire, disconnector; nada npc ni sup).
#   2. Busca cada wav: primero el original de Cordycep (mismo nombre y calidad que la tabla), después los volcados de
#      greyhound. Si falta, usa `substitutes` (base de IW -> base de reemplazo de la MISMA clase) o lo deja fuera y lo avisa.
#   3. Importa en PCM + ForceInline, ruteado al bus SMX_IWWeaponFire. Los wav del arma van a /Game/_main/audio/iw/<code>;
#      los compartidos (aire de la clase, gatillo de otra arma) a su propia carpeta y se REUSAN si ya existen (otro banco
#      los referencia: borrarlos lo rompería).
#   4. Arma el banco con la PLANTILLA de volúmenes de la MP5 (medida capa por capa, 2026-12-26) y su EQ. `overrides` cambia campos por alias (clave = sufijo: "fire_plr", "fire_plr_mech", ...).
#   5. Pone el banco en el DA del arma (IWSoundBank). FireSounds (sistema anterior) no se toca: snd_iwFire 0 vuelve a él.
import csv
import glob
import os
import re
import shutil
import stat
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
TABLES = "D:/greyhound/exported_files/modern_warfare_4/xrawfiles"
# Orden de búsqueda de los wav: originales de Cordycep primero.
ROOTS = [
    "D:/Cordycep-2.9.5.0/exported_files/mw_2019/sounds/weapons",
    "D:/Unreal Assets/Sounds/wpn",
    "D:/Unreal Assets/Sounds/weapons",
    "D:/greyhound/exported_files/modern_warfare_4/sounds/weapons",
]
STAGE = os.path.join(SAVED, "IWAudioImport")
IW = "/Game/_main/audio/iw"
MIX = "/Game/_main/audio/mix"
LOG = []
_DONE = set()  # assets importados en esta corrida: otro alias con el mismo wav (clic de primer y último tiro) los reusa

R = unreal.IWAliasRole
T = unreal.IWAliasTrigger
SP = unreal.IWAliasSpace
WC = unreal.IWWeaponClass

# Carpeta de aire (atmo) de IW por clase: un banco que use el aire de OTRA clase lo avisa (regla: nada _ar_ en un subfusil).
CLASS_ATMO = {WC.ASSAULT_RIFLE: "ar", WC.SMG: "smg", WC.LMG: "lmg", WC.PISTOL: "pistol", WC.SNIPER: "sniper",
              WC.MARKSMAN: "dmr", WC.SHOTGUN: "shotgun", WC.LAUNCHER: "launcher"}

# Plantilla por sufijo de alias: MP5 medida capa por capa el 2026-12-26 (Scripts/video/iw_calib/layers, video
# 2026-12-26 21-04-33.mp4 + 2026-12-11): en cada disparo del video se encontró el wav exacto, su tono y su instante, y las
# ganancias salen de mínimos cuadrados y de la energía en tercios de octava, comparando keeper con el mismo recorte a 0 dBFS
# y AAC que trae el video (clip.py). Los volúmenes son lineales a la salida.
#   role, trigger, vol, vol_ads, burst, burst_ads, voices, fade, skip_last, enabled
TEMPLATE = [
    ("fire_first_plr", R.FIRST_SHOT, T.FIRST_SHOT_OF_PULL, 0.42, 0.47, 0.0, -1.0, 2, 0.05, True, True),
    ("fire_plr", R.FIRE, T.EVERY_SHOT, 0.774, 0.764, 3.7, 2.8, 8, 0.08, False, True),
    ("fire_plr_mech", R.MECH, T.EVERY_SHOT, 0.439, 0.532, 3.6, 3.6, 8, 0.05, False, True),
    ("fire_plr_lfe", R.LFE, T.EVERY_SHOT, 0.290, 0.384, 3.6, 3.8, 6, 0.05, False, True),
    ("fire_plr_atmo", R.ATMO, T.EVERY_SHOT, 0.449, 0.419, 9.5, 8.4, 8, 0.25, False, True),
    # Cadena de la bala que vacía el cargador (M4 y otras): reemplaza estampido y mecánica normales en esa bala.
    ("fire_last_plr", R.LAST_SHOT, T.LAST_ROUND, 0.42, 0.47, 0.0, -1.0, 2, 0.05, False, True),
    ("fire_last_fire_plr", R.LAST_SHOT, T.LAST_ROUND, 0.774, 0.764, 3.7, 2.8, 8, 0.08, False, True),
    ("fire_last_plr_mech", R.LAST_SHOT, T.LAST_ROUND, 0.439, 0.532, 3.6, 3.6, 8, 0.05, False, True),
    # En el video de la MP5 no se oye nunca (tampoco con pocas balas): importado y apagado.
    ("disconnector_plr", R.LOW_AMMO, T.LOW_AMMO, 0.25, -1.0, 0.0, -1.0, 0, 0.05, False, False),
    # Sin referencia en video (provisional).
    ("dryfire_plr", R.DRY_FIRE, T.DRY_FIRE, 0.35, -1.0, 0.0, -1.0, 2, 0.05, False, True),
]
FIELDS = ("role", "trigger", "volume", "volume_ads", "burst_drop_db", "burst_drop_db_ads", "max_voices",
          "voice_steal_fade_sec", "skip_on_last_round", "enabled")


def _t(attack, delay, p0, p1, a0=0.0, a1=0.0):
    return dict(attack_sec=attack, delay_sec=delay, pitch_min=p0, pitch_max=p1, pitch_min_ads=a0, pitch_max_ads=a1)


# Tiempo y tono por sufijo (MW19 los sortea en cada disparo): ataque dentro del archivo, retardo respecto del ataque del
# estampido y rango de tono en cadera / ADS.
TIMING = {
    "fire_first_plr": _t(0.0215, -0.009, 0.985, 1.015),
    "fire_last_plr": _t(0.0215, -0.009, 0.985, 1.015),
    "fire_plr": _t(0.0305, 0.0, 0.945, 1.06),
    "fire_last_fire_plr": _t(0.0305, 0.0, 0.945, 1.06),
    "fire_plr_mech": _t(0.0305, 0.0, 0.985, 1.015, 0.975, 1.03),
    "fire_last_plr_mech": _t(0.0305, 0.0, 0.985, 1.015, 0.975, 1.03),
    "fire_plr_lfe": _t(0.0305, 0.0, 1.06, 1.20, 0.94, 1.01),
}
# El aire cambia según el espacio: afuera llega 17,5 ms después del estampido; en interiores de subfusil, junto con él.
ATMO = {
    "ext": dict(_t(0.021, 0.0175, 0.90, 1.10)),
    "int": dict(_t(0.021, 0.001, 0.90, 1.18), volume=0.50, volume_ads=0.47, burst_drop_db=7.3, burst_drop_db_ads=7.3),
}

# EQ del bus. Es del arma, no de la mezcla del juego: la MP5 tiene el hueco en 200-600 Hz, la M4 es casi plana.
MP5_EQ = [(580.0, -2.6, 0.8), (87.0, 4.0, 1.7), (9750.0, 3.8, 2.0), (192.0, -2.6, 1.2)]


def alias_values(suffix, key, overrides):
    """Valores de un alias: plantilla + tiempo/tono + espacio + overrides ("fire_plr_atmo" o "fire_plr_atmo:int")."""
    row = next(r for r in TEMPLATE if r[0] == suffix)
    vals = dict(zip(FIELDS, row[1:]))
    vals.update(TIMING.get(suffix, {}))
    if suffix == "fire_plr_atmo" and key:
        vals.update(ATMO[key[:3]])
    vals.update(overrides.get(suffix, {}))
    if key:
        vals.update(overrides.get("%s:%s" % (suffix, key[:3]), {}))
    return vals


def retune(code, bank_name, overrides=None, eq=None, volume=1.0):
    """Reaplica la plantilla a un banco que ya existe, sin reimportar los wav."""
    path = IW + "/" + bank_name
    writable(path)
    bank = unreal.load_asset(path)
    out = []
    aliases = bank.get_editor_property("aliases")
    has_last = any("_fire_last_" in str(a.get_editor_property("name")) for a in aliases)
    for a in aliases:
        name = str(a.get_editor_property("name"))
        m = re.match(r"weap_%s_(\S+)(?: \((ext|int)\d\))?$" % code, name)
        vals = alias_values(m.group(1), m.group(2) or "", overrides or {})
        if has_last and m.group(1) in ("fire_plr", "fire_plr_mech"):
            vals["skip_on_last_round"] = True
        for k, v in vals.items():
            a.set_editor_property(k, v)
        out.append(a)
        log("  %-40s %s" % (name, " ".join("%s=%s" % (k, v) for k, v in vals.items() if k not in ("role", "trigger"))))
    bank.set_editor_property("aliases", out)
    bank.set_editor_property("volume", volume)
    bank.set_editor_property("bus_eq", [eq_band(*b) for b in (MP5_EQ if eq is None else eq)])
    EAL.save_loaded_asset(bank)
    log("%s recalibrado: %d alias" % (path, len(out)))
    return bank

def log(s):
    LOG.append(str(s))
    unreal.log("[IWBANK] " + str(s))


def write_log(name):
    open(os.path.join(SAVED, "Logs", name), "w", encoding="utf-8").write("\n".join(LOG))


def writable(asset_path):
    # Los .uasset versionados quedan de solo lectura tras cada commit (LFS lockable).
    f = os.path.join(PROJ, "Content", asset_path[len("/Game/"):] + ".uasset")
    if os.path.exists(f):
        os.chmod(f, stat.S_IWRITE | stat.S_IREAD)


def fresh(asset_path):
    # Reimportar encima de un asset existente crashea el commandlet ("partially loaded"): se borra antes.
    if EAL.does_asset_exist(asset_path):
        writable(asset_path)
        EAL.delete_asset(asset_path)


def get_bus():
    bus_path = MIX + "/SMX_IWWeaponFire"
    if EAL.does_asset_exist(bus_path):
        return unreal.load_asset(bus_path)
    bus = AT.create_asset("SMX_IWWeaponFire", MIX, unreal.SoundSubmix, unreal.SoundSubmixFactory())
    EAL.save_loaded_asset(bus)
    log("creado " + bus_path)
    return bus


def import_sounds(pairs, dest, routed=True, reuse=False):
    """pairs: [(archivo de origen, nombre limpio)] -> lista de SoundWave en dest/nombre (en el orden de pairs).
    reuse: si el asset ya existe se usa tal cual (carpetas compartidas entre bancos)."""
    os.makedirs(STAGE, exist_ok=True)
    bus = get_bus() if routed else None
    tasks, names = [], []
    for src, name in pairs:
        names.append(name)
        if (reuse or dest + "/" + name in _DONE) and EAL.does_asset_exist(dest + "/" + name):
            continue
        _DONE.add(dest + "/" + name)
        if not os.path.exists(src):
            log("FALTA " + src)
            continue
        fresh(dest + "/" + name)
        staged = os.path.join(STAGE, name + ".wav")
        shutil.copyfile(src, staged)
        t = unreal.AssetImportTask()
        t.filename = staged
        t.destination_path = dest
        t.destination_name = name
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)
    if tasks:
        AT.import_asset_tasks(tasks)
    imported = set(p for t in tasks for p in t.imported_object_paths)
    out = []
    for name in names:
        p = dest + "/" + name
        if not EAL.does_asset_exist(p):
            continue
        s = unreal.load_asset(p)
        if not isinstance(s, unreal.SoundWave):
            continue
        if any(ip.startswith(p + ".") or ip == p for ip in imported):
            # Capas cercanas del arma: sin compresión y cargadas con el nivel (comprimidas arrancaban tarde, ver
            # fire_sounds_pcm_1130.py) y al bus propio del sistema IW.
            s.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
            s.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
            if routed:
                s.set_editor_property("sound_submix_object", bus)
                s.set_editor_property("enable_base_submix", True)
            EAL.save_loaded_asset(s)
        out.append(s)
    return out


# ---------------- Tabla de alias ----------------
def find_table(code):
    hits = sorted(glob.glob(os.path.join(TABLES, "weapon_*_%s.all.sabs.csv" % code)))
    if not hits:
        raise RuntimeError("no hay tabla weapon_*_%s.all.sabs.csv en %s" % (code, TABLES))
    return hits[0]


def read_table(path, code):
    """-> {alias: {"secondary": str, "files": [(dir relativo, stem)]}} solo de los alias del jugador de esta arma."""
    out = {}
    with open(path, encoding="utf-8", errors="replace") as fh:
        for row in csv.reader(fh):
            if len(row) < 3 or not row[0].startswith("weap_%s_" % code):
                continue
            name = row[0]
            if "_npc" in name or "_sup" in name or not name.endswith(("_plr", "_mech", "_lfe", "_atmo")) \
                    or not any(k in name for k in ("_fire", "_dryfire", "_disconnector")):
                continue
            rel = row[2].replace("\\", "/")
            d = out.setdefault(name, {"secondary": row[1], "files": []})
            item = (os.path.dirname(rel), os.path.basename(rel))
            if item not in d["files"]:
                d["files"].append(item)
    return out


_INDEX = {}


def wav_index():
    # base (nombre hasta el primer punto) -> [ruta completa], en orden de ROOTS.
    if _INDEX:
        return _INDEX
    for root in ROOTS:
        for dp, _, fns in os.walk(root):
            for fn in fns:
                if fn.lower().endswith(".wav"):
                    _INDEX.setdefault(fn.split(".")[0].lower(), []).append(os.path.join(dp, fn))
    return _INDEX


def resolve(stem, substitutes):
    """stem de la tabla (weap_x_01.HN.85.44100.all) -> (ruta del wav, base usada) o (None, base)."""
    base = stem.split(".")[0]
    cands = wav_index().get(base.lower(), [])
    for c in cands:
        if os.path.basename(c).lower() == (stem + ".wav").lower():
            return c, base
    if cands:
        return cands[0], base
    for old, new in substitutes.items():
        if base.startswith(old):
            nb = new + base[len(old):]
            c = wav_index().get(nb.lower(), [])
            if c:
                log("reemplazo %s -> %s" % (base, nb))
                return c[0], nb
    return None, base


def folder_for(rel_dir, code):
    # weapons/iw8_mpapa5 -> mpapa5 ; weapons/atmo/exterior/smg -> atmo_smg
    parts = rel_dir.split("/")
    if "atmo" in parts:
        return "atmo_" + parts[-1]
    f = parts[-1]
    return f[4:] if f.startswith("iw8_") else f


# ---------------- Banco ----------------
def make_alias(name, vars_, vars_ads, space, vals):
    a = unreal.IWSoundAlias()
    a.set_editor_property("name", name)
    a.set_editor_property("variations", list(vars_))
    a.set_editor_property("variations_ads", list(vars_ads))
    a.set_editor_property("space", space)
    for k, v in vals.items():
        a.set_editor_property(k, v)
    return a


def eq_band(f, db, octv):
    b = unreal.IWBusEQBand()
    b.set_editor_property("frequency_hz", f)
    b.set_editor_property("gain_db", db)
    b.set_editor_property("bandwidth_octaves", octv)
    return b


def build_bank(code, bank_name, weapon_class, da_path=None, table=None, substitutes=None, overrides=None, eq=None,
               volume=1.0, low_ammo_rounds=0, burst_ramp_shots=3, burst_gap_sec=0.12):
    substitutes = substitutes or {}
    overrides = overrides or {}
    table = table or find_table(code)
    get_bus()
    fresh(IW + "/" + bank_name)  # el banco se borra antes que los sonidos (los referencia)
    aliases = read_table(table, code)
    log("%s: %d alias del jugador en %s" % (code, len(aliases), os.path.basename(table)))

    has_last = any(n.endswith(("_fire_last_plr", "_fire_last_fire_plr", "_fire_last_plr_mech")) for n in aliases)
    want_atmo = CLASS_ATMO.get(weapon_class)
    built = []
    used = set()
    for row in TEMPLATE:
        suffix = row[0]
        name = "weap_%s_%s" % (code, suffix)
        if name not in aliases:
            continue
        used.add(name)
        # Grupos por espacio (atmo: ext1/int1) -> un alias por grupo; el resto un solo grupo.
        groups = {}
        for rel_dir, stem in aliases[name]["files"]:
            src, base = resolve(stem, substitutes)
            if src is None:
                log("FALTA %s (%s/%s)" % (base, rel_dir, stem))
                continue
            m = re.search(r"_(ext\d|int\d)_", base)
            key = m.group(1) if (m and suffix == "fire_plr_atmo") else ""
            if suffix == "fire_plr_atmo" and want_atmo and folder_for(rel_dir, code) != "atmo_" + want_atmo:
                log("OJO clase: %s usa aire de %s (el arma es %s)" % (name, rel_dir, want_atmo))
            groups.setdefault(key, {"dir": folder_for(rel_dir, code), "pairs": []})
            if (src, base) not in groups[key]["pairs"]:
                groups[key]["pairs"].append((src, base))
        for key, g in groups.items():
            vals = alias_values(suffix, key, overrides)
            # En armas con cadena de última bala, el estampido y la mecánica normales no suenan en esa bala.
            if has_last and suffix in ("fire_plr", "fire_plr_mech"):
                vals["skip_on_last_round"] = True
            dest = IW + "/" + g["dir"]
            shared = g["dir"] != code
            norm = [p for p in g["pairs"] if "_ads_" not in p[1] and not p[1].endswith("_ads")]
            ads = [p for p in g["pairs"] if p not in norm]
            v = import_sounds(norm, dest, reuse=shared)
            va = import_sounds(ads, dest, reuse=shared)
            space = SP.ANY
            label = name
            if key:
                space = SP.EXTERIOR if key.startswith("ext") else SP.INTERIOR
                label = "%s (%s)" % (name, key)
            built.append(make_alias(label, v, va, space, vals))
            log("  %-40s %-10s %d+%d wav en %s%s" % (label, str(vals["role"]).split(".")[-1].split(":")[0], len(v), len(va),
                                                   g["dir"], "" if vals["enabled"] else " (apagado)"))
    for n in sorted(set(aliases) - used):
        log("  sin plantilla (fuera del banco): %s" % n)

    f = unreal.DataAssetFactory()
    f.set_editor_property("data_asset_class", unreal.IWWeaponSoundBank)
    bank = AT.create_asset(bank_name, IW, unreal.IWWeaponSoundBank, f)
    bank.set_editor_property("weapon_class", weapon_class)
    bank.set_editor_property("source_alias_table", os.path.basename(table) + " (MW19)")
    bank.set_editor_property("volume", volume)
    bank.set_editor_property("low_ammo_rounds", low_ammo_rounds)
    bank.set_editor_property("burst_ramp_shots", burst_ramp_shots)
    bank.set_editor_property("burst_gap_sec", burst_gap_sec)
    bank.set_editor_property("bus_eq", [eq_band(*b) for b in (MP5_EQ if eq is None else eq)])
    bank.set_editor_property("aliases", built)
    EAL.save_loaded_asset(bank)
    log("banco %s: %d alias" % (bank.get_path_name(), len(built)))

    if da_path:
        writable(da_path)
        w = unreal.load_asset(da_path)
        w.set_editor_property("iw_sound_bank", bank)
        EAL.save_loaded_asset(w)
        log("%s: iw_sound_bank=%s" % (da_path, bank.get_name()))
    return bank
