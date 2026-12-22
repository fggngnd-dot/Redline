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
    summary = f'{len(pages)} hand-written pages, {n_flags} flags, {n_checks} check programs'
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
