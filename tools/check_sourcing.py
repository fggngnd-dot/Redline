#!/usr/bin/env python3
"""Checks vvslov's asset sourcing rule (2026-12-20) on the repository.

    python3 tools/check_sourcing.py            # exit 1 on any problem

Every asset must be made here (Blender, code, procedural tools) or come from a
real, properly licensed source (CC0 or commercial-OK), and AI generation is a
last resort that must be named. This check catches the slips a reviewer can
miss:

  1. every sound file in assets/sounds has its row in assets/sounds/CREDITS.md
     (the score has its own README; voice takes need a voice/ row);
  2. every downloaded texture/model in assets/assets.txt has its row in
     assets/CREDITS.md;
  3. every committed image, model or texture under assets/ sits in a folder
     the "Made for Redline" table of assets/CREDITS.md names;
  4. no build file, tool or game source uses a text-to-speech engine or an AI
     generator for assets (names in BANNED), unless docs/ASSET_AUDIT.md lists
     the file under "Last-resort AI uses" (path: what and why).
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
problems = []


def rel(p):
    return os.path.relpath(p, ROOT).replace(os.sep, "/")


def read(p):
    with open(os.path.join(ROOT, p), encoding="utf-8") as f:
        return f.read()


# ---- 1. sounds -------------------------------------------------------------------------
sound_credits = read("assets/sounds/CREDITS.md")
sound_keys = set()
for cell in re.findall(r"^\| ([^|]+?) \|", sound_credits, re.M):
    for k in cell.split(","):
        sound_keys.add(k.strip())
sounds_dir = os.path.join(ROOT, "assets/sounds")


def own_credits(path):
    """The nearest CREDITS.md below assets/sounds that holds this file's folder, if any."""
    d = os.path.dirname(path)
    while os.path.abspath(d) != os.path.abspath(sounds_dir):
        c = os.path.join(d, "CREDITS.md")
        if os.path.exists(c):
            return d, c
        d = os.path.dirname(d)
    return None, None


for root, _, files in os.walk(sounds_dir):
    for f in files:
        if not f.lower().endswith((".flac", ".wav", ".ogg", ".mp3")):
            continue
        full = os.path.join(root, f)
        key = os.path.splitext(os.path.relpath(full, sounds_dir).replace(os.sep, "/"))[0]
        cdir, cfile = own_credits(full)
        if cfile:
            # A folder with its own credits (e.g. the radio stations): the file must be named there.
            with open(cfile, encoding="utf-8") as fh:
                text = fh.read()
            sub = os.path.splitext(os.path.relpath(full, cdir).replace(os.sep, "/"))[0]
            # ... or listed with its licence in a manifest next to it (a station's station.txt:
            # "song | file=stations/<station>/<id>.mp3 | ... | licence=...").
            listed = False
            for mroot, _, mfiles in os.walk(cdir):
                for mf in mfiles:
                    if mf.endswith(".txt"):
                        with open(os.path.join(mroot, mf), encoding="utf-8", errors="replace") as fh:
                            listed = listed or any(("file=" in ln and "licence=" in ln and f in ln) for ln in fh)
            if not listed and sub not in text and os.path.splitext(f)[0] not in text:
                problems.append(f"assets/sounds/{key}: not named in {rel(cfile)}")
            continue
        if key.startswith("score/"):
            continue  # credited in score/README.md (CC0 instrument libraries)
        if key.startswith("voice/"):
            # A real take: its speaker needs a row (voice/v1, voice/dispatch, ...).
            speaker = "/".join(key.split("/")[:2])
            if speaker not in sound_keys:
                problems.append(f"assets/sounds/{key}: recorded voice take with no '{speaker}' row in assets/sounds/CREDITS.md")
            continue
        base = re.sub(r"_\d+$", "", key)
        cands = {key, base, re.sub(r"_(walk|run)$", "", base), re.sub(r"_idle$", "", base)}
        if not cands & sound_keys:
            problems.append(f"assets/sounds/{key}: no row in assets/sounds/CREDITS.md")

# ---- 2. downloaded assets ----------------------------------------------------------------
credits = read("assets/CREDITS.md")
credited = set(re.findall(r"^\| (?:Texture|Model) \| ([^ |]+) \|", credits, re.M))
for line in read("assets/assets.txt").splitlines():
    if not line.strip() or line.startswith("#"):
        continue
    path = line.split()[0]
    kind, _, rest = path.partition("/")
    if kind in ("textures", "models"):
        name = rest.split("/")[0]
        if name not in credited:
            problems.append(f"assets/assets.txt {path}: no Texture/Model row for '{name}' in assets/CREDITS.md")
    elif kind not in ("fonts", "human"):
        problems.append(f"assets/assets.txt {path}: unknown kind '{kind}' (credit it and teach this check)")

