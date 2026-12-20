#!/usr/bin/env python3
"""Turns vvslov's GemProject gems (Unity) into Redline's gem catalogue.

Reads, from a GemProject checkout (C:\\Users\\tylrr\\GemProject on vvslov's PC):
  Assets/GemsBlender/<Name>/<Name>.obj   one Blender model per kind of gem
  Assets/GemLooks/GemLooks.cs            each gem's real optics (colour, refractive
                                         index, dispersion, clarity, star, cat's eye,
                                         play of colour, schiller...)
  Assets/GemFacts.cs                     Mohs hardness, where it is mined, a typical
                                         cut stone's size, true facts

Writes (committed, so a fresh clone needs neither Unity nor this script):
  assets/models/valuables/gems.gltf + gems.bin   every distinct cut ("family"), as a
        node named cut_<n>, scaled to fit a 2 m box (-1..1) centred on the origin. Kinds that
        share a cut only differ in proportions, so they share one mesh and the
        catalogue stretches it.
  assets/models/valuables/gems.txt               the catalogue: one [gem <id>] block
        per kind with its cut, size in mm, colour, optics, density, mass, carats,
        street value, hardness, origin and facts.

Plain Python 3 + numpy, no Blender needed:
  python3 tools/gems/convert_gems.py <GemProject folder> [assets/models/valuables]
"""

import base64
import glob
import json
import math
import os
import re
import struct
import sys

import numpy as np

# ---------------------------------------------------------------- reading C#

def cs_strings(text):
    """The C# string literals in text, in order (handles \\" and \\\\)."""
    out = []
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', text):
        out.append(m.group(1).replace('\\"', '"').replace("\\\\", "\\"))
    return out


def matching_brace(text, i):
    """Index just past the brace block that opens at text[i] ('{' or '(')."""
    open_c = text[i]
    close_c = "}" if open_c == "{" else ")"
    depth = 0
    in_str = False
    j = i
    while j < len(text):
        c = text[j]
        if in_str:
            if c == "\\":
                j += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == open_c:
            depth += 1
        elif c == close_c:
            depth -= 1
            if depth == 0:
                return j + 1
        j += 1
    raise ValueError("unbalanced block")


def parse_value(v, args=None):
    v = v.strip()
    args = args or {}
    if v in args:
        return args[v]
    m = re.fullmatch(r"C\(\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*\)", v)
    if m:
        return [float(m.group(k)) for k in (1, 2, 3)]
    m = re.fullmatch(r"new Color\(\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?(?:\s*,\s*[-\d.]+f?)?\s*\)", v)
    if m:
        return [float(m.group(k)) for k in (1, 2, 3)]
    m = re.fullmatch(r"Color\.Lerp\((.*),\s*Color\.white,\s*([-\d.]+)f?\)", v)
    if m:
        a = parse_value(m.group(1), args)
        t = float(m.group(2))
        return [x + (1 - x) * t for x in a]
    if v == "Color.white":
        return [1.0, 1.0, 1.0]
    if v == "Color.clear":
        return None
    if v.startswith('"'):
        return v.strip('"')
    try:
        return float(v.rstrip("f"))
    except ValueError:
        return None


def split_top(body):
    """Splits 'a = 1, b = C(1, 2, 3)' at top-level commas."""
    parts, depth, cur, in_str = [], 0, "", False
    for c in body:
        if in_str:
            cur += c
            if c == '"':
                in_str = False
            continue
        if c == '"':
            in_str = True
        elif c in "({":
            depth += 1
        elif c in ")}":
            depth -= 1
        if c == "," and depth == 0:
            parts.append(cur)
            cur = ""
        else:
            cur += c
    if cur.strip():
        parts.append(cur)
    return parts


