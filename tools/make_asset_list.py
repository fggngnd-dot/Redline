#!/usr/bin/env python3
"""Writes assets/assets.txt (what CMake downloads) and assets/CREDITS.md.

Run by hand when the asset choice changes (needs network access to the
mirrors' MANIFEST.tsv files). Everything listed is CC0 (public domain):
free to use, change and sell, no credit required, though we credit anyway.

Sources
  * Poly Haven textures and models (polyhaven.com), via the zuujis-cc0
    GitHub mirrors, which keep single files with SHA-256 sums. Pinned to a
    commit, so the files can never change under us.
  * MakeHuman's base mesh, skeleton and weights (makehumancommunity/makehuman,
    assets released as CC0 in 2020). Pinned to a commit.
"""
import csv, hashlib, io, os, sys, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

PINS = {
    "polyhaven-textures-asphalt-and-bitumen": "a6078abb83dd42a754203a3df95007e2735b0159",
    "polyhaven-textures-brick-and-block": "071f628caa54b5012c4295617c25529fa49db21e",
    "polyhaven-textures-brick-and-block-2": "013b5fb83ffbd348e47fc11a0f5b272fee5a1bf8",
    "polyhaven-textures-brick-and-block-3": "c38d10b5c39db4c05d5e9356cc899b528ff2219c",
    "polyhaven-textures-brick-and-block-4": "8a842e1b081c61c9be1e8eab6fb79657f984efff",
    "polyhaven-textures-concrete": "aec5170acc4bcfe672a09f5103e2bb5f016db73d",
    "polyhaven-textures-concrete-3": "77cbdc6791c5789db615f15e0de32d5630d2612e",
    "polyhaven-textures-metal": "71e052980d6e7ef1adf83dadd58d993af5f93192",
    "polyhaven-textures-stone": "23c97006b0473a12d97188c5d9b05d098819091c",
    "polyhaven-textures-stone-2": "58b6d0dc907e4e5f137801a59c2a12709a56b99d",
    "polyhaven-textures-wood": "f05c7edfe1f7c7a88ede052ad82093f87498b760",
    "polyhaven-textures-wood-3": "208f39d27b7abf79417849e0a599b229f82e6198",
    "polyhaven-textures-textiles-and-leather": "2dd8f809852102bc16d85956adedb52b5bf7c4b7",
    "polyhaven-textures-ground-and-terrain": "66e5a39d73bd7d1885ed74c5f93bc62cc9e568c0",
    "polyhaven-textures-ground-and-terrain-2": "55bd14aa239c929c780783d4d0209498db53572c",
    "polyhaven-textures-ground-and-terrain-3": "146ba9af3cfc0a3be8846abffc77104e1081dea6",
    "polyhaven-textures-plastic-and-rubber": "aebff7d7f4c7fd6b754b71e83f279bf8a0d64576",
    "polyhaven-models-industrial-and-infrastructure": "776f9d5712af8b4dd8244cf9b6006f5d42157de8",
    "polyhaven-models-lighting": "716e50ce0bccf3f965b20b50873c5704b70fde30",
    "polyhaven-models-architecture": "06c6a289e147bc3990d1ef1138adf62ffcffb968",
    "polyhaven-models-containers-and-storage": "d89e0a55fbf5f46f4991ac72221ac9cef963e1aa",
    "polyhaven-models-furniture": "fd6b632966e74fc85721a912077fdd70d070fc04",
    # Properties and businesses: floors, counters, fabrics, house plants, garage tools.
    "polyhaven-textures-wood-2": "a6394e320168c8dc6dd5b69386483dc3645e7da5",
    "polyhaven-textures-wood-3": "208f39d27b7abf79417849e0a599b229f82e6198",
    "polyhaven-textures-textiles-and-leather-2": "027e0b7af6b56f78c4516e8b707412aecb42b146",
    "polyhaven-models-nature": "5ee24cbc9ecffd4b83c6ef56191fc839acadd397",
    "polyhaven-models-tools-and-equipment": "9a50b7d385bd29d967c3c2e8c20a4040e8f10ed0",
}
MAKEHUMAN_PIN = "a8bc2d54ff0ac92e78ff71431b1023eda42bf482"

