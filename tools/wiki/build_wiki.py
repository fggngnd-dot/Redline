#!/usr/bin/env python3
"""Builds Redline's GitHub wiki from the repository.

The wiki's hand-written pages live in docs/wiki/*.md, next to the code they
describe, so they go through pull requests like everything else. This script
copies them into a wiki checkout and adds the reference pages that are
generated from the code itself, so they can never go out of date:

  Command-Line-Flags.md  every RedlineSandbox flag (game/src/main.cpp)
  Headless-Checks.md     every Redline*Checks program (tests/CMakeLists.txt)
  Source-Map.md          every folder of engine/ and game/src/, with sizes
  Work-in-Progress.md    open pull requests (needs GITHUB_TOKEN; skipped without)
  Recent-Changes.md      the latest pull requests merged into main (same)
  Vehicle-Catalogue.md   every vehicle, one page per class, from the private
  Catalogue-*.md         Redline-Vehicles roster (needs VEHICLES_TOKEN; the
                         pages say so without it) + thumbnails in vehicles/
  Furniture-*.md         every furniture piece (tools/wiki/furniture.json)

Pictures: wiki pages point at docs/screenshots/... with relative paths (so
tools/readme/check_images.py can check them like the README); here they are
rewritten to raw.githubusercontent.com URLs on main, which is what the wiki
can show.

Usage:
  python3 tools/wiki/build_wiki.py OUT_DIR            # write the wiki into OUT_DIR
  python3 tools/wiki/build_wiki.py OUT_DIR --offline  # no GitHub API calls
Runs with the standard library only. The Wiki workflow
(.github/workflows/wiki.yml) runs it and pushes OUT_DIR to the wiki.
"""
import collections
import datetime
import glob
import json
import os
import re
import shutil
import sys
import urllib.request

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SLUG = os.environ.get('GITHUB_REPOSITORY', 'fggngnd-dot/redline')
RAW = f'https://raw.githubusercontent.com/{SLUG}/main/'
BLOB = f'https://github.com/{SLUG}/blob/main/'
TREE = f'https://github.com/{SLUG}/tree/main/'
SRC = os.path.join(REPO, 'docs', 'wiki')

GENERATED_NOTE = ('_This page is generated from the code by `tools/wiki/build_wiki.py` '
                  'every time `main` changes. Edit the code (or the script), not this page._\n')


def read(path):
    with open(os.path.join(REPO, path), encoding='utf-8', errors='replace') as f:
        return f.read()


# ---------------------------------------------------------------- hand pages

LINK_RE = re.compile(r'(!?\[[^\]]*\]\()([^)\s]+)(\))')


def rewrite_links(text):
    """Relative links in docs/wiki pages that point back into the repo
    (../screenshots/x.jpg, ../../game/src/map/) become absolute GitHub URLs."""
    def fix(m):
        target = m.group(2)
        if not target.startswith('../'):
            return m.group(0)
        path = os.path.normpath(os.path.join('docs/wiki', target)).replace(os.sep, '/')
        if path.startswith('..'):
            return m.group(0)
        if m.group(1).startswith('!'):
            url = RAW + path
        elif os.path.isdir(os.path.join(REPO, path)):
            url = TREE + path
        else:
            url = BLOB + path
        return m.group(1) + url + m.group(3)
    return LINK_RE.sub(fix, text)


def copy_hand_pages(out):
    names = []
    for path in sorted(glob.glob(os.path.join(SRC, '*.md'))):
        name = os.path.basename(path)
        if name == 'README.md':  # explains the folder; not a wiki page
            continue
        with open(path, encoding='utf-8') as f:
            text = f.read()
        with open(os.path.join(out, name), 'w', encoding='utf-8') as f:
            f.write(rewrite_links(text))
        names.append(name)
    return names


# ---------------------------------------------------------------- flags

FLAG_RE = re.compile(r'"(--[a-z0-9][a-z0-9-]*)"')
ARGS_RE = re.compile(r'i\s*\+\s*(\d+)\s*<\s*argc')
COMMENT_FLAG_RE = r'(?<![a-z0-9-]){}(?![a-z0-9-])'


def flag_table():
    main = read('game/src/main.cpp').splitlines()
    flags = collections.OrderedDict()
    for n, line in enumerate(main, 1):
        if 'argv' not in line and 'strcmp' not in line:
            continue
        for m in FLAG_RE.finditer(line):
            a = ARGS_RE.search(line)
            flags.setdefault(m.group(1), {'line': n, 'args': int(a.group(1)) if a else 0})

    # Descriptions: the first // comment in game/src that names the flag, else
    # the first sentence of the README or docs/WINDOWS.md that does.
    comments = []
    for path in sorted(glob.glob(os.path.join(REPO, 'game', 'src', '**', '*.*'), recursive=True)):
        if not path.endswith(('.cpp', '.h')):
            continue
        with open(path, encoding='utf-8', errors='replace') as f:
            for line in f:
                i = line.find('//')
                if i >= 0 and '--' in line[i:]:
                    comments.append(line[i + 2:].strip())
    docs = read('README.md') + '\n' + read('docs/WINDOWS.md')
    sentences = re.split(r'(?<=[.;])\s+|\n\s*[-|]\s*|\n\n', docs)

    for flag, info in flags.items():
        rx = re.compile(COMMENT_FLAG_RE.format(re.escape(flag)))
        desc = ''
        for c in comments:
            if rx.search(c):
                desc = c
                break
        if not desc:
            for s in sentences:
                if rx.search(s):
                    desc = ' '.join(s.split())
                    break
        desc = desc.replace('|', '\\|')
        if len(desc) > 240:
            desc = desc[:237].rstrip() + '...'
        info['desc'] = desc
    return flags