def parse_look(block, args=None):
    """{ texture = "X", color = C(..), ... } -> dict."""
    inner = block.strip()[1:-1]
    look = {}
    for part in split_top(inner):
        if "=" not in part:
            continue
        k, v = part.split("=", 1)
        val = parse_value(v, args)
        if val is not None:
            look[k.strip()] = val
    return look


def parse_gem_looks(path):
    text = open(path, encoding="utf-8-sig").read()
    text = re.sub(r"//[^\n]*", "", text)
    # Helper looks: static Look Name(args) => new Look { ... };
    helpers = {}
    for m in re.finditer(r"static Look (\w+)\(([^)]*)\)\s*=>\s*new Look\s*", text):
        start = text.index("{", m.end() - 1)
        end = matching_brace(text, start)
        params = [p.split()[-1] for p in m.group(2).split(",") if p.strip()]
        helpers[m.group(1)] = (params, text[start:end])
    presets = []
    for m in re.finditer(r'\bP\("([^"]+)",\s*', text):
        rest = text[m.end():]
        if rest.startswith("new Look"):
            start = m.end() + rest.index("{")
            end = matching_brace(text, start)
            presets.append((m.group(1), parse_look(text[start:end])))
        else:
            hm = re.match(r"(\w+)\(", rest)
            if not hm or hm.group(1) not in helpers:
                continue
            open_at = m.end() + hm.end() - 1
            close = matching_brace(text, open_at)
            argv = split_top(text[open_at + 1:close - 1])
            params, block = helpers[hm.group(1)]
            args = {p: parse_value(a) for p, a in zip(params, argv)}
            presets.append((m.group(1), parse_look(block, args)))
    return presets


def parse_gem_facts(path):
    text = open(path, encoding="utf-8-sig").read()
    facts = []
    for m in re.finditer(r'\bF\(\s*"', text):
        start = m.end() - 2
        end = matching_brace(text, text.index("(", m.start()))
        call = text[start:end]
        strs = cs_strings(call)
        size = re.search(r'",\s*([\d.]+)f\s*,', call)
        if len(strs) < 3:
            continue
        facts.append({"key": strs[0], "mohs": strs[1], "origin": strs[2],
                      "sizeMm": float(size.group(1)) if size else 12.0, "facts": strs[3:]})
    return facts


# ---------------------------------------------------------------- the world's own names

# Real countries get Kaskaw's parody names (redline-geography); the rest stay as they are.
COUNTRIES = [
    ("United States", "the United Stakes"), ("USA", "the United Stakes"), ("U.S.", "United Stakes"),
    ("Canada", "Canadeh"), ("Mexico", "Mexicool"), ("United Kingdom", "the United Kingdumb"),
    ("England", "the United Kingdumb"), ("Britain", "the United Kingdumb"), ("France", "Prance"),
    ("Germany", "Germoney"), ("Italy", "Itchaly"), ("Russia", "Rushia"), ("Brazil", "Brazzle"),
    ("Switzerland", "Switzerbland"), ("Sweden", "Sweaten"), ("Netherlands", "Neverlands"),
    ("Australia", "Down Underwhelm"), ("California", "Califrenzia"),
    ("Nevada", "Neverada"),
    ("Texas", "Taxes"), ("Florida", "Floriduh"), ("Michigan", "Mittengan"), ("Wisconsin", "Whiskeyconsin"),
]

# Facts that name real people, shops, auction houses or museums don't fit a parody world.
REAL_WORLD = re.compile(
    r"\b(Diana|Elizabeth|Taylor|Napoleon|Queen|King|Prince|Princess of|Tsar|Czar|Sultan|Emperor|Empress|"
    r"Maharaja|Shah|Pope|Tiffany|Cartier|Harry Winston|De Beers|Sotheby|Christie|Smithsonian|Museum|"
    r"Louvre|Crown Jewels|Hollywood|film|movie|Uncut Gems|Titanic|Marie|Richard|Burton|Kennedy|"
    r"Lincoln|Roosevelt|Washington|Hitler|Churchill|Victoria|Edward|Henry|Louis|Catherine|Cleopatra|"
    r"Mughal|Kohinoor|Koh-i-Noor|Hope Diamond|Cullinan)\b|\$|\bsold\b|\bauction|\brecord\b", re.I)