# (name, resolution): 2k for the big surfaces you walk right up to.
TEXTURES = [
    ("asphalt_02", "2k"), ("concrete_pavement", "2k"), ("brushed_concrete", "2k"),
    ("red_brick_03", "2k"), ("brick_wall_10", "2k"), ("factory_brick", "2k"), ("yellow_brick", "2k"),
    ("large_sandstone_blocks", "2k"), ("white_plaster_02", "2k"), ("concrete_wall_004", "2k"),
    ("tarred_gravel", "1k"), ("leafy_grass", "1k"), ("floor_tiles_06", "1k"), ("linoleum_brown", "1k"),
    ("ceiling_interior", "1k"), ("dark_wood", "1k"), ("marble_tiles", "1k"), ("painted_metal_shutter", "1k"),
    ("metal_plate", "1k"), ("denim_fabric", "1k"), ("cotton_jersey", "1k"), ("brown_leather", "1k"),
    # Milestone 7: the island's natural ground.
    ("coast_sand_01", "1k"), ("aerial_rocks_02", "1k"),
    # Properties and businesses: real floors, counters, walls and fabrics indoors.
    ("herringbone_parquet", "1k"), ("wood_floor", "1k"), ("kitchen_wood", "1k"), ("granite_tile", "1k"),
    ("marble_01", "1k"), ("large_grey_tiles", "1k"), ("beige_wall_001", "1k"), ("dark_paneled_wood", "1k"),
    ("concrete_floor_painted", "1k"), ("poly_wool_herringbone", "1k"),
    # Visual pass: tree bark.
    ("bark_brown_02", "1k"), ("pine_bark", "1k"),
    # Shy Town in 1871 (the time car): clapboard walls, plank sidewalks, dirt streets.
    ("weathered_plank_siding", "1k"), ("weathered_planks", "1k"), ("brown_mud_dry", "1k"), ("brown_mud_03", "1k"), ("sandstone_blocks_05", "1k"),
    ("cobblestone_pavement", "1k"),  # granite setts round the streetcar rails (PeriodStreets.cpp)
    # The one-off cars' cabins (Surfaces.cpp carTrim): leather grain, worn leather, suede, carpet, vinyl.
    ("leather_white", "1k"), ("fabric_leather_02", "1k"), ("scuba_suede", "1k"), ("dirty_carpet", "1k"), ("leather_red_03", "1k"),
]
# The one font every sign is lettered in (game/src/SignFont.h). Google Fonts only
# has Oswald as a variable font, which the game would draw at its thin default
# weight, so the SemiBold comes from the type's own repository, pinned.
OSWALD_PIN = "89795261ac9eeb9aa8cd99f43982c4e4b0e53261"
OSWALD_FILES = [("fonts/ttf/Oswald-SemiBold.ttf", "Oswald-SemiBold.ttf"), ("OFL.txt", "OFL.txt")]
# Fonts for packets, banknotes and menus (SIL Open Font License: free to use and bundle with a
# game; the licence file travels with each font). From google/fonts, pinned.
GOOGLE_FONTS_PIN = "ff5f6bca9517e1875f133deba6cc680c1212a936"
FONTS = [
    ("anton", "Anton-Regular.ttf", "Anton", "Vernon Adams"),
    ("archivoblack", "ArchivoBlack-Regular.ttf", "Archivo Black", "Omnibus-Type"),
    ("lobster", "Lobster-Regular.ttf", "Lobster", "Pablo Impallari"),
    ("abrilfatface", "AbrilFatface-Regular.ttf", "Abril Fatface", "TypeTogether"),
    ("bebasneue", "BebasNeue-Regular.ttf", "Bebas Neue", "Dharma Type"),
    # Menus and subtitles: a clean text face, and a highly legible one for the accessibility option.
    ("barlow", "Barlow-SemiBold.ttf", "Barlow", "Jeremy Tribby"),
    ("atkinsonhyperlegible", "AtkinsonHyperlegible-Regular.ttf", "Atkinson Hyperlegible", "Braille Institute"),
    # The newspaper (timetravel/Newspaper.cpp): its nameplate, the type of 1900 to 1969, and the type since.
    ("unifrakturcook", "UnifrakturCook-Bold.ttf", "UnifrakturCook", "j. 'mach' wust"),
    ("oldstandardtt", "OldStandard-Regular.ttf", "Old Standard TT", "Alexey Kryukov"),
    ("oldstandardtt", "OldStandard-Bold.ttf", "Old Standard TT Bold", "Alexey Kryukov"),
    ("oldstandardtt", "OldStandard-Italic.ttf", "Old Standard TT Italic", "Alexey Kryukov"),
    ("ptserif", "PT_Serif-Web-Regular.ttf", "PT Serif", "ParaType"),
    ("ptserif", "PT_Serif-Web-Bold.ttf", "PT Serif Bold", "ParaType"),
    ("ptserif", "PT_Serif-Web-Italic.ttf", "PT Serif Italic", "ParaType"),
]
# Display faces under the Apache License 2.0 (google/fonts "apache/" folder): the
# death screen's brush lettering. The licence file travels with the font.
APACHE_FONTS = [
    ("permanentmarker", "PermanentMarker-Regular.ttf", "Permanent Marker", "Font Diner"),
]
MODELS = [
    "fire_hydrant", "street_lamp_01", "street_lamp_02", "metal_trash_can", "utility_box_01",
    "concrete_road_barrier", "modular_fire_escape", "exterior_aircon_unit", "water_manhole_cover",
    "modular_street_seating", "power_box_01",
    # Properties and businesses: furniture you can buy and place, shop and bank fittings.
    "Sofa_01", "sofa_02", "sofa_03", "ArmChair_01", "modern_arm_chair_01", "mid_century_lounge_chair", "Ottoman_01",
    "CoffeeTable_01", "modern_coffee_table_01", "industrial_coffee_table", "dining_table", "dining_chair_02",
    "round_wooden_table_01", "WoodenChair_01", "GothicBed_01", "ClassicNightstand_01", "drawer_cabinet",
    "modern_wooden_cabinet", "vintage_cabinet_01", "wooden_bookshelf_worn", "side_table_01", "Shelf_01",
    "bar_chair_round_01", "metal_stool_01", "steel_frame_shelves_01", "tool_cart", "metal_tool_chest",
    "metal_office_desk", "desk_lamp_arm_01", "modern_ceiling_lamp_01", "Chandelier_01", "hanging_industrial_lamp",
    "mounted_fluorescent_lights", "calathea_orbifolia_01", "anthurium_botany_01", "fern_02", "cardboard_box_01",
    "wooden_display_shelves_01", "plastic_crate_01", "metal_toolbox",
]
MAKEHUMAN_FILES = [
    ("makehuman/data/3dobjs/base.obj", "human/base.obj"),
    ("makehuman/data/rigs/default.mhskel", "human/default.mhskel"),
    ("makehuman/data/rigs/default_weights.mhw", "human/default_weights.mhw"),
    ("makehuman/data/targets/macrodetails/caucasian-male-young.target", "human/caucasian-male-young.target"),
    ("makehuman/data/targets/macrodetails/african-male-young.target", "human/african-male-young.target"),
    ("makehuman/data/targets/macrodetails/height/male-young-averagemuscle-averageweight-maxheight.target",
     "human/male-maxheight.target"),
    # Milestone 8: pedestrians of every sort.
    ("makehuman/data/targets/macrodetails/caucasian-female-young.target", "human/caucasian-female-young.target"),
    ("makehuman/data/targets/macrodetails/african-female-young.target", "human/african-female-young.target"),
    ("makehuman/data/targets/macrodetails/asian-female-young.target", "human/asian-female-young.target"),
    ("makehuman/data/targets/macrodetails/asian-male-young.target", "human/asian-male-young.target"),
    ("makehuman/data/targets/macrodetails/caucasian-male-old.target", "human/caucasian-male-old.target"),
    ("makehuman/data/targets/macrodetails/caucasian-female-old.target", "human/caucasian-female-old.target"),
    ("LICENSE.md", "human/MAKEHUMAN-LICENSE.md"),
]


