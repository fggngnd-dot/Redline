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
import urllib.error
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
    """Packs Redline's main downloads (assets/vehicles.txt and assets/vehicle-lists/*.txt, first word of each line)."""
    paths = [os.path.join(REPO, 'assets', 'vehicles.txt')]
    sets = os.path.join(REPO, 'assets', 'vehicle-lists')
    if os.path.isdir(sets):
        paths += [os.path.join(sets, n) for n in sorted(os.listdir(sets)) if n.endswith('.txt')]
    return {l.split()[0] for p in paths if os.path.exists(p)
            for l in open(p, encoding='utf-8') if l.strip() and not l.startswith('#')}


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


# The wiki's vehicle pages, each a group of the game's own classes (vehicleClassName in game/src/CarModels.cpp,
# plus the showroom's bike and boat rows). A class not named here lands on Special.
GAME_CLASS_PAGES = [
    ('Catalogue-Cars', 'Cars', 'Everyday cars, sports cars, classics, luxury cars, off-roaders, pickups and vans.',
     ('Compacts', 'Sedans & wagons', 'Sports cars', 'Muscle', 'Classics', 'Luxury', 'SUVs & off-road', 'Pickups', 'Vans')),
    ('Catalogue-Supercars', 'Supercars', 'Supercars, hypercars and The Collection\'s one-offs.',
     ('Supercars', 'The Collection')),
    ('Catalogue-City-and-Service', 'City and service',
     'Police, ambulances and fire engines, taxis and buses, the city\'s own trucks, work trucks, the National Guard and '
     'the machines on the building sites.',
     ('Emergency', 'Taxis & buses', 'City & service', 'Construction & work', 'Military', 'Machines')),
    ('Catalogue-Heavy-Trucks-and-Trailers', 'Heavy trucks and trailers', 'Semi tractors and the trailers they pull.',
     ('Semi trucks', 'Trailers')),
    ('Catalogue-Bikes-and-Quads', 'Bikes and quads',
     'Bicycles, e-scooters, mopeds, motorbikes, trikes, quads and side-by-sides.',
     ('Bicycles & scooters', 'Motorbikes', 'Motorcycles', 'Quads & side-by-sides')),
    ('Catalogue-Airport-Vehicles', 'Airport vehicles',
     'The airport\'s ground machines: tugs, belt and container loaders, stairs, catering, fuel, de-icing, buses and carts.',
     ('Airport ground machines',)),
    ('Catalogue-RVs-and-Campers', 'RVs and campers', 'Motorhomes, camper vans, pickup campers and the caravans they tow.',
     ('RVs & campers',)),
    ('Catalogue-Boats', 'Boats', 'Everything that floats.', ('Boats',)),
    ('Catalogue-Aircraft', 'Aircraft', 'Airliners, jets, light planes, warbirds, helicopters and airships.',
     ('Airliners', 'Jets', 'Light planes', 'Warbirds', 'Helicopters', 'Airships', 'Aircraft')),
    ('Catalogue-Special', 'Special', 'Vehicles that fit no other class.', ('Special',)),
]


def name_key(name):
    """A vehicle name for matching the game's list to the roster: no year, case or punctuation."""
    name = re.sub(r'\(\s*(1[89]|20)\d\d\s*\)', ' ', name.lower())
    return ' '.join(re.findall(r'[a-z0-9]+', name))


def load_game_list():
    """The game's own vehicle list (tests/VehicleList.cpp), as the Linux CI job left it on main.

    VEHICLE_LIST=<file> uses a file instead (to build locally after running RedlineVehicleList). The Wiki workflow
    keeps the last list it read in its cache (VEHICLE_LIST_CACHE, a file): main's CI runs are often cancelled by the
    next push before the Linux job uploads one, and then the pages keep the last list instead of falling back."""
    path = os.environ.get('VEHICLE_LIST')
    if path:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    cache = os.environ.get('VEHICLE_LIST_CACHE')
    try:
        data = load_game_list_artifact()
    except Exception as e:  # noqa: BLE001 - any failure: the cached list, or the roster
        data = None
        print(f'::warning::vehicle list artifact not read ({e})')
    if data and cache:
        with open(cache, 'w', encoding='utf-8') as f:
            json.dump(data, f)
    elif not data and cache and os.path.exists(cache):
        with open(cache, encoding='utf-8') as f:
            data = json.load(f)
        print(f"using the last vehicle list (from {data.get('_from', '?')}): main has no newer one yet")
    return data