def worldify(s):
    for real, ours in COUNTRIES:
        s = re.sub(r"\b" + re.escape(real) + r"\b", ours, s)
    return s


# ---------------------------------------------------------------- the stones' physics and price

# Specific gravity (g/cm3) by mineral, most specific first. Real values (GIA tables).
DENSITY = [
    ("moissanite", 3.22), ("diamond", 3.52), ("ruby", 4.00), ("sapphire", 4.00), ("corundum", 4.00),
    ("padparadscha", 4.00), ("emerald", 2.72), ("aquamarine", 2.70), ("morganite", 2.80),
    ("heliodor", 2.72), ("beryl", 2.72), ("goshenite", 2.72), ("bixbite", 2.72), ("maxixe", 2.72),
    ("chrysoberyl", 3.73), ("alexandrite", 3.73), ("cat's eye", 3.73), ("spinel", 3.60), ("taaffeite", 3.61),
    ("musgravite", 3.68), ("topaz", 3.53), ("tourmaline", 3.06), ("rubellite", 3.06), ("paraiba", 3.06),
    ("indicolite", 3.06), ("verdelite", 3.06), ("schorl", 3.10), ("dravite", 3.06), ("uvite", 3.06),
    ("liddicoatite", 3.06), ("achroite", 3.06), ("elbaite", 3.06), ("tsavorite", 3.61), ("demantoid", 3.84),
    ("andradite", 3.84), ("uvarovite", 3.77), ("grossular", 3.61), ("hessonite", 3.61), ("pyrope", 3.78),
    ("almandine", 4.05), ("spessartite", 4.15), ("rhodolite", 3.84), ("garnet", 3.90), ("zircon", 4.60),
    ("peridot", 3.34), ("tanzanite", 3.35), ("zoisite", 3.35), ("thulite", 3.10), ("kunzite", 3.18),
    ("hiddenite", 3.18), ("spodumene", 3.18), ("iolite", 2.61), ("cordierite", 2.61), ("sphene", 3.52),
    ("titanite", 3.52), ("benitoite", 3.65), ("jadeite", 3.33), ("nephrite", 2.95), ("jade", 3.30),
    ("opal", 2.10), ("pearl", 2.71), ("coral", 2.65), ("amber", 1.08), ("jet", 1.32), ("ammonite", 2.80),
    ("turquoise", 2.70), ("lapis", 2.80), ("malachite", 3.80), ("azurite", 3.77), ("chrysocolla", 2.20),
    ("rhodochrosite", 3.70), ("rhodonite", 3.60), ("labradorite", 2.70), ("spectrolite", 2.70),
    ("moonstone", 2.58), ("sunstone", 2.65), ("amazonite", 2.56), ("feldspar", 2.65), ("orthoclase", 2.56),
    ("obsidian", 2.40), ("moldavite", 2.36), ("tektite", 2.40), ("hematite", 5.20), ("pyrite", 5.00),
    ("marcasite", 4.90), ("meteorite", 7.80), ("pallasite", 4.80), ("cassiterite", 6.95), ("scheelite", 6.10),
    ("cerussite", 6.55), ("anglesite", 6.38), ("wulfenite", 6.80), ("sphalerite", 4.05), ("fluorite", 3.18),
    ("calcite", 2.71), ("aragonite", 2.94), ("apatite", 3.20), ("kyanite", 3.68), ("andalusite", 3.15),
    ("sillimanite", 3.25), ("staurolite", 3.75), ("epidote", 3.45), ("vesuvianite", 3.40), ("idocrase", 3.40),
    ("diopside", 3.29), ("enstatite", 3.25), ("hypersthene", 3.40), ("sodalite", 2.29), ("hauyne", 2.45),
    ("charoite", 2.58), ("sugilite", 2.75), ("variscite", 2.55), ("serpentine", 2.60), ("soapstone", 2.75),
    ("howlite", 2.55), ("chalcedony", 2.60), ("agate", 2.60), ("onyx", 2.60), ("sardonyx", 2.60),
    ("carnelian", 2.60), ("jasper", 2.65), ("chrysoprase", 2.60), ("bloodstone", 2.60), ("quartz", 2.65),
    ("amethyst", 2.65), ("citrine", 2.65), ("ametrine", 2.65), ("prasiolite", 2.65), ("aventurine", 2.65),
    ("tiger", 2.65), ("selenite", 2.30), ("gypsum", 2.30), ("celestine", 3.97), ("barite", 4.45),
    ("larimar", 2.80), ("prehnite", 2.88), ("datolite", 2.95), ("danburite", 3.00), ("petalite", 2.40),
]