# ---- 3. committed art ----------------------------------------------------------------------
made = credits.split("## Made for Redline", 1)
made_dirs = set(re.findall(r"`((?:models|textures|characters|collapses|handling|population|missions|sounds)/[^`*]*)", made[1])) if len(made) == 2 else set()
made_dirs = {d.rstrip("/").rstrip("*").rstrip("/") for d in made_dirs}
ART = (".png", ".jpg", ".jpeg", ".webp", ".tga", ".dds", ".ktx", ".ktx2", ".exr", ".hdr", ".gltf", ".glb", ".obj", ".fbx", ".garment", ".carpack")
for root, _, files in os.walk(os.path.join(ROOT, "assets")):
    for f in files:
        if not f.lower().endswith(ART):
            continue
        p = os.path.relpath(os.path.join(root, f), os.path.join(ROOT, "assets")).replace(os.sep, "/")
        if p.startswith("sounds/"):
            continue
        if not any(p == d or p.startswith(d + "/") or os.path.dirname(p) == d for d in made_dirs):
            problems.append(f"assets/{p}: committed art in a folder the 'Made for Redline' table of assets/CREDITS.md doesn't name")

# ---- 4. generators ----------------------------------------------------------------------------
BANNED = [
    # text-to-speech / voice generation
    r"\bpiper\b", r"piper-voices", r"\bespeak", r"\bkokoro", r"\bchatterbox\b", r"\bcoqui[-_ ]?(ai|tts)\b", r"\bxtts\b",
    r"\btortoise-tts\b", r"\bsuno-ai/bark\b", r"\belevenlabs\b", r"\bdia-1\.6b\b", r"\bf5-tts\b", r"\bstyletts",
    r"\bvibevoice\b", r"\bpyttsx", r"\bgtts\b", r"\bispvoice\b", r"\bsapi\.h\b",
    # image / texture / model generation
    r"stable[ _-]?diffusion", r"\bsdxl\b", r"\bdiffusers\b", r"\bcomfyui\b", r"\bmidjourney\b", r"\bdall-?e\b",
    r"\bflux\.1\b", r"\bmeshy\.ai\b", r"\btripo(sr|3d)\b", r"\bhunyuan3d\b", r"microsoft/trellis",
    # music / sound generation
    r"\bmusicgen\b", r"\baudiocraft\b", r"\baudiogen\b", r"\briffusion\b", r"\bstable[ _-]?audio\b", r"\budio\.com\b",
    r"\bsuno\.com\b",
]
ban = re.compile("|".join(BANNED), re.I)
allowed = set()
audit = os.path.join(ROOT, "docs/ASSET_AUDIT.md")
if os.path.exists(audit):
    part = read("docs/ASSET_AUDIT.md").split("## Last-resort AI uses", 1)
    if len(part) == 2:
        section = part[1].split("\n## ", 1)[0]
        allowed = set(re.findall(r"^\| `([^`]+)` \|", section, re.M))
SCAN_DIRS = ["cmake", "tools", "game", "engine/src", "engine/include", "tests", ".github"]
SCAN_FILES = ["CMakeLists.txt", "CMakePresets.json"]
EXT = (".cmake", ".txt", ".py", ".cpp", ".h", ".hpp", ".c", ".yml", ".yaml", ".sh", ".bat", ".ps1", ".json", ".toml")
SELF = rel(os.path.abspath(__file__))
# The accessibility option that reads menus aloud uses the player's own Windows voice
# (nothing is shipped or generated for the game): engine/src/platform/Speech.cpp. Kept on purpose.
KEPT = {"engine/src/platform/Speech.cpp", "engine/include/redline/Speech.h"}
targets = [os.path.join(ROOT, f) for f in SCAN_FILES]
for d in SCAN_DIRS:
    for root, dirs, files in os.walk(os.path.join(ROOT, d)):
        dirs[:] = [x for x in dirs if x not in ("__pycache__", "third_party")]
        targets += [os.path.join(root, f) for f in files if f.endswith(EXT)]
for t in targets:
    r = rel(t)
    if r == SELF or r in KEPT or r in allowed or not os.path.exists(t):
        continue
    with open(t, encoding="utf-8", errors="replace") as f:
        for n, line in enumerate(f, 1):
            m = ban.search(line)
            if m:
                problems.append(f"{r}:{n}: '{m.group(0)}' (AI/TTS generator: not allowed, or name it under 'Last-resort AI uses' in docs/ASSET_AUDIT.md)")
                break

if problems:
    print(f"Asset sourcing check: {len(problems)} problem(s)")
    for p in problems:
        print("  " + p)
    sys.exit(1)
print("Asset sourcing check: clean (every sound and asset credited or made here, no AI/TTS generators)")