def load_game_list_artifact():
    """The newest vehicle-list artifact of VEHICLE_LIST_BRANCH, or None."""
    if not (os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN')):
        return None
    import io
    import zipfile
    arts = github(f'repos/{SLUG}/actions/artifacts?name=vehicle-list&per_page=100').get('artifacts', [])
    branch = os.environ.get('VEHICLE_LIST_BRANCH') or 'main'
    arts = [a for a in arts if not a.get('expired') and (a.get('workflow_run') or {}).get('head_branch') == branch]
    if not arts:
        return None
    arts.sort(key=lambda a: a.get('created_at', ''), reverse=True)
    token = os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN')
    # The API answers with a redirect to a signed storage URL, which refuses a request that still carries the
    # Authorization header (urllib keeps it on redirects): take the address and fetch it bare.
    class NoRedirect(urllib.request.HTTPRedirectHandler):
        def redirect_request(self, *args, **kwargs):
            return None

    req = urllib.request.Request(arts[0]['archive_download_url'],
                                 headers={'Authorization': 'Bearer ' + token, 'User-Agent': 'redline-wiki-builder'})
    try:
        with urllib.request.build_opener(NoRedirect).open(req, timeout=60) as r:
            body = r.read()
    except urllib.error.HTTPError as e:
        if e.code not in (301, 302, 303, 307, 308):
            raise
        with urllib.request.urlopen(urllib.request.Request(e.headers['Location'],
                                    headers={'User-Agent': 'redline-wiki-builder'}), timeout=60) as r:
            body = r.read()
    z = zipfile.ZipFile(io.BytesIO(body))
    data = json.loads(z.read('vehicles.json').decode('utf-8'))
    data['_from'] = (arts[0].get('workflow_run') or {}).get('head_sha', '')[:7]
    return data


def readme_shot_pictures():
    """{caption text: picture URL} of the README shots (tools/readme/shots/*.txt) that have a picture on main."""
    shots = {}
    for path in sorted(glob.glob(os.path.join(REPO, 'tools', 'readme', 'shots', '*.txt'))):
        for line in open(path, encoding='utf-8'):
            parts = [p.strip() for p in line.split('|')]
            if len(parts) < 3 or line.lstrip().startswith('#'):
                continue
            if os.path.exists(os.path.join(REPO, 'docs', 'screenshots', 'latest', parts[0] + '.jpg')):
                shots[parts[1]] = f'{RAW}docs/screenshots/latest/{parts[0]}.jpg'
    return shots


# Roster models that game-packs.json doesn't list because the game builds them its own way, by roster key: the
# game's slug for them (so "Coming next" knows they're in). vvslov's Hourglass is the rebuilt time car, the Aeon One.
ROSTER_SLUGS = {'hourglass': 'aeon'}


def read_roster(out):
    """The private vehicle repository's roster: [(section title, set, vehicle, facts, in game, picture URL)]."""
    roster = []
    if not os.environ.get('VEHICLES_TOKEN'):
        return roster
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
            slug = (packs.get(v['name']) or (None, None))[1] or ROSTER_SLUGS.get(v.get('key'))
            roster.append((title, vset, v, f, v['name'] in in_game, picture, slug))
    return roster


HANDOFF_NAME_COLS = ('name', 'vehicle', 'car', 'bike', 'boat', 'truck', 'model', 'aircraft', 'helicopter')


def read_handoffs(out):
    """vvslov's hand-overs in the vehicle repository (originals/, listed in originals/MANIFEST.tsv): each one's
    README table names its vehicles with a key, and pictures/ holds a render of each. Returns
    {name_key(full name): {'name', 'type', 'year', 'picture'}}, matched by exact name only."""
    found = {}
    if not os.environ.get('VEHICLES_TOKEN'):
        return found
    try:
        manifest = vehicles_api(f'contents/originals/MANIFEST.tsv?ref={VEHICLES_REF}', raw=True).decode('utf-8')
    except Exception as e:
        print(f'warning: no hand-over list ({e})')
        return found
    files = collections.defaultdict(dict)  # zip -> {file in zip: path in repo}
    seen_keys = {}
    for line in manifest.splitlines()[1:]:
        cols = line.split('\t')
        if len(cols) >= 7:
            files[cols[0]][cols[3]] = cols[6]
    for zipname, inzip in files.items():
        for readme in [f for f in inzip if f.count('/') == 1 and f.endswith('/README.md')]:
            folder = readme.split('/')[0]
            try:
                text = vehicles_api(f'contents/{inzip[readme]}?ref={VEHICLES_REF}', raw=True).decode('utf-8')
            except Exception:
                continue
            header = None
            for line in text.splitlines():
                if not line.startswith('|'):
                    header = None
                    continue
                cells = [c.strip() for c in line.strip().strip('|').split('|')]
                if header is None:
                    header = [c.lower() for c in cells]
                    continue
                if set(''.join(cells)) <= set('-: '):
                    continue
                name_col = next((i for i, h in enumerate(header) if h in HANDOFF_NAME_COLS), None)
                key = next((m.group(1) for c in cells for m in [re.fullmatch(r'`([a-z0-9_]+)`', c)] if m), None)
                if name_col is None or not key or name_col >= len(cells):
                    continue
                name = re.sub(r'[*`]', '', cells[name_col]).strip()
                name = re.sub(r'\s*\(--[^)]*\)', '', name).strip()  # "(--drive 119)": how to try it, not its name
                def col(want):  # the first column whose heading starts with `want` ("make", "make, year")
                    i = next((i for i, h in enumerate(header) if h.startswith(want)), None)
                    return cells[i] if i is not None and i < len(cells) else ''
                make_cell = col('make')
                make = make_cell.split(',')[0].strip()
                year = col('year') or make_cell
                pics = [f'{folder}/pictures/neon/{key}.jpg', f'{folder}/pictures/{key}_neon.jpg',
                        f'{folder}/pictures/{key}_hero.jpg', f'{folder}/pictures/{key}.jpg',
                        f'{folder}/pictures/{key}_first_look.jpg']
                pic = next((p for p in pics if p in inzip), None)
                words = re.findall(r'[a-z][a-z0-9]*', re.sub(r'\b(1[89]|20)\d\d\b', '', name.lower()))  # "05-goliath-beetle.jpg" for "Goliath Beetle"
                tails = [t for t in ('-'.join(words[-n:]) for n in (3, 2) if len(words) >= n) if len(t) >= 8]
                if not pic:  # "04-midge.jpg", "midge_closeups.jpg": any render of it, a whole view first
                    near = sorted((('closeup' in f) + ('cabin' in f or 'inside' in f), f) for f in inzip
                                  if f.startswith(f'{folder}/pictures/') and f.lower().endswith(('.jpg', '.png'))
                                  and (re.search(r'(^|[/_-])' + re.escape(key) + r'([_.-])', f.rsplit('/', 1)[-1])
                                       or any(t in f.rsplit('/', 1)[-1] for t in tails)))
                    pic = near[0][1] if near else None
                # The year sits in its own column, after the make ("Hartwin, 1988") or in the name ("Deathwatch,
                # 2004", "Marisol 27 (1962)").
                ym = re.search(r'\b(1[89]\d\d|20\d\d)\b', year) or re.search(r'(?:,\s*|\()(1[89]\d\d|20\d\d)\)?\s*$', name)
                name = re.sub(r'(,\s*(1[89]|20)\d\d|\s*\((1[89]|20)\d\d\))\s*$', '', name).strip()
                # vvslov's own aircraft maker is listed as Kestren Aerospace, like the Solstice.
                name = re.sub(r'^Vvslov Aircraft\b', 'Kestren Aerospace', name)
                full = f'{make} {name}' if make and not name.lower().startswith(make.lower()) else name
                info = {'name': name, 'full': full, 'type': col('type') or col('what it is'),
                        'year': ym.group(1) if ym else '', 'path': inzip.get(pic), 'zip': zipname, 'key': key}
                ident = (key, name_key(name))  # one vehicle, also when a fix or models zip lists it again
                if ident in seen_keys:
                    if info['path'] and not seen_keys[ident]['path']:
                        seen_keys[ident].update(path=info['path'], zip=zipname)
                    continue
                seen_keys[ident] = info
                HANDOFF_LIST.append(info)
                for n in {name, full}:
                    found.setdefault(name_key(n), info)
    # The Empyrea cruise ship's hand-over has no table: one ship.
    emp = [f for f in files.get('empyrea-handoff.zip', {}) if f.endswith('/pictures/empyrea_hero_day.jpg')]
    if emp:
        info = {'name': 'Empyrea', 'full': 'Empyrea', 'type': 'Cruise ship, 368 m, 20 decks', 'year': '',
                'path': files['empyrea-handoff.zip'][emp[0]], 'zip': 'empyrea-handoff.zip', 'key': 'empyrea'}
        HANDOFF_LIST.append(info)
        found.setdefault(name_key('Empyrea'), info)
    return found


HANDOFF_LIST = []  # every hand-over vehicle read_handoffs() found, once each, in the order of the manifest

# Hand-over vehicles vvslov dropped (12-25): the three helicopters that looked like planes, and the flying motorbike.
HANDOFF_DROPPED = {'lapwing', 'dotterel', 'wagtail', 'updraft'}

# Hand-over sets, by the zip's name, for the "Coming next" page: (heading, words in the zip name).
HANDOFF_GROUPS = [
    ('Airliners and airport vehicles', ('airport-set',)),
    ('Planes and jets', ('aircraft', 'planes')),
    ('Helicopters', ('helicopters',)),
    ('Boats and ships', ('boats-ships', 'empyrea')),
    ('Mixed set', ('any-kind',)),
    ('Military', ('military',)),
    ('RVs', ('rvs',)),
    ('Bikes and motorcycles', ('bikes', 'motorcycles')),
    ('Trucks and service vehicles', ('semis', 'trucks', 'city-service', 'redline-service')),
    ('Cars', ('true-to-life', 'luxury', 'special', 'redline-49', 'first-24')),
]


def handoff_group(info):
    """The "Coming next" heading of a hand-over vehicle (a helicopter in the first aircraft set goes with the
    helicopters)."""
    if 'helicopter' in (info.get('type') or '').lower():
        return 'Helicopters'
    z = info.get('zip', '')
    return next((g for g, words in HANDOFF_GROUPS if any(z.startswith(w) for w in words)), 'Other')


def plain_key(s):
    return re.sub(r'[^a-z0-9]', '', (s or '').lower())


def handoff_in_game(info, game_names, game_slugs):
    """Is a hand-over vehicle in the game? By its file key against the game's model ids (slugs), else by its full
    name (without notes in brackets: "Regent Sovereign (period)")."""
    key = plain_key(info['key'])
    for slug in game_slugs:
        p = plain_key(slug)
        if p == key or slug.endswith('-' + info['key'].replace('_', '-')) or (len(key) >= 5 and p.endswith(key)):
            return True
    full = name_key(re.sub(r'\s*\([^)]*\)', '', info['full']))
    if full in game_names or name_key(info['full']) in game_names:
        return True
    # A hand-over that names the model without its make ("La Reina 57" for the Corliss La Reina 57).
    own = name_key(re.sub(r'\s*\([^)]*\)', '', info['name']))
    return info['name'] == info['full'] and len(own.split()) >= 2 and any(n.endswith(' ' + own) for n in game_names)


def handoff_picture(out, info):
    """Copies a hand-over render into the wiki (smaller if Pillow is there) and returns its URL, or None."""
    if not info.get('path'):
        return None
    rel = f"vehicles/handovers/{re.sub(r'[^a-z0-9-]', '', info['zip'].lower().replace('.zip', ''))}/{info['key']}.jpg"
    dst = os.path.join(out, rel)
    if not os.path.exists(dst):
        try:
            data = vehicles_api(f"contents/{info['path']}?ref={VEHICLES_REF}", raw=True)
        except Exception as e:
            print(f"warning: no picture for {info['name']} ({e})")
            return None
        if not picture_ok(data):
            return None
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        try:
            import io
            from PIL import Image
            im = Image.open(io.BytesIO(data)).convert('RGB')
            im.thumbnail((480, 480))
            im.save(dst, 'JPEG', quality=82)  # a fresh file: no metadata carried over
        except Exception as e:
            print(f"warning: {info['name']}'s picture goes up full size (no thumbnail: {e})")
            with open(dst, 'wb') as fh:
                fh.write(data)
    return WIKI_RAW + rel


def game_vehicle_entry(g, r, picture, h=None):
    """One vehicle of the game's list (g), with the roster's facts (r) or a hand-over's (h) when they have it."""
    f = r[3] if r else {}
    year = str(g['year']) if g.get('year') else (f.get('year') or (h or {}).get('year') or '')
    head = f"**{g['name']}**" + (f' ({year})' if year and year not in g['name'] else '')
    make = g.get('make', '')
    lines = [head + (f' · make: {make}' if make and make.split()[0].lower() not in g['name'].lower() else '')]
    if r:
        kind = r[2]['type']
        if year:
            kind = re.sub(r'\s*\(' + re.escape(year) + r'\)\s*$', '', kind)
        lines.append(kind)
    elif h and h.get('type'):
        lines.append(h['type'][:1].upper() + h['type'][1:])
    elif g.get('detail') and g['kind'] != 'car':
        lines.append(g['detail'][:1].upper() + g['detail'][1:])
    nums = []
    size = f.get('size') if f.get('size') else ([g['length'], g['width'], g['height']] if g.get('height') else None)
    if size:
        nums.append('{:.2f} x {:.2f} x {:.2f} m (length x width x height)'.format(*size))
    elif g.get('length') and g.get('width'):
        nums.append('{:.2f} x {:.2f} m (length x width)'.format(g['length'], g['width']))
    elif g.get('length'):
        nums.append('{:.2f} m long'.format(g['length']))
    if g.get('span'):
        nums.append(f"{g['span']:.1f} m wingspan")
    if g.get('mass'):
        nums.append(f"{int(g['mass']):,} kg")
    if g.get('power_kw'):
        nums.append(f"{int(g['power_kw']):,} kW")
    if g.get('top_kmh'):
        nums.append(f"top speed {int(g['top_kmh'])} km/h")
    if nums:
        lines.append(' · '.join(nums))
    engine = f.get('engine') or (f"{g['cylinders']} cylinders" if g.get('kind') == 'car' and g.get('cylinders', 0) > 1 else '')
    drive = (f.get('drive') or '').split(';')[0].strip()
    if engine or drive:
        lines.append(' · '.join(x for x in (engine, drive) if x))
    works = list(f.get('works') or [])
    if f.get('lights'):
        works.append(f"{f['lights']} lamps")
    extra = [x for x in g.get('features', []) if x not in works]
    if works or f.get('moving'):
        lines.append('What works: ' + (', '.join(works) if works else 'moving pieces') +
                     (f" ({f['moving']} moving pieces)" if f.get('moving') else ''))
    if extra:
        lines.append(', '.join(extra)[:1].upper() + ', '.join(extra)[1:])
    pic = f'<img src="{picture}" width="300" alt="{g["name"]}">' if picture else ''
    return f"| {pic} | {'<br>'.join(x.replace('|', '/') for x in lines)} |"


def write_vehicle_pages(out):
    """Vehicle-Catalogue.md + one page per group of classes, from the game's own list. Returns how many."""
    try:
        game = load_game_list()
    except Exception as e:  # the roster pages still get built; the run says why
        print(f'::warning::could not read the game\'s vehicle list: {e}')
        game = None
    roster = read_roster(out)
    if not game:
        print('warning: no vehicle list from the game (the Linux CI job on main writes it); '
              'the pages list the roster instead')
        return write_roster_pages(out, roster, 'this build had no access to the vehicle roster' if not roster else '')
    by_name = collections.defaultdict(list)
    for r in roster:
        by_name[name_key(r[2]['name'])].append(r)

    def roster_entry(g):
        # Two models can share a name across eras ("Regent Sovereign" and "Regent Sovereign (1954)"): the year
        # in the roster's name picks one.
        cands = by_name.get(name_key(g['name']), [])
        year = str(g.get('year') or '')
        for r in cands:
            m = re.search(r'\((\d{4})\)', r[2]['name'])
            if (m.group(1) if m else '') == year:
                return r
        return cands[0] if len(cands) == 1 else None
    shots = readme_shot_pictures()
    handoffs = read_handoffs(out)
    game_slugs = set(game.get('hidden_slugs', []))
    for row in game['rows']:
        game_slugs.update(g['slug'] for g in row['vehicles'] if g.get('slug'))
    page_of = {}
    for page, _, _, classes in GAME_CLASS_PAGES:
        for c in classes:
            page_of[c] = page
    pages = {page: [] for page, *_ in GAME_CLASS_PAGES}
    seen, skipped = set(), []
    for row in game['rows']:
        for g in row['vehicles']:
            r = roster_entry(g)
            h = handoffs.get(name_key(g['name']))
            picture = r[5] if r else None
            if not picture and h:  # vvslov's own render from its hand-over
                picture = handoff_picture(out, h)
            if not picture:  # a README shot that names it
                best = [(len(g['name']), url) for cap, url in shots.items() if g['name'].lower() in cap.lower()]
                picture = max(best)[1] if best else None
            entry = game_vehicle_entry(g, r, picture, h)
            if REAL_NAMES.search(re.sub(r'<img[^>]*>', '', entry)):
                skipped.append(g['name'])
                continue
            seen.add(name_key(g['name']))
            pages[page_of.get(row['class'], 'Catalogue-Special')].append((row['class'], entry))
    for name in skipped:
        print(f'::warning::{name} left off the wiki: its facts would name a real make or model')
    secret = {name_key(n) for n in game.get('hidden', [])}
    # Coming next: finished models whose pack the game doesn't have (matched by the model's id, so a vehicle with
    # another name in the game isn't listed); a model never packed for the game counts unless its name is there.
    coming = [r for r in roster if (r[6] not in game_slugs if r[6] else
                                    name_key(r[2]['name']) not in seen and name_key(r[2]['name']) not in secret)]
    # ...and every vehicle vvslov handed over that the game doesn't have yet, from the hand-overs themselves (the
    # roster only lists what was converted): by its file key against the game's ids, else its full name.
    game_names = seen | secret | {name_key(re.sub(r'\s*\([^)]*\)', '', g['name']))
                                  for row in game['rows'] for g in row['vehicles']}
    game_names |= {name_key(r[2]['name']) for r in roster if r[6] and r[6] in game_slugs}
    coming_handoffs = [h for h in HANDOFF_LIST if h['key'] not in HANDOFF_DROPPED
                       and not handoff_in_game(h, game_names, game_slugs)]
    handoff_names = {name_key(h['full']) for h in HANDOFF_LIST}
    coming = [r for r in coming if name_key(r[2]['name']) not in handoff_names]
    n_coming = write_coming_page(out, coming, coming_handoffs)
    print(f"vehicles: {sum(len(r['vehicles']) for r in game['rows'])} in the game, {n_coming} coming next "
          f"({len(HANDOFF_LIST)} hand-over vehicles read, {len(HANDOFF_LIST) - len(coming_handoffs)} of them in the "
          "game or dropped)")
    hidden = sorted(set(n for n in game.get('hidden', []) if not n.endswith(' Reserved')))
    print(f"kept off on purpose (hidden in the game): {len(hidden)}: {', '.join(hidden)}")
    counts = []
    for page, title, blurb, classes in GAME_CLASS_PAGES:
        rows = pages[page]
        counts.append((page, title, len(rows), blurb))
        lines = [f'# {title}', '', f'{blurb} Part of the [[Vehicle Catalogue|Vehicle-Catalogue]].', '',
                 f'{len(rows)} vehicles in the game.' if rows else '_None in the game yet._', '']
        for cls in dict.fromkeys(c for c, _ in rows):
            group = [e for c, e in rows if c == cls]
            lines += [f'## {cls} ({len(group)})', '']
            # The whole row in the showroom, drawn by the README shots job (tools/readme/shots/41-showroom-rows.txt).
            row_shot = 'showroom-' + '-'.join(re.findall(r'[a-z0-9]+', cls.lower()))
            if os.path.exists(os.path.join(REPO, 'docs', 'screenshots', 'latest', row_shot + '.jpg')):
                lines += [f'![The {cls.lower()} row in the vehicle showroom]({RAW}docs/screenshots/latest/{row_shot}.jpg)', '']
            lines += ['| | |', '|---|---|'] + group + ['']
        lines += ['---', catalogue_note("from the game's own vehicle list"), '']
        with open(os.path.join(out, page + '.md'), 'w', encoding='utf-8') as fh:
            fh.write('\n'.join(lines))
    total = sum(c[2] for c in counts)
    lines = ['# Vehicle Catalogue', '',
             f"Every vehicle in the game: {total} of them. The list comes from the game itself (the same list the "
             "dev menu's vehicle showroom is laid out from), written by the CI build on every change to `main`, "
             "so a vehicle is here as soon as it is in the game. Each has its picture where there is one, the "
             "facts and what works on it. How the cars drive and break: [[Vehicles]].", '',
             '| Page | Vehicles |', '|---|---|']
    lines += [f'| [[{title}|{page}]] | {n} |' for page, title, n, _ in counts]
    lines += [f'| **All** | **{total}** |', '']
    if n_coming:
        lines += ['## Coming next', '',
                  f'{n_coming} more finished vehicles that vvslov has handed over and the game doesn\'t have yet: '
                  'planes, helicopters, ships, trucks, cars and more, each with its picture, on '
                  '[[Coming next|Catalogue-Coming-Next]].', '']
    lines += ['## Adding a vehicle', '',
              'Add it to the game\'s catalogue (`carCatalogue()`, `bikeCatalogue()`, `boatCatalogue()` or `aircraftCatalogue()`) as usual: '
              'the next build of `main` puts it here, on the page of its class. A new class goes in '
              '`GAME_CLASS_PAGES` in `tools/wiki/build_wiki.py` (until then it is listed under Special). Its picture '
              'is its thumbnail render in the vehicle repository, or a README shot whose caption names it. The pages '
              'never name the real cars a model was sized from.', '',
              '---', catalogue_note("from the game's own vehicle list"), '']
    with open(os.path.join(out, 'Vehicle-Catalogue.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines))
    return total


def write_coming_page(out, roster_coming, handoffs):
    """Catalogue-Coming-Next.md: finished vehicles the game doesn't have yet, by kind, with vvslov's renders.
    Returns how many."""
    groups = collections.defaultdict(list)
    skipped = []
    for h in handoffs:
        pic = handoff_picture(out, h)
        year = f" ({h['year']})" if h.get('year') and h['year'] not in h['full'] else ''
        kind = re.sub(r'\bjeeps?\b', 'four-by-four', (h.get('type') or '').strip(), flags=re.I)
        entry = (f'| {f"""<img src="{pic}" width="300" alt="{h["full"]}">""" if pic else ""} | '
                 f"**{h['full']}**{year}" + (f'<br>{kind[:1].upper() + kind[1:]}' if kind else '') + ' |')
        if REAL_NAMES.search(re.sub(r'<img[^>]*>', '', entry)):
            skipped.append(h['full'])
            continue
        groups[handoff_group(h)].append((h['full'], entry))
    for r in roster_coming:
        entry = vehicle_entry(r[2], r[3], False, r[5])
        if REAL_NAMES.search(re.sub(r'<img[^>]*>', '', entry)):
            skipped.append(r[2]['name'])
            continue
        groups['Other finished models'].append((r[2]['name'], entry))
    for name in skipped:
        print(f'::warning::{name} left off "Coming next": its facts would name a real make or model')
    order = [g for g, _ in HANDOFF_GROUPS] + ['Other', 'Other finished models']
    total = sum(len(v) for v in groups.values())
    lines = ['# Coming next', '',
             f'{total} finished vehicles that vvslov has handed over and the game doesn\'t have yet, each with its '
             'render from the hand-over. Once one is in the game it moves to its class page in the '
             '[[Vehicle Catalogue|Vehicle-Catalogue]] by itself.', '']
    for g in sorted(groups, key=lambda g: order.index(g) if g in order else len(order)):
        rows = sorted(groups[g])
        lines += [f'## {g} ({len(rows)})', '', '| | |', '|---|---|'] + [e for _, e in rows] + ['']
    lines += ['---', catalogue_note("from vvslov's hand-overs and the game's own vehicle list"), '']
    with open(os.path.join(out, 'Catalogue-Coming-Next.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines))
    return total


def write_roster_pages(out, roster, reason):
    """Vehicle-Catalogue.md + one page per class. Returns the number of vehicles listed."""
    """The pages from the roster alone (no game list): the old way, kept as the fallback."""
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
    for page, title, blurb, _ in GAME_CLASS_PAGES:  # pages only the game's list fills
        if not os.path.exists(os.path.join(out, page + '.md')):
            with open(os.path.join(out, page + '.md'), 'w', encoding='utf-8') as fh:
                fh.write(f'# {title}\n\n{blurb} Part of the [[Vehicle Catalogue|Vehicle-Catalogue]].\n\n'
                         '_Filled in from the game\'s own vehicle list, which this build didn\'t have._\n')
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