# Street value per carat (Kaskaw dollars) for a good stone: what a fence pays is a share of it.
# From trade price guides (gemval, GIA), rounded; the rarest collector stones are guesses at the top end.
PRICE = [
    ("herkimer", 15), ("hawk", 4), ("tiger", 4), ("pixel", 20), ("red diamond", 600000), ("blue diamond", 250000), ("pink diamond", 150000), ("eternal pink", 180000),
    ("green diamond", 120000), ("purple diamond", 90000), ("violet diamond", 90000),
    ("orange diamond", 50000), ("chameleon diamond", 20000), ("yellow diamond", 12000), ("canary", 12000),
    ("vvs diamond", 18000), ("black diamond", 3000), ("brown diamond", 1500), ("salt and pepper", 900),
    ("gray diamond", 4000), ("rough diamond", 2500), ("diamond", 8000), ("moissanite", 400),
    ("ruby in", 4), ("ruby fuchsite", 4), ("ruby zoisite", 4), ("emerald in", 4), ("sapphire in", 4),
    ("lavender jadeite", 900), ("jadeite cat", 1200), ("padparadscha", 15000), ("star ruby", 4000), ("trapiche", 2500), ("ruby", 12000),
    ("star sapphire", 3000), ("sapphire", 6000), ("emerald", 8000), ("alexandrite", 15000),
    ("paraiba", 20000), ("red beryl", 15000), ("bixbite", 15000), ("musgravite", 30000), ("painite", 40000),
    ("grandidierite", 20000), ("taaffeite", 15000), ("imperial jade", 12000), ("jadeite", 1500),
    ("benitoite", 5000), ("tsavorite", 3000), ("demantoid", 5000), ("black opal", 8000),
    ("cat's eye chrysoberyl", 6000), ("chrysoberyl", 1500), ("tanzanite", 900), ("spinel", 2500),
    ("poudretteite", 15000), ("serendibite", 18000), ("jeremejevite", 8000), ("pezzottaite", 1500),
    ("conch pearl", 3000), ("south sea pearl", 400), ("tahitian pearl", 200), ("pearl", 80),
    ("opal", 400), ("imperial topaz", 1200), ("topaz", 60), ("aquamarine", 500), ("morganite", 300),
    ("tourmaline", 300), ("rubellite", 600), ("garnet", 150), ("zircon", 200), ("peridot", 150),
    ("kunzite", 120), ("iolite", 80), ("sphene", 400), ("moonstone", 60), ("sunstone", 80),
    ("amethyst", 20), ("citrine", 15), ("quartz", 8), ("turquoise", 30), ("lapis", 15), ("coral", 60),
    ("amber", 20), ("jade", 50), ("agate", 4), ("jasper", 3), ("onyx", 4), ("chalcedony", 6),
]
RARE_DEFAULT = 250  # a collector's stone with no trade price of its own