def fetch(url):
    with urllib.request.urlopen(url) as r:
        return r.read()


manifests = {}


def manifest(repo):
    if repo not in manifests:
        text = fetch(f"https://raw.githubusercontent.com/zuujis-cc0/{repo}/{PINS[repo]}/MANIFEST.tsv").decode()
        rows = {}
        for row in csv.reader(io.StringIO(text), delimiter="\t"):
            if len(row) >= 3 and row[0] != "path":
                rows[row[0]] = (int(row[1]), row[2], row[4] if len(row) > 4 else "")
        manifests[repo] = rows
    return manifests[repo]


def find(prefix, kinds):
    for repo in PINS:
        if kinds not in repo:
            continue
        m = manifest(repo)
        files = [p for p in m if p.startswith(prefix + "/")]
        if files:
            return repo, m, files
    sys.exit(f"not found: {prefix}")


lines, credits = [], []
total = 0
for name, res in TEXTURES:
    repo, m, files = find(name, "textures")
    for kind in ("diff", "nor_gl", "arm"):
        p = f"{name}/{res}/{name}_{kind}_{res}.jpg"
        if p not in m and kind == "diff":  # a few sets call it "albedo"
            p = f"{name}/{res}/{name}_albedo_{res}.jpg"
        if p not in m and kind == "diff":  # and a few have no colour photo at all (leather_red_03): grain only
            continue
        size, sha, _ = m[p]
        url = f"https://raw.githubusercontent.com/zuujis-cc0/{repo}/{PINS[repo]}/{p}"
        lines.append(f"textures/{name}/{name}_{kind}.jpg {sha} {size} {url}")
        total += size
    credits.append(f"| Texture | {name} | [Poly Haven](https://polyhaven.com/a/{name}) | CC0 |")
