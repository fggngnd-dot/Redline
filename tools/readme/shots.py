#!/usr/bin/env python3
"""The README shot lists (tools/readme/shots/*.txt): reading them, stamping the
drawn pictures, and writing the hero + gallery at the top of README.md.

Shot list format (one file per area, so threads don't trip over each other):

    @section Shy Town by night        <- heading for the shots below it
    name | caption | RedlineSandbox arguments | options

options (comma separated, optional):
    hero      the big picture at the very top of the README (one only)
    hidden    drawn every day but not put in the gallery: a section further
              down README.md shows it (docs/screenshots/latest/NAME.jpg)
    at=N      take the picture at frame N instead of 6 (for scenes that need
              time to play out: crashes, collapses, fights)
    time      draw it with the time travel game (RedlineTimeTravel) instead

Files are read in name order (00-hero.txt, 10-city.txt, ...).

    shots.py list [--shard K/N]      print name|caption|args|options|section
    shots.py stamp IN OUT NAME SHA   copy a JPEG, marking it as a Redline render
    shots.py readme                  rewrite the hero + gallery in README.md
    shots.py prune                   delete pictures no shot list names any more
"""
import datetime
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LATEST = os.path.join(REPO, 'docs', 'screenshots', 'latest')
# Written into every picture the job draws (a JPEG comment). check_images.py
# insists on it for everything in docs/screenshots/latest.
STAMP = b'Redline engine render'
NAME_RE = re.compile(r'^[a-z0-9][a-z0-9-]*$')


def shots():
    """Every shot, in order: dicts with name, caption, args, options, section, file."""
    result, seen = [], {}
    for path in sorted(glob.glob(os.path.join(HERE, 'shots', '*.txt'))):
        section = ''
        for n, raw in enumerate(open(path, encoding='utf-8'), 1):
            line = raw.strip()
            if not line or line.startswith('#'):
                continue
            where = f'{os.path.relpath(path, REPO)}:{n}'
            if line.startswith('@section'):
                section = line[len('@section'):].strip()
                continue
            parts = [p.strip() for p in line.split('|')]
            if len(parts) < 3 or len(parts) > 4:
                sys.exit(f'{where}: expected "name | caption | args [| options]"')
            name, caption, args = parts[:3]
            options = [o.strip() for o in (parts[3] if len(parts) == 4 else '').split(',') if o.strip()]
            if not NAME_RE.match(name):
                sys.exit(f'{where}: shot name "{name}" must be lower-case letters, digits and dashes')
            if name in seen:
                sys.exit(f'{where}: shot "{name}" is already in {seen[name]}')
            for o in options:
                if o not in ('hero', 'hidden', 'time') and not re.match(r'^at=\d+$', o):
                    sys.exit(f'{where}: unknown option "{o}"')
            if '|' in caption or '"' in caption or '<' in caption:
                sys.exit(f'{where}: no | " or < in captions')
            seen[name] = where
            result.append(dict(name=name, caption=caption, args=args, options=options,
                               section=section, file=where))
    heroes = [s for s in result if 'hero' in s['options']]
    if len(heroes) > 1:
        sys.exit('more than one hero shot: ' + ', '.join(s['file'] for s in heroes))
    return result


def cmd_list(argv):
    k, n = 0, 1
    if len(argv) == 2 and argv[0] == '--shard':
        k, n = (int(x) for x in argv[1].split('/'))
    # Every N-th shot, starting at the K-th.
    for i, s in enumerate(shots()):
        if i % n == k:
            print('|'.join([s['name'], s['caption'], s['args'], ','.join(s['options']), s['section']]))


def cmd_stamp(src, dst, name, sha):
    data = open(src, 'rb').read()
    if data[:2] != b'\xff\xd8':
        sys.exit(f'{src}: not a JPEG')
    text = STAMP + f': {name}, main@{sha}'.encode()
    segment = b'\xff\xfe' + (len(text) + 2).to_bytes(2, 'big') + text
    open(dst, 'wb').write(data[:2] + segment + data[2:])


def cmd_prune():
    names = {s['name'] for s in shots()}
    for path in glob.glob(os.path.join(LATEST, '*.jpg')):
        if os.path.splitext(os.path.basename(path))[0] not in names:
            print('no longer on any shot list:', os.path.relpath(path, REPO))
            os.remove(path)


def put_block(text, key, body, after_title):
    """Replace what's between <!-- KEY:start ...--> and <!-- KEY:end --> (adding them if missing)."""
    start = f'<!-- {key}:start (written by tools/readme/render_shots.sh) -->'
    end = f'<!-- {key}:end -->'
    block = start + '\n' + body + '\n' + end
    a, b = text.find(f'<!-- {key}:start'), text.find(end)
    if a >= 0 and b > a:
        return text[:a] + block + text[b + len(end):]
    if after_title:  # right under the "# Redline" line
        i = text.find('\n') + 1
        return text[:i] + '\n' + block + '\n' + text[i:]
    # after the first paragraph that follows the hero
    h = text.find('<!-- hero:end -->')
    i = text.find('\n\n', text.find('\n\n', h + 1) + 2) if h >= 0 else text.find('\n') + 1
    return text[:i] + '\n\n' + block + text[i:]


def cmd_readme():
    all_shots = shots()
    have = lambda s: os.path.exists(os.path.join(LATEST, s['name'] + '.jpg'))
    hero = next((s for s in all_shots if 'hero' in s['options'] and have(s)), None)
    shown = [s for s in all_shots if have(s) and 'hero' not in s['options'] and 'hidden' not in s['options']]

    def cell(s):
        return (f'<td width="50%"><img src="docs/screenshots/latest/{s["name"]}.jpg" alt="{s["caption"]}">'
                f'<br><sub>{s["caption"]}</sub></td>')

    hero_html = ''
    if hero:
        hero_html = (f'<p align="center"><img src="docs/screenshots/latest/{hero["name"]}.jpg" width="100%" '
                     f'alt="{hero["caption"]}"><br><sub>{hero["caption"]}</sub></p>')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%d')
    parts = ['## How it looks now',
             f'Drawn on {stamp} by the README shots job from the latest `main` (Linux, software OpenGL), '
             'redrawn every day. Every picture is a frame the game draws itself. To add one, see '
             '[docs/README-SHOTS.md](docs/README-SHOTS.md).']
    sections, order = {}, []
    for s in shown:
        if s['section'] not in sections:
            sections[s['section']] = []
            order.append(s['section'])
        sections[s['section']].append(s)
    for title in order:
        cells = [cell(s) for s in sections[title]]
        table = '<table>\n' + '\n'.join('<tr>' + ''.join(cells[i:i + 2]) + '</tr>'
                                        for i in range(0, len(cells), 2)) + '\n</table>'
        parts.append((f'### {title}\n\n' if title else '') + table)
    p = os.path.join(REPO, 'README.md')
    s = open(p, encoding='utf-8').read()
    # The hero sits right under the title; the gallery under the introduction.
    s = put_block(s, 'hero', hero_html, after_title=True)
    s = put_block(s, 'latest-shots', '\n\n'.join(parts), after_title=False)
    open(p, 'w', encoding='utf-8').write(s)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd, rest = sys.argv[1], sys.argv[2:]
    if cmd == 'list':
        cmd_list(rest)
    elif cmd == 'stamp' and len(rest) == 4:
        cmd_stamp(*rest)
    elif cmd == 'readme':
        cmd_readme()
    elif cmd == 'prune':
        cmd_prune()
    else:
        sys.exit(__doc__)