# Optics codes the engine's Material::Gem reads (uv.x); see Mesh.h.
CLEAR, INCLUDED, OPAQUE, OPAL, STAR, CATSEYE, PEARL, BANDED, GLITTER, SCHILLER = range(10)


def lookup(table, name, default):
    for key, value in table:
        if key in name:
            return value
    return default


def optic_for(name, look):
    if look.get("play", 0) > 0 or "opal" in name and look.get("faceted", 1) == 0:
        return OPAL
    if look.get("aster", 0) > 0 or name.startswith("star "):
        return STAR
    if look.get("chatoy", 0) > 0 or "cat's eye" in name or "catseye" in name.replace(" ", "") or "tiger" in name:
        return CATSEYE
    if "pearl" in name:
        return PEARL
    if look.get("schiller", 0) > 0.3 and look.get("faceted", 1) == 0 or "labradorite" in name or "spectrolite" in name:
        return SCHILLER
    if any(k in name for k in ("aventurine", "sunstone", "goldstone", "pyrite")):
        return GLITTER
    if any(k in name for k in ("agate", "malachite", "onyx", "sardonyx", "banded", "rhodochrosite", "tiger iron")):
        return BANDED
    clarity = look.get("clarity", 1.0)
    if look.get("solid", -1) > 0.5 or look.get("faceted", 1.0) < 0.5 or clarity <= 0.15:
        return OPAQUE
    if clarity < 0.6:
        return INCLUDED
    return CLEAR


def words(folder):
    """'PrincessCutDiamond' -> 'princess cut diamond', "Tiger'sEye" -> "tiger's eye"."""
    s = re.sub(r"(?<=[a-z'])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", " ", folder)
    return s.lower().replace("vvs diamond", "vvs diamond").strip()


def display(name):
    small = {"and", "of", "in", "the"}
    out = []
    for i, w in enumerate(name.split()):
        if w == "vvs":
            out.append("VVS")
        elif i and w in small:
            out.append(w)
        else:
            out.append(w[:1].upper() + w[1:])
    return " ".join(out)


# ---------------------------------------------------------------- meshes

def load_obj(path):
    vs, ns, faces = [], [], []
    for line in open(path, encoding="utf-8", errors="replace"):
        if line.startswith("v "):
            vs.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vn "):
            ns.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("f "):
            corner = []
            for t in line.split()[1:]:
                p = t.split("/")
                corner.append((int(p[0]) - 1, int(p[2]) - 1 if len(p) > 2 and p[2] else -1))
            faces.append(corner)
    return np.array(vs, dtype=np.float64), np.array(ns, dtype=np.float64), faces


def build_mesh(vs, ns, faces):
    """Unique (position, normal) vertices and a triangle list (fans)."""
    index, verts, norms, tris = {}, [], [], []
    for face in faces:
        ids = []
        for vi, ni in face:
            key = (vi, ni)
            if key not in index:
                index[key] = len(verts)
                verts.append(vs[vi])
                norms.append(ns[ni] if ni >= 0 else [0.0, 1.0, 0.0])
            ids.append(index[key])
        for k in range(1, len(ids) - 1):
            tris.append((ids[0], ids[k], ids[k + 1]))
    return np.array(verts), np.array(norms), np.array(tris, dtype=np.uint32)


def volume(verts, tris):
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    return abs(np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6.0)