def write_flags(out):
    flags = flag_table()
    lines = ['# Command-line flags', '', GENERATED_NOTE,
             f'`RedlineSandbox` takes **{len(flags)} flags**. Most exist so a scene can be set up and '
             'photographed or tested without touching the keyboard: the README shots job, the Windows CI '
             'frames and the `tools/windows/*.bat` shortcuts are all built from them. In Visual Studio, add '
             'them under *Debug and Launch Settings* (`"args": [ ... ]`); from a terminal, put them after '
             '`RedlineSandbox.exe`.',
             '',
             'Handy ones: `--frames N` (quit after N frames), `--pause-at N`, `--screenshot-at N file.bmp`, '
             '`--camera X Y Z YAW PITCH` with `--fly-at N` (yaw 0 = north / -Z, 90 = east / +X), '
             '`--time 0-3` (noon, golden hour, dusk, night), `--wet`, `--opengl` / `--d3d12`, '
             '`--skip-menu`, `--place N`, `--wanted N`.',
             '',
             'The "Args" column is how many values follow the flag. The description is the comment next to '
             'the flag in the code (or the README sentence that mentions it); a blank one means nobody '
             'has written one yet.',
             '',
             '| Flag | Args | What it does | Code |',
             '| --- | --- | --- | --- |']
    for flag, info in sorted(flags.items()):
        lines.append(f"| `{flag}` | {info['args'] or ''} | {info['desc']} | "
                     f"[main.cpp:{info['line']}]({BLOB}game/src/main.cpp#L{info['line']}) |")
    write_env(lines)
    with open(os.path.join(out, 'Command-Line-Flags.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return len(flags)


# ---------------------------------------------------------------- environment variables

def write_env(out_lines):
    """Appends every REDLINE_* environment variable the code reads, with the
    comment nearest to where it is read."""
    seen = collections.OrderedDict()
    for path in sorted(glob.glob(os.path.join(REPO, 'engine', '**', '*.*'), recursive=True) +
                       glob.glob(os.path.join(REPO, 'game', '**', '*.*'), recursive=True)):
        if not path.endswith(('.cpp', '.h')) or 'third_party' in path:
            continue
        with open(path, encoding='utf-8', errors='replace') as f:
            lines = f.readlines()
        for i, line in enumerate(lines):
            for m in re.finditer(r'getenv\("(REDLINE_[A-Z0-9_]+)"\)', line):
                name = m.group(1)
                if name in seen:
                    continue
                desc = ''
                j = line.find('//')
                if j >= 0:
                    desc = line[j + 2:].strip()
                k = i - 1
                block = []
                while not desc and k >= 0 and lines[k].strip().startswith('//') and len(block) < 3:
                    block.insert(0, lines[k].strip().lstrip('/').strip())
                    k -= 1
                desc = desc or ' '.join(block)
                desc = desc.replace('|', '/')
                if len(desc) > 200:
                    desc = desc[:197].rstrip() + '...'
                rel = os.path.relpath(path, REPO).replace(os.sep, '/')
                seen[name] = (desc, rel, i + 1)
    out_lines += ['', '## Environment variables', '',
                  f'The code reads **{len(seen)}** `REDLINE_*` environment variables (set them before starting '
                  'the game, e.g. `set REDLINE_HITCH_MS=30` in Command Prompt). Most turn on a debug log.', '',
                  '| Variable | Comment where it is read | Code |', '| --- | --- | --- |']
    for name, (desc, rel, n) in sorted(seen.items()):
        out_lines.append(f'| `{name}` | {desc} | [{os.path.basename(rel)}:{n}]({BLOB}{rel}#L{n}) |')
    out_lines.append('')


# ---------------------------------------------------------------- key bindings

KEY_NAMES = {'LeftShift': 'Shift', 'LeftAlt': 'Alt', 'LeftControl': 'Ctrl', 'Up': 'Up arrow', 'Down': 'Down arrow',
             'Left': 'Left arrow', 'Right': 'Right arrow', 'Comma': ',', 'Period': '.', 'Grave': '~',
             'Backspace': 'Backspace', 'Enter': 'Enter', 'Escape': 'Esc'}
PAD_NAMES = {'PadA': 'A', 'PadB': 'B', 'PadX': 'X', 'PadY': 'Y', 'PadLB': 'LB', 'PadRB': 'RB',
             'PadLS': 'Left stick (click)', 'PadRS': 'Right stick (click)', 'PadBack': 'Back', 'PadStart': 'Start',
             'PadUp': 'D-pad up', 'PadDown': 'D-pad down', 'PadLeft': 'D-pad left', 'PadRight': 'D-pad right'}
AXIS_NAMES = {('LeftY', 'false'): 'Left stick up', ('LeftY', 'true'): 'Left stick down',
              ('LeftX', 'false'): 'Left stick left', ('LeftX', 'true'): 'Left stick right',
              ('RightY', 'false'): 'Right stick up', ('RightY', 'true'): 'Right stick down',
              ('RightX', 'false'): 'Right stick left', ('RightX', 'true'): 'Right stick right',
              ('LeftTrigger', 'true'): 'LT', ('RightTrigger', 'true'): 'RT'}


def binding_name(expr):
    expr = expr.strip()
    if expr in ('in::kNone', ''):
        return ''
    m = re.match(r'in::key\(Key::(\w+)\)', expr)
    if m:
        k = m.group(1)
        if k.startswith('Num') and k[3:].isdigit():
            return k[3:]
        return KEY_NAMES.get(k, k)
    m = re.match(r'in::mouse\(MouseButton::(\w+)\)', expr)
    if m:
        return {'Left': 'Left mouse', 'Right': 'Right mouse', 'Middle': 'Middle mouse'}.get(m.group(1), m.group(1))
    m = re.match(r'in::pad\(in::(\w+)\)', expr)
    if m:
        return PAD_NAMES.get(m.group(1), m.group(1))
    m = re.match(r'in::padAxis\(in::(\w+),\s*(true|false)\)', expr)
    if m:
        return AXIS_NAMES.get((m.group(1), m.group(2)), m.group(1))
    m = re.match(r'(\d+)', expr)
    if m:
        n = int(m.group(1))
        return chr(n) if 32 < n < 127 else expr
    return expr


def bindings_table():
    text = read('game/src/ui/Controls.cpp')
    rows = collections.OrderedDict()
    expr = r'(in::\w+\([^()]*(?:\([^()]*\))?[^()]*\)|in::kNone|\d+(?:\s*/\*[^*]*\*/)?)'
    item = re.compile(r'\{"(\w+)",\s*"((?:[^"\\]|\\.)*)",\s*' + expr + r',\s*' + expr + r',\s*' + expr +
                      r',\s*"([^"]+)"')
    for m in item.finditer(text):
        _id, label, key, alt, pad, group = m.groups()
        keys = ' / '.join(x for x in (binding_name(key), binding_name(alt)) if x)
        rows.setdefault(group, []).append((label.replace('|', '/'), keys, binding_name(pad)))
    lines = []
    for group, items in rows.items():
        lines += [f'### {group}', '', '| Action | Keyboard and mouse | Gamepad |', '| --- | --- | --- |']
        lines += [f'| {label} | {keys} | {pad} |' for label, keys, pad in items]
        lines.append('')
    return '\n'.join(lines), sum(len(v) for v in rows.values())


# ---------------------------------------------------------------- checks

def checks():
    text = read('tests/CMakeLists.txt').splitlines()
    found = []
    comment = []
    for line in text:
        s = line.strip()
        if s.startswith('#'):
            comment.append(s.lstrip('#').strip())
            continue
        m = re.match(r'add_executable\((Redline\w+Checks)\s+(\S+)', s)
        if m:
            desc = ' '.join(c for c in comment if c)
            desc = re.sub(r'^Headless checks \(no window needed\): build and run \w+\.\s*', '', desc)
            found.append((m.group(1), m.group(2).rstrip(')'), desc))
        comment = []
    return found


def write_checks(out):
    found = checks()
    lines = ['# Headless checks', '', GENERATED_NOTE,
             f'Redline has **{len(found)} headless check programs** in `tests/`. Each one builds a piece of the '
             'game with no window, plays it forward and checks the result (a car stops in its lane at a red '
             'light, a building falls the same way twice, the dice are fair over 24,000 throws...). They '
             'return a non-zero exit code on failure. CI runs every one of them on Windows (MSVC) and Linux '
             '(GCC) for every pull request; see [[Testing and CI|Testing-and-CI]].',
             '',
             'Run one: build, then `out\\build\\x64-release\\bin\\RedlineMapChecks.exe` (Windows) or '
             '`out/build/unix-release/bin/RedlineMapChecks` (Linux).',
             '',
             '| Program | What it checks | Source |',
             '| --- | --- | --- |']
    for name, src, desc in sorted(found):
        path = 'tests/' + src
        link = f'[{src}]({BLOB}{path})' if os.path.exists(os.path.join(REPO, path)) else src
        lines.append(f"| `{name}` | {desc.replace('|', '/')} | {link} |")
    lines.append('')
    with open(os.path.join(out, 'Headless-Checks.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return len(found)


# ---------------------------------------------------------------- source map

def first_comment(path):
    """The first comment block of a header, squashed to one line."""
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            out = []
            for line in f:
                s = line.strip()
                if s.startswith('#pragma') or s.startswith('#include') or not s:
                    if out:
                        break
                    continue
                if s.startswith('//'):
                    out.append(s.lstrip('/').strip())
                elif s.startswith('/*') or s.startswith('*'):
                    out.append(s.strip('/* ').strip())
                else:
                    break
            text = ' '.join(x for x in out if x)
            return (text[:200].rstrip() + '...') if len(text) > 200 else text
    except OSError:
        return ''


def count_lines(paths):
    n = 0
    for p in paths:
        with open(p, encoding='utf-8', errors='replace') as f:
            n += sum(1 for _ in f)
    return n


def write_source_map(out):
    code_ext = ('.cpp', '.h', '.inl', '.hlsl', '.glsl')
    lines = ['# Source map', '', GENERATED_NOTE,
             'Where everything lives, folder by folder, with its size. The engine (`engine/`) is a reusable '
             'library with no game code in it; the game (`game/src/`) is built on top of it. See '
             '[[Engine Overview|Engine-Overview]] and [[Game Systems|Game-Systems]] for what the pieces do.',
             '']
    total = 0
    for root, title in (('engine', 'Engine'), ('game/src', 'Game'), ('tests', 'Tests'), ('tools', 'Tools')):
        base = os.path.join(REPO, root)
        rows = []
        dirs = [base] + sorted(d for d in glob.glob(os.path.join(base, '**', ''), recursive=True)
                               if '__pycache__' not in d and 'third_party' not in d and os.path.normpath(d) != base)
        for d in dirs:
            d = os.path.normpath(d)
            files = [os.path.join(d, f) for f in sorted(os.listdir(d)) if os.path.isfile(os.path.join(d, f))]
            code = [f for f in files if f.endswith(code_ext + ('.py', '.cmake', '.txt', '.bat'))]
            if not files:
                continue
            n = count_lines([f for f in files if f.endswith(code_ext + ('.py',))])
            if root in ('engine', 'game/src'):
                total += count_lines([f for f in files if f.endswith(code_ext)])
            rel = os.path.relpath(d, REPO).replace(os.sep, '/')
            headers = [f for f in files if f.endswith('.h')]
            names = ', '.join(os.path.splitext(os.path.basename(f))[0] for f in (headers or code)[:14])
            if len(headers or code) > 14:
                names += f', ... ({len(headers or code)} in all)'
            blurb = ''
            for h in headers:
                blurb = first_comment(h)
                if blurb:
                    break
            rows.append(f'| [`{rel}/`]({TREE}{rel}) | {len(files)} | {n:,} | {names} | {blurb.replace("|", "/")} |')
        lines += [f'## {title}', '', '| Folder | Files | Code lines | Main pieces | First header says |',
                  '| --- | --- | --- | --- | --- |'] + rows + ['']
    lines.insert(4, f'\n**{total:,} lines** of C++ in `engine/` and `game/src/` (third-party code not counted).\n')
    with open(os.path.join(out, 'Source-Map.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))


# ---------------------------------------------------------------- catalogues
#
# The vehicle roster lives in the private Redline-Vehicles repository (models,
# packs, the CATALOG.md list). The wiki is public, so only pictures and facts
# leave it: never a model file, a download link, a pack or file name, a hash,
# a token, or the real cars a model was sized from (the "study" notes).

VEHICLES_REPO = os.environ.get('REDLINE_VEHICLES_REPO', 'fggngnd-dot/Redline-Vehicles')
VEHICLES_REF = os.environ.get('REDLINE_VEHICLES_REF', 'main')  # the roster's branch
WIKI_RAW = f'https://raw.githubusercontent.com/wiki/{SLUG}/'
# Catalogue sets (models/<set>/ in Redline-Vehicles) -> wiki class page.
VEHICLE_CLASSES = [
    ('Catalogue-Cars', 'Cars', ('first-24-cars', 'redline-cars'),
     'Everyday cars, sports cars, classics, off-roaders and police cars.'),
    ('Catalogue-Supercars', 'Supercars', ('supercars',),
     'Supercars, hypercars and endurance racers.'),
    ('Catalogue-Heavy-Trucks-and-Trailers', 'Heavy trucks and trailers', ('redline-heavy', 'semis'),
     'Tractors, work trucks, armoured trucks and the trailers they pull.'),
    ('Catalogue-City-and-Service', 'City and service', ('redline-service', 'city-service'),
     'Taxis, buses, vans and the trucks that keep Shy Town running.'),
    ('Catalogue-Special', 'Special', (),  # every set not named above lands here
     'Vehicles that fit no other class.'),
]
# Real makes and models never appear on the public pages. The roster only uses
# our own names; this is the safety net if a real one slips into a field we show.
REAL_NAMES = re.compile(r'\b(porsche|ferrari|lamborghini|bugatti|mclaren|koenigsegg|pagani|maserati|lotus|'
                        r'chevrolet|chevy|corvette|camaro|cadillac|buick|pontiac|oldsmobile|dodge|chrysler|'
                        r'plymouth|ford|mustang|lincoln|mercury|jeep|hummer|gmc|tesla|rivian|toyota|camry|'
                        r'lexus|honda|acura|nissan|datsun|infiniti|mazda|subaru|mitsubishi|suzuki|hyundai|'
                        r'kia|bmw|mercedes|benz|audi|volkswagen|vw|opel|volvo|saab|scania|daf|iveco|renault|'
                        r'peugeot|citroen|fiat|lancia|alfa romeo|jaguar|land rover|range rover|rolls-royce|'
                        r'bentley|aston martin|peterbilt|kenworth|freightliner|mack trucks|navistar|'
                        r'international harvester|checker marathon|crown victoria|caprice|tahoe|'
                        r'am general|humvee|oshkosh|new flyer|gillig|bluebird)\b', re.I)


def catalogue_note(source):
    return (f'_This page is generated by `tools/wiki/build_wiki.py` {source}, every time `main` changes '
            'and every six hours. Edit that, not this page._\n')


def vehicles_api(path, raw=False):
    token = os.environ.get('VEHICLES_TOKEN')
    req = urllib.request.Request(f'https://api.github.com/repos/{VEHICLES_REPO}/' + path,
                                 headers={'Accept': 'application/vnd.github.raw' if raw else
                                          'application/vnd.github+json',
                                          'User-Agent': 'redline-wiki-builder',
                                          'Authorization': 'Bearer ' + token})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def read_vehicle_catalog(text):
    """CATALOG.md -> [(section title, set, [{key, name, type, thumb}])]."""
    sections, cur = [], None
    for line in text.splitlines():
        m = re.match(r'^## (.+?)(?: \(\d+\))?\s*$', line)
        if m:
            cur = [m.group(1), None, []]
            sections.append(cur)
            continue
        if cur is None:
            continue
        m = re.search(r'\(models/([a-z0-9_-]+)/?\)', line)
        if m and cur[1] is None:
            cur[1] = m.group(1)
        if line.startswith('| <a'):
            cells = [c.strip() for c in line.strip().strip('|').split('|')]
            thumb = re.search(r'<img[^>]*src="(thumbs/[^"]+\.jpg)"', cells[0])
            name = re.search(r'\*\*(.+?)\*\*', cells[1])
            key = re.search(r'`([^`]+)`', cells[1])
            if name and key:
                cur[2].append({'key': key.group(1), 'name': name.group(1), 'type': cells[2],
                               'thumb': thumb.group(1) if thumb else None})
    return [s for s in sections if s[1] and s[2]]


def vehicle_year(meta, v):
    if isinstance(meta.get('year'), int):
        return str(meta['year'])
    for text in (v['type'], v['name']):
        m = re.search(r'\((\d{4})\)|\bof (\d{4})\b|\b(1[89]\d\d|20\d\d)\b', text)
        if m:
            return next(g for g in m.groups() if g)
        m = re.search(r'\b(1[89]\d0s|20\d0s)\b', text)
        if m:
            return m.group(1)
    return ''


WORKS = [  # (piece-name pattern, what it is): checked against the model's moving pieces
    (r'steer|knuckle', 'steering'), (r'^door|_door|door_', 'doors'), (r'^hood|bonnet', 'hood'),
    (r'trunk|boot|tailgate|liftgate|hatch', 'trunk or tailgate'), (r'window', 'windows'),
    (r'wiper', 'wipers'), (r'needle|gauge', 'gauges'), (r'pedal', 'pedals'),
    (r'gear_lever|shifter', 'gear lever'), (r'roof|sunroof|canopy', 'roof'),
    (r'fifth_wheel|coupler|kingpin', 'hitch'), (r'landing|leg_', 'legs'), (r'boom|crane|davit', 'crane or boom'),
    (r'ladder', 'ladder'), (r'outrigger|stabil', 'outriggers'), (r'tip|dump|body_bed|chip_box', 'tipping body'),
    (r'drum', 'mixer drum'), (r'turret|gun_ring', 'turret'), (r'arm_lift|loader|packer|blade|fork', 'loader'),
    (r'stop_arm', 'stop arm'), (r'ramp|lift_platform|wheelchair', 'ramp or lift'), (r'reel|hose', 'hose reels'),
    (r'brush|broom', 'brushes'), (r'locker', 'lockers'), (r'seat', 'seats'), (r'petal|gill|gimbal', 'hull pieces'),
    (r'propshaft|driveshaft|axle', 'drive shafts and axles'), (r'fan', 'engine fan'),
]


def vehicle_facts(meta, v, makes):
    """Only the facts we show. Fields that may hold real names (study, notes) are never read."""
    rl = meta.get('redline') if isinstance(meta.get('redline'), dict) else {}
    size = None
    if isinstance(meta.get('size_mm'), list) and len(meta['size_mm']) >= 3:
        size = [x / 1000 for x in meta['size_mm'][:3]]
    elif isinstance(meta.get('size_m'), list) and len(meta['size_m']) >= 3:
        size = meta['size_m'][:3]
    elif isinstance(rl.get('size'), list) and len(rl['size']) >= 3:
        size = rl['size'][:3]
    pieces = []
    for src in (meta.get('pieces'), rl.get('moving')):
        if isinstance(src, dict):
            pieces += list(src)
        elif isinstance(src, list):
            pieces += [p.get('name', '') if isinstance(p, dict) else str(p) for p in src]
    works = []
    for rx, label in WORKS:
        if label not in works and any(re.search(rx, p, re.I) for p in pieces):
            works.append(label)
    if 'suspension_travel' in rl or any(re.match(r'wheel', p) for p in pieces):
        works.append('suspension')
    n_moving = meta.get('moving_pieces') or meta.get('moving_parts') or len(set(pieces)) or None
    first = v['name'].split()[0]
    make = meta.get('make') if isinstance(meta.get('make'), str) else (first if makes.get(first, 0) > 1 else '')
    lights = meta.get('lights') if isinstance(meta.get('lights'), dict) else {}
    return {
        'make': make, 'year': vehicle_year(meta, v),
        'size': size, 'mass': rl.get('mass_kg') or meta.get('mass_kg'),
        'seats': len(rl['seats']) if isinstance(rl.get('seats'), dict) else None,
        'engine': meta.get('engine') if isinstance(meta.get('engine'), str) else '',
        'drive': (meta.get('drive') if isinstance(meta.get('drive'), str) else
                  (f"{rl['drive']}-wheel drive" if rl.get('drive') in ('rear', 'front', 'all') else '')),
        'moving': n_moving, 'works': works,
        'lights': sum(x for x in lights.values() if isinstance(x, int)) or None,
    }


def vehicle_entry(v, f, status, picture):
    lines = [f"**{v['name']}**" + (f" ({f['year']})" if f['year'] and f['year'] not in v['name'] else ''),
             ('In the game' if status else 'Coming soon') + (f" · make: {f['make']}" if f['make'] else '')]
    kind = v['type']
    if f['year']:
        kind = re.sub(r'\s*\(' + f['year'] + r'\)\s*$', '', kind)
    lines.append(kind)
    nums = []
    if f['size']:
        nums.append('{:.2f} x {:.2f} x {:.2f} m (length x width x height)'.format(*f['size']))
    if f['mass']:
        nums.append(f"{int(f['mass']):,} kg")
    if f['seats'] and not re.search(r'\d+-seat', v['type']):
        nums.append(f"{f['seats']} seats")
    if nums:
        lines.append(' · '.join(nums))
    drive = f['drive'].split(';')[0].strip()
    if f['engine'] or drive:
        lines.append(' · '.join(x for x in (f['engine'], drive) if x))
    works = list(f['works'])
    if f['lights']:
        works.append(f"{f['lights']} lamps")
    if works or f['moving']:
        lines.append('What works: ' + (', '.join(works) if works else 'moving pieces') +
                     (f" ({f['moving']} moving pieces)" if f['moving'] else ''))
    pic = f'<img src="{picture}" width="300" alt="{v["name"]}">' if picture else ''
    text = '<br>'.join(x.replace('|', '/') for x in lines)
    return f'| {pic} | {text} |'


def picture_ok(data):
    low = data.lower()
    sys.path.insert(0, os.path.join(REPO, 'tools', 'readme'))
    try:
        from check_images import AI_MARKERS
    except Exception:
        AI_MARKERS = [b'trainedalgorithmicmedia', b'midjourney', b'stable diffusion', b'dall-e']
    return data[:3] == b'\xff\xd8\xff' and not any(m in low for m in AI_MARKERS)


def in_game_packs():
    """Packs Redline's main downloads (assets/vehicles.txt, first word of each line)."""
    path = os.path.join(REPO, 'assets', 'vehicles.txt')
    if not os.path.exists(path):
        return set()
    return {l.split()[0] for l in open(path, encoding='utf-8') if l.strip() and not l.startswith('#')}


def words(name):
    """Name words without years, for matching game folders to roster names."""
    return [w for w in re.findall(r'[a-z0-9]+', name.lower()) if not re.fullmatch(r'(1[89]|20)\d\d', w)]


# Model folders in Redline's assets/cars/ whose name matches two roster entries.
CAR_FOLDER_NAMES = {'regent-sovereign': 'Regent Sovereign (1954)'}


def in_game_names(packs, all_names):
    """Roster names that Redline's main has: packs it downloads, or models in assets/cars/."""
    shipped = in_game_packs()
    names = {n for n, (pack, slug) in packs.items() if pack in shipped}
    cars = os.path.join(REPO, 'assets', 'cars')
    folders = set(os.listdir(cars)) if os.path.isdir(cars) else set()
    by_slug = {slug: n for n, (pack, slug) in packs.items()}
    for folder in folders:
        if folder in by_slug:
            names.add(by_slug[folder])
        elif folder in CAR_FOLDER_NAMES:
            names.add(CAR_FOLDER_NAMES[folder])
        else:
            want = set(words(folder))
            fits = [(len(words(n)) - len(want), n) for n in all_names if want <= set(words(n))]
            fits.sort()
            if fits and (len(fits) == 1 or fits[0][0] < fits[1][0]):
                names.add(fits[0][1])
    return names


def write_vehicle_pages(out):
    """Vehicle-Catalogue.md + one page per class. Returns the number of vehicles listed."""
    roster, reason = [], ''
    in_game = set()
    if not os.environ.get('VEHICLES_TOKEN'):
        reason = 'this build had no access to the vehicle roster'
    else:
        try:
            sections = read_vehicle_catalog(vehicles_api(f'contents/CATALOG.md?ref={VEHICLES_REF}', raw=True).decode('utf-8'))
        except Exception as e:
            raise RuntimeError(f'could not read the vehicle roster: {e}')
        packs = {}  # roster name -> (pack file, game folder): matched against Redline, never shown
        for ref in ('?ref=' + VEHICLES_REF, ''):
            try:
                gp = json.loads(vehicles_api('contents/game-packs.json' + ref, raw=True))
                names = {v['name'] for _, _, vs in sections for v in vs}
                by_key = {(vset, v['key']): v['name'] for _, vset, vs in sections for v in vs}
                for x in gp.get('vehicles', []):  # by name; by set and key if renamed since
                    name = x.get('name') if x.get('name') in names else by_key.get((x.get('set'), x.get('key')))
                    if name:
                        packs[name] = (x.get('pack'), x.get('slug'))
                break
            except Exception:
                continue
        in_game = in_game_names(packs, [v['name'] for _, _, vs in sections for v in vs])
        makes = collections.Counter(v['name'].split()[0] for _, _, vs in sections for v in vs)
        for title, vset, vs in sections:
            for v in vs:
                try:
                    meta = json.loads(vehicles_api(f"contents/models/{vset}/{v['key']}/{v['key']}.json?ref={VEHICLES_REF}",
                                                   raw=True))
                except Exception:
                    meta = {}
                f = vehicle_facts(meta, v, makes)
                picture = None
                if v['thumb']:
                    try:
                        data = vehicles_api(f"contents/{v['thumb']}?ref={VEHICLES_REF}", raw=True)
                        if picture_ok(data):
                            rel = f"vehicles/{vset}/{v['key']}.jpg"
                            os.makedirs(os.path.join(out, 'vehicles', vset), exist_ok=True)
                            with open(os.path.join(out, rel), 'wb') as fh:
                                fh.write(data)
                            picture = WIKI_RAW + rel
                        else:
                            print(f"warning: skipped the picture of {v['name']} (not a plain JPEG render)")
                    except Exception as e:
                        print(f"warning: no picture for {v['name']} ({e})")
                roster.append((title, vset, v, f, v['name'] in in_game, picture))
    named = {s for _, _, sets, _ in VEHICLE_CLASSES for s in sets}
    counts = []
    for page, cls, sets, blurb in VEHICLE_CLASSES:
        rows = [r for r in roster if (r[1] in sets) or (not sets and r[1] not in named)]
        n_in = sum(1 for r in rows if r[4])
        counts.append((page, cls, len(rows), n_in, blurb))
        lines = [f'# {cls}', '', f'{blurb} Part of the [[Vehicle Catalogue|Vehicle-Catalogue]].', '']
        if reason:
            lines += [f'_The catalogue is filled in by the Wiki workflow; {reason}._', '']
        elif not rows:
            lines += ['_No vehicles in this class yet._', '']
        else:
            lines += [f'{len(rows)} vehicles: {n_in} in the game, {len(rows) - n_in} coming soon.', '']
        for title in dict.fromkeys(r[0] for r in rows):
            group = [r for r in rows if r[0] == title]
            lines += [f'## {title} ({len(group)})', '', '| | |', '|---|---|']
            lines += [vehicle_entry(r[2], r[3], r[4], r[5]) for r in group]
            lines.append('')
        lines += ['---', catalogue_note('from the vehicle roster'), '']
        text = '\n'.join(lines)
        bad = REAL_NAMES.search(text)
        if bad:
            raise RuntimeError(f'the {cls} page would name a real make or model ("{bad.group(0)}"): '
                               'fix the roster in Redline-Vehicles first')
        with open(os.path.join(out, page + '.md'), 'w', encoding='utf-8') as fh:
            fh.write(text)
    total = sum(c[2] for c in counts)
    lines = ['# Vehicle Catalogue', '',
             "Every vehicle made for Redline, with a picture, the facts and what works on it. "
             "The models themselves are kept in a private repository; this catalogue is rebuilt from its "
             "roster every six hours, so a new vehicle shows up here on its own once it is added there. "
             "\"In the game\" means Redline's main branch downloads it; \"coming soon\" means it is finished "
             "but not in the game yet. How the cars drive and break: [[Vehicles]].", '',
             '| Class | Vehicles | In the game | Coming soon |', '|---|---|---|---|']
    lines += [f'| [[{cls}|{page}]] | {n} | {n_in} | {n - n_in} |' for page, cls, n, n_in, _ in counts]
    lines += [f'| **All** | **{total}** | **{sum(c[3] for c in counts)}** | **{total - sum(c[3] for c in counts)}** |', '']
    if reason:
        lines += [f'_The catalogue is filled in by the Wiki workflow; {reason}._', '']
    lines += ['## Adding a vehicle', '',
              'Add the finished model, its `.json` facts and a thumbnail render to the vehicle repository and '
              'a row to its `CATALOG.md` (the filing rules are in its README). The next Wiki run puts it on the '
              'right class page. A new kind of vehicle gets its own class by adding it to `VEHICLE_CLASSES` in '
              '`tools/wiki/build_wiki.py`; until then it is listed under Special. Only our own renders may be '
              'the picture, and the pages never name the real cars a model was sized from.', '',
              '---', catalogue_note('from the vehicle roster'), '']
    with open(os.path.join(out, 'Vehicle-Catalogue.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines))
    return total


FURNITURE_PAGES = [('Furniture-Seating', 'Seating'), ('Furniture-Bedroom', 'Bedroom')]


def furniture_entry(p):
    w, d, h = p['size_m']
    lines = [f"**{p['name']}**" + (f" · ${p['price']:,}" if p.get('price') else '')]
    if p.get('style') or p.get('design'):
        about = ', '.join(x for x in (p.get('style', ''), p.get('design', '')) if x)
        lines.append(about[:1].upper() + about[1:])
    nums = [f'{w:.2f} x {d:.2f} x {h:.2f} m (width x depth x height)']
    if p.get('seats') and p.get('group') == 'Beds':
        nums.append(f"sleeps {p['seats']}")
    elif p.get('seats'):
        nums.append(f"{p['seats']} seat" + ('s' if p['seats'] > 1 else ''))
    if p.get('mass_kg'):
        nums.append(f"{p['mass_kg']} kg")
    lines.append(' · '.join(nums))
    extra = []
    if p.get('moving'):
        extra.append('Opens or moves: ' + p['moving'])
    if p.get('colours', 1) > 1:
        extra.append(f"{p['colours']} colours")
    if extra:
        lines.append(' · '.join(extra))
    pic = f'<img src="{RAW}docs/screenshots/furniture/{p["key"]}.jpg" width="220" alt="{p["name"]}">'
    return f"| {pic} | {'<br>'.join(x.replace('|', '/') for x in lines)} |"


def write_furniture_pages(out):
    path = os.path.join(REPO, 'tools', 'wiki', 'furniture.json')
    pieces = json.load(open(path, encoding='utf-8'))['pieces'] if os.path.exists(path) else []
    counts = []
    for page, room in FURNITURE_PAGES:
        rows = [p for p in pieces if p['room'] == room]
        counts.append((page, room, len(rows), len({p['group'] for p in rows})))
        lines = [f'# Furniture: {room.lower()}', '',
                 f'{len(rows)} pieces, grouped by type. Part of the [[Furniture Catalogue|Furniture-Catalogue]].', '']
        for group in dict.fromkeys(p['group'] for p in rows):
            g = [p for p in rows if p['group'] == group]
            lines += [f'## {group} ({len(g)})', '', '| | |', '|---|---|'] + [furniture_entry(p) for p in g] + ['']
        lines += ['---', catalogue_note('from `tools/wiki/furniture.json`'), '']
        with open(os.path.join(out, page + '.md'), 'w', encoding='utf-8') as fh:
            fh.write('\n'.join(lines))
    lines = ['# Furniture Catalogue', '',
             'Every furniture piece made for Redline\'s rooms: all our own Blender models (built by Python '
             'scripts), with wood from CC0 Poly Haven veneer scans and every other texture drawn in code. '
             'Prices are what the piece costs in the game\'s shops. The models are kept in a private repository; '
             'only the pictures and facts are here.', '',
             '| Room | Pieces | Types |', '|---|---|---|']
    lines += [f'| [[{room}|{page}]] | {n} | {t} |' for page, room, n, t in counts]
    lines += [f'| **All** | **{len(pieces)}** | |', '', '## Adding furniture', '',
              'Run `python3 tools/wiki/import_furniture.py seating|bedroom FOLDER` on a hand-over folder: it '
              'adds the pieces to `tools/wiki/furniture.json`, puts a small picture of each in '
              '`docs/screenshots/furniture/` and declares it in `PROVENANCE.txt`. A new room needs a line in '
              '`FURNITURE_PAGES` (build_wiki.py) and a reader in import_furniture.py.', '',
              '---', catalogue_note('from `tools/wiki/furniture.json`'), '']
    with open(os.path.join(out, 'Furniture-Catalogue.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines))
    return len(pieces)


# ---------------------------------------------------------------- pull requests

def github(path):
    token = os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN')
    req = urllib.request.Request('https://api.github.com/' + path,
                                 headers={'Accept': 'application/vnd.github+json',
                                          'User-Agent': 'redline-wiki-builder'})
    if token:
        req.add_header('Authorization', 'Bearer ' + token)
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def clean_title(t):
    return t.replace('|', '/').replace('[', '(').replace(']', ')')


def write_prs(out):
    open_prs = []
    for page in range(1, 6):
        batch = github(f'repos/{SLUG}/pulls?state=open&per_page=100&page={page}')
        open_prs += batch
        if len(batch) < 100:
            break
    merged = []
    for page in range(1, 3):
        batch = github(f'repos/{SLUG}/pulls?state=closed&sort=updated&direction=desc&per_page=100&page={page}')
        merged += [p for p in batch if p.get('merged_at')]
        if len(batch) < 100:
            break
    merged.sort(key=lambda p: p['merged_at'], reverse=True)
    today = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%d %H:%M UTC')

    lines = ['# Work in progress', '', GENERATED_NOTE.replace('every time `main` changes', 'every few hours'),
             f'As of **{today}** there are **{len(open_prs)} open pull requests**: features that are built '
             'and being checked, but **not in `main` yet**. Everything else in this wiki describes `main`. '
             'Many threads work at once and merge their own milestones once CI is green, so this list moves '
             'quickly.', '',
             '| PR | What | Opened | Draft |', '| --- | --- | --- | --- |']
    for p in sorted(open_prs, key=lambda p: p['number'], reverse=True):
        lines.append(f"| [#{p['number']}]({p['html_url']}) | {clean_title(p['title'])} | "
                     f"{p['created_at'][:10]} | {'yes' if p.get('draft') else ''} |")
    lines.append('')
    with open(os.path.join(out, 'Work-in-Progress.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))

    lines = ['# Recent changes', '', GENERATED_NOTE.replace('every time `main` changes', 'every few hours'),
             f'The latest {min(60, len(merged))} pull requests merged into `main` (newest first). The full '
             f'history is in the [pull requests](https://github.com/{SLUG}/pulls?q=is%3Apr+is%3Amerged) and, '
             'with pictures from each milestone, in [docs/HISTORY.md]'
             f'({BLOB}docs/HISTORY.md).', '',
             '| Merged | PR | What |', '| --- | --- | --- |']
    for p in merged[:60]:
        lines.append(f"| {p['merged_at'][:10]} | [#{p['number']}]({p['html_url']}) | {clean_title(p['title'])} |")
    lines.append('')
    with open(os.path.join(out, 'Recent-Changes.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    return len(open_prs), len(merged)


# ---------------------------------------------------------------- main

def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    out = argv[1]
    offline = '--offline' in argv
    os.makedirs(out, exist_ok=True)
    # Clear old pages (keep the wiki's .git) so removed pages disappear.
    for name in os.listdir(out):
        if name == '.git':
            continue
        p = os.path.join(out, name)
        shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)

    pages = copy_hand_pages(out)
    controls = os.path.join(out, 'Controls.md')
    if os.path.exists(controls):
        table, n_actions = bindings_table()
        if n_actions < 10:
            print(f'error: only {n_actions} actions read from game/src/ui/Controls.cpp; the format changed?')
            return 1
        with open(controls, encoding='utf-8') as f:
            text = f.read()
        with open(controls, 'w', encoding='utf-8') as f:
            f.write(text.replace('<!-- generated:bindings -->', table))
    n_flags = write_flags(out)
    n_checks = write_checks(out)
    write_source_map(out)
    n_vehicles = write_vehicle_pages(out)
    n_furniture = write_furniture_pages(out)
    summary = (f'{len(pages)} hand-written pages, {n_flags} flags, {n_checks} check programs, '
               f'{n_vehicles} vehicles, {n_furniture} furniture pieces')
    if offline:
        for name, title in (('Work-in-Progress.md', 'Work in progress'), ('Recent-Changes.md', 'Recent changes')):
            with open(os.path.join(out, name), 'w', encoding='utf-8') as f:
                f.write(f'# {title}\n\n_Built offline: see the [pull requests](https://github.com/{SLUG}/pulls)._\n')
    else:
        try:
            n_open, n_merged = write_prs(out)
            summary += f', {n_open} open PRs, {n_merged} recent merges'
        except Exception as e:  # the API is a nice-to-have; the wiki still builds
            print(f'warning: could not read pull requests ({e}); those pages say so')
            for name, title in (('Work-in-Progress.md', 'Work in progress'), ('Recent-Changes.md', 'Recent changes')):
                with open(os.path.join(out, name), 'w', encoding='utf-8') as f:
                    f.write(f'# {title}\n\n_Could not reach GitHub this time: see the '
                            f'[pull requests](https://github.com/{SLUG}/pulls)._\n')

    # Every [[Page|Target]] link must point at a page that exists.
    have = {os.path.splitext(n)[0] for n in os.listdir(out) if n.endswith('.md')}
    missing = set()
    for name in os.listdir(out):
        if not name.endswith('.md'):
            continue
        with open(os.path.join(out, name), encoding='utf-8') as f:
            for m in re.finditer(r'\[\[([^\]|]+)(?:\|([^\]]+))?\]\]', f.read()):
                target = (m.group(2) or m.group(1)).strip().replace(' ', '-')
                if target not in have:
                    missing.add(f'{name}: [[{m.group(0)[2:-2]}]]')
    if missing:
        for m in sorted(missing):
            print('broken wiki link: ' + m)
        return 1
    # GitHub's [[Title|Page]] links break inside tables (the | splits the
    # cell), so write every one as a plain Markdown link instead.
    for name in os.listdir(out):
        if not name.endswith('.md'):
            continue
        path = os.path.join(out, name)
        with open(path, encoding='utf-8') as f:
            text = f.read()
        text = re.sub(r'\[\[([^\]|]+)(?:\|([^\]]+))?\]\]',
                      lambda m: f'[{m.group(1).strip()}]({(m.group(2) or m.group(1)).strip().replace(" ", "-")})', text)
        with open(path, 'w', encoding='utf-8') as f:
            f.write(text)
    print('Wiki built: ' + summary)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