for name in MODELS:
    repo, m, files = find(name, "models")
    for p in sorted(files):
        if "/1k/" not in p or "_nor_dx_" in p:
            continue
        size, sha, _ = m[p]
        rel = p.split("/1k/", 1)[1]
        url = f"https://raw.githubusercontent.com/zuujis-cc0/{repo}/{PINS[repo]}/{p}"
        lines.append(f"models/{name}/{rel} {sha} {size} {url}")
        total += size
    credits.append(f"| Model | {name} | [Poly Haven](https://polyhaven.com/a/{name}) | CC0 |")
for src, dest in MAKEHUMAN_FILES:
    url = f"https://raw.githubusercontent.com/makehumancommunity/makehuman/{MAKEHUMAN_PIN}/{src}"
    data = fetch(url)
    lines.append(f"{dest} {hashlib.sha256(data).hexdigest()} {len(data)} {url}")
    total += len(data)
for src, name in OSWALD_FILES:
    url = f"https://raw.githubusercontent.com/googlefonts/OswaldFont/{OSWALD_PIN}/{src}"
    data = fetch(url)
    lines.append(f"fonts/oswald/{name} {hashlib.sha256(data).hexdigest()} {len(data)} {url}")
    total += len(data)
credits.append("| Font | Oswald by Vernon Adams | "
               "[googlefonts/OswaldFont](https://github.com/googlefonts/OswaldFont) | SIL Open Font License 1.1 |")
for folder, file, family, author in FONTS:
    for name in (file, "OFL.txt"):
        url = f"https://raw.githubusercontent.com/google/fonts/{GOOGLE_FONTS_PIN}/ofl/{folder}/{name}"
        if any(line.startswith(f"fonts/{folder}/{name} ") for line in lines):
            continue  # (a family's licence, once)
        data = fetch(url)
        lines.append(f"fonts/{folder}/{name} {hashlib.sha256(data).hexdigest()} {len(data)} {url}")
        total += len(data)
    credits.append(f"| Font | {family} by {author} | [Google Fonts](https://fonts.google.com) | SIL Open Font License 1.1 |")
for folder, file, family, author in APACHE_FONTS:
    for name in (file, "LICENSE.txt"):
        url = f"https://raw.githubusercontent.com/google/fonts/{GOOGLE_FONTS_PIN}/apache/{folder}/{name}"
        data = fetch(url)
        lines.append(f"fonts/{folder}/{name} {hashlib.sha256(data).hexdigest()} {len(data)} {url}")
        total += len(data)
    credits.append(f"| Font | {family} by {author} | [Google Fonts](https://fonts.google.com) | Apache License 2.0 |")
credits.append("| Character body | MakeHuman base mesh hm08, default skeleton and weights, male and female targets | "
               "[MakeHuman](http://www.makehumancommunity.org) | CC0 (assets released Sept 2020) |")

os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
with open(os.path.join(ROOT, "assets", "assets.txt"), "w", newline="\n") as f:
    f.write("# Downloaded by cmake/Assets.cmake at configure time. Generated by tools/make_asset_list.py.\n")
    f.write("# <path under bin/assets> <sha256> <bytes> <url>\n")
    f.write("\n".join(lines) + "\n")
with open(os.path.join(ROOT, "assets", "CREDITS.md"), "w", newline="\n") as f:
    f.write("# Asset credits\n\n")
    f.write("Every texture, model and body below is **CC0** (public domain): free to use in a commercial game,\n"
            "change and redistribute, with no credit required. We credit the makers anyway, with thanks.\n"
            "The sign fonts are under the **SIL Open Font License**, which also allows use in a commercial game;\n"
            "each font's licence (OFL.txt) is downloaded next to it.\n\n"
            "They are not stored in this repository: CMake downloads them (about %d MB) into\n"
            "`out/build/<preset>/bin/assets` the first time you configure, from copies pinned to exact commits and\n"
            "checked against SHA-256 sums. Poly Haven files come from the\n"
            "[zuujis-cc0](https://github.com/zuujis-cc0) GitHub mirrors of [Poly Haven](https://polyhaven.com)\n"
            "(please consider [supporting Poly Haven](https://www.patreon.com/polyhaven/overview)).\n\n"
            % round(total / 1e6))
    f.write("| Kind | Asset | Source | Licence |\n|---|---|---|---|\n")
    f.write("\n".join(credits) + "\n")
print(len(lines), "files,", round(total / 1e6), "MB")