def main():
    src = sys.argv[1]
    out_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", "..", "assets", "models", "valuables")
    os.makedirs(out_dir, exist_ok=True)
    looks = parse_gem_looks(os.path.join(src, "Assets", "GemLooks", "GemLooks.cs"))
    facts = parse_gem_facts(os.path.join(src, "Assets", "GemFacts.cs"))
    print(f"{len(looks)} looks, {len(facts)} fact entries")

    families = []  # (normalised verts, normals, tris, unit volume)
    gems = []
    for path in sorted(glob.glob(os.path.join(src, "Assets", "GemsBlender", "*", "*.obj"))):
        folder = os.path.basename(os.path.dirname(path))
        name = words(folder)
        vs, ns, faces = load_obj(path)
        verts, norms, tris = build_mesh(vs, ns, faces)
        lo, hi = verts.min(0), verts.max(0)
        size = np.maximum(hi - lo, 1e-6)
        unit = (verts - (lo + hi) * 0.5) / size  # fits the unit box
        # Normals of a stretched mesh: scale by the inverse stretch.
        un = norms * size
        un /= np.maximum(np.linalg.norm(un, axis=1, keepdims=True), 1e-9)
        fam = -1
        for k, (fv, fn, ft, _) in enumerate(families):
            if len(fv) == len(unit) and len(ft) == len(tris) and np.array_equal(ft, tris) and np.abs(fv - unit).max() < 2e-3:
                fam = k
                break
        if fam < 0:
            fam = len(families)
            families.append((unit, un, tris, volume(unit, tris)))
        compact = name.replace(" ", "")
        # GemProject spells a name three ways: "tiger's eye", "tiger s eye", "tigerseye".
        forms = [name, name.replace("'", " "), compact, compact.replace("'", "")]

        def find(entries, key):
            for form in forms:
                for e in entries:
                    k = key(e)
                    if (k in form) if " " in form or " " in k else (k.replace(" ", "") in form):
                        return e
            return None
        look = (find(looks, lambda e: e[0]) or (None, {}))[1]
        info = find(facts, lambda e: e["key"])
        size_mm = info["sizeMm"] if info else 12.0
        dims = size / size.max() * size_mm  # mm, as modelled (x, y up, z)
        optic = optic_for(name, look)
        clear = optic in (CLEAR, INCLUDED)
        body = look.get("color") if clear or "stone" not in look else look["stone"]
        if body is None:
            body = [0.8, 0.8, 0.8]
        if optic == PEARL:
            body = look.get("color", body)
        density = lookup(DENSITY, name, 2.9)
        vol_cm3 = families[fam][3] * dims[0] * dims[1] * dims[2] / 1000.0
        grams = vol_cm3 * density
        carats = grams * 5.0
        per_ct = lookup(PRICE, name, RARE_DEFAULT if optic in (CLEAR, INCLUDED) else 6)
        # Bigger stones are worth more per carat (rarer); polished opaque stones sell by the piece.
        value = per_ct * carats * (1.0 + 0.35 * max(0.0, math.log2(max(carats, 1.0))))
        if optic in (OPAQUE, BANDED) and per_ct < 100:
            value = max(value, per_ct * 6)
        origin = worldify(info["origin"]) if info else "unknown"
        keep = [worldify(f) for f in (info["facts"] if info else []) if not REAL_WORLD.search(f)]
        gems.append({
            "id": compact.replace("'", ""), "name": display(name), "cut": fam,
            "size": [round(float(d), 2) for d in dims], "color": [round(float(c), 3) for c in body[:3]],
            "optic": optic, "ior": round(float(look.get("ior", 1.55)), 3),
            "dispersion": round(float(look.get("dispersion", 0.013)), 3), "density": density,
            "grams": round(grams, 3), "carats": round(carats, 2), "value": int(round(value, -1 if value > 100 else 0)),
            "mohs": info["mohs"] if info else "?", "origin": origin, "facts": keep[:4],
        })

    # ---- glTF: one node per cut, positions + normals, uint32 indices.
    blob = bytearray()
    accessors, views, meshes, nodes = [], [], [], []

    def add_view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    for k, (fv, fn, ft, _) in enumerate(families):
        # Quantised (KHR_mesh_quantization): positions as normalised int16 over the
        # 2 m box (-1..1), normals as normalised int8, each padded to 4 bytes.
        p = np.round(np.clip(fv * 2.0, -1, 1) * 32767).astype(np.int16)
        p4 = np.zeros((len(p), 4), np.int16)
        p4[:, :3] = p
        n = np.round(np.clip(fn, -1, 1) * 127).astype(np.int8)
        n4 = np.zeros((len(n), 4), np.int8)
        n4[:, :3] = n
        pv = add_view(p4.tobytes(), 34962)
        views[pv]["byteStride"] = 8
        accessors.append({"bufferView": pv, "componentType": 5122, "normalized": True, "count": len(p), "type": "VEC3",
                          "min": (p.min(0) / 32767).tolist(), "max": (p.max(0) / 32767).tolist()})
        nv = add_view(n4.tobytes(), 34962)
        views[nv]["byteStride"] = 4
        accessors.append({"bufferView": nv, "componentType": 5120, "normalized": True, "count": len(n), "type": "VEC3"})
        small = len(p) < 65536
        idx = ft.astype(np.uint16 if small else np.uint32).reshape(-1)
        iv = add_view(idx.tobytes(), 34963)
        accessors.append({"bufferView": iv, "componentType": 5123 if small else 5125, "count": len(idx), "type": "SCALAR"})
        meshes.append({"name": f"cut_{k}", "primitives": [{"attributes": {"POSITION": len(accessors) - 3, "NORMAL": len(accessors) - 2},
                                                          "indices": len(accessors) - 1, "material": 0}]})
        nodes.append({"name": f"cut_{k}", "mesh": k})
    gltf = {
        "asset": {"version": "2.0", "generator": "Redline tools/gems/convert_gems.py (from vvslov's GemProject)"},
        "extensionsUsed": ["KHR_mesh_quantization"], "extensionsRequired": ["KHR_mesh_quantization"],
        "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes, "meshes": meshes,
        "materials": [{"name": "gem", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0, "roughnessFactor": 0.02}}],
        "accessors": accessors, "bufferViews": views, "buffers": [{"uri": "gems.bin", "byteLength": len(blob)}],
    }
    open(os.path.join(out_dir, "gems.bin"), "wb").write(blob)
    json.dump(gltf, open(os.path.join(out_dir, "gems.gltf"), "w"), separators=(",", ":"))

    # ---- the catalogue
    with open(os.path.join(out_dir, "gems.txt"), "w", encoding="utf-8") as f:
        f.write("# Redline gems: every kind of stone, from vvslov's GemProject (tools/gems/convert_gems.py).\n"
                "# cut = node cut_<n> in gems.gltf (fits a 2 m box, -1..1; size stretches it, in mm: across, up, along).\n"
                "# colour = body colour (sRGB 0..1). optic: 0 clear faceted, 1 included faceted, 2 opaque polished,\n"
                "# 3 opal play of colour, 4 star, 5 cat's eye, 6 pearl, 7 banded, 8 glitter, 9 schiller.\n"
                "# ior = refractive index; density g/cm3; grams + carats from the cut's real volume; value = street\n"
                "# price in Kaskaw dollars (a fence pays a share). Edit freely: the game reads it at start.\n\n")
        for g in gems:
            f.write(f"[gem {g['id']}]\nname = {g['name']}\ncut = {g['cut']}\n")
            f.write("size = %s\ncolour = %s\n" % (" ".join(map(str, g["size"])), " ".join(map(str, g["color"]))))
            for k in ("optic", "ior", "dispersion", "density", "grams", "carats", "value", "mohs", "origin"):
                f.write(f"{k} = {g[k]}\n")
            for fact in g["facts"]:
                f.write(f"fact = {fact}\n")
            f.write("\n")
    tv = sum(len(fv) for fv, _, _, _ in families)
    print(f"{len(gems)} gems, {len(families)} cuts, {tv} vertices, {len(blob) / 1e6:.1f} MB")
    unmatched = [g["name"] for g in gems if g["mohs"] == "?"]
    print(f"{len(unmatched)} without facts: {unmatched[:20]}")


if __name__ == "__main__":
    main()
