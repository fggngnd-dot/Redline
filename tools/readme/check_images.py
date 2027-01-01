#!/usr/bin/env python3
"""Checks that every picture on Redline's GitHub pages is Redline's own.

The README and docs only show frames the game draws (or renders of our own
Blender/procedural work). Never a frame of vvslov's reference footage, a shot
from another game, a photo we have no rights to, or an AI-generated image.

  1. Pictures shown by README.md, docs/*.md and the wiki's source
     (docs/wiki/*.md) live in docs/screenshots/ (no
     pictures pulled in from other sites).
  2. docs/screenshots/latest/*.jpg are drawn by the README shots job: each
     carries its "Redline engine render" stamp and is named by a shot list.
  3. Every other picture in docs/screenshots/ is declared, with where it came
     from, in docs/screenshots/PROVENANCE.txt, and is byte-for-byte the file
     that was declared (a changed picture has to be declared again).
  4. No picture carries the metadata AI image tools write (C2PA source type
     "trained algorithmic media", Stable Diffusion/ComfyUI parameters, DALL-E,
     Midjourney, Firefly...).
  5. No file name says it's reference material (gta, rockstar, footage,
     reference).

Run: python3 tools/readme/check_images.py   (exit status 1 on any problem)
"""
import glob
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import shots  # noqa: E402

SHOTS_DIR = os.path.join(REPO, 'docs', 'screenshots')
PROVENANCE = os.path.join(SHOTS_DIR, 'PROVENANCE.txt')
IMAGE_EXT = ('.jpg', '.jpeg', '.png', '.webp', '.gif', '.bmp')
AI_MARKERS = [m.encode() for m in (
    # (A C2PA manifest by itself isn't one: file tools stamp pictures they pass
    # along. What C2PA says about generated pictures is the digital source type.)
    'trainedalgorithmicmedia', 'compositewithtrainedalgorithmicmedia', 'stable diffusion', 'stable-diffusion', 'sd-webui', 'automatic1111', 'comfyui', 'invokeai',
    'novelai', 'midjourney', 'dall-e', 'dall\xb7e', 'openai', 'gpt-image', 'adobe firefly', 'leonardo.ai',
    'ideogram', 'flux.1', 'negative prompt', 'sampler: ', 'cfg scale')]
BAD_NAME = re.compile(r'gta|rockstar|footage|reference|\bref\b', re.I)
REF_RE = re.compile(r'!\[[^\]]*\]\(([^)\s]+)|<img[^>]*\bsrc="([^"]+)"', re.I)


def rel(p):
    return os.path.relpath(p, REPO).replace(os.sep, '/')


def sha256(p):
    return hashlib.sha256(open(p, 'rb').read()).hexdigest()


def main():
    problems = []
    # 1. What the pages show.
    pages = ([os.path.join(REPO, 'README.md')] + sorted(glob.glob(os.path.join(REPO, 'docs', '*.md'))) +
             sorted(glob.glob(os.path.join(REPO, 'docs', 'wiki', '*.md'))))  # the wiki's source (tools/wiki)
    for page in pages:
        text = open(page, encoding='utf-8').read()
        for m in REF_RE.finditer(text):
            src = (m.group(1) or m.group(2)).split('#')[0]
            if not src.lower().endswith(IMAGE_EXT):
                continue
            if re.match(r'^[a-z]+:', src):
                problems.append(f'{rel(page)}: shows a picture from outside the repo: {src}')
                continue
            path = os.path.normpath(os.path.join(os.path.dirname(page), src))
            if not path.startswith(SHOTS_DIR + os.sep):
                problems.append(f'{rel(page)}: pictures go in docs/screenshots/, not {src}')
            elif not os.path.exists(path):
                problems.append(f'{rel(page)}: missing picture {src}')

    # 2-5. Every picture in docs/screenshots.
    declared = {}
    if os.path.exists(PROVENANCE):
        for n, line in enumerate(open(PROVENANCE, encoding='utf-8'), 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = [p.strip() for p in line.split('|')]
            if len(parts) != 3 or not re.match(r'^[0-9a-f]{64}$', parts[1]) or not parts[2]:
                problems.append(f'docs/screenshots/PROVENANCE.txt:{n}: expected "path | sha256 | where it came from"')
                continue
            declared[parts[0]] = parts[1]
    names = {s['name'] for s in shots.shots()}
    for path in sorted(glob.glob(os.path.join(SHOTS_DIR, '**', '*'), recursive=True)):
        if not path.lower().endswith(IMAGE_EXT):
            continue
        r = rel(path)
        data = open(path, 'rb').read()
        low = data.lower()
        for marker in AI_MARKERS:
            if marker in low:
                problems.append(f'{r}: carries AI image tool metadata ("{marker.decode()}"); not allowed')
                break
        if BAD_NAME.search(os.path.basename(path)):
            problems.append(f'{r}: the name says reference material; only our own renders go here')
        if os.path.dirname(path) == os.path.join(SHOTS_DIR, 'latest'):
            if shots.STAMP not in data[:4096]:
                problems.append(f'{r}: not drawn by the README shots job (no render stamp)')
            if os.path.splitext(os.path.basename(path))[0] not in names:
                problems.append(f'{r}: no shot list names it (tools/readme/shots/*.txt)')
            continue
        key = r[len('docs/screenshots/'):]
        if key not in declared:
            problems.append(f'{r}: not declared in docs/screenshots/PROVENANCE.txt (say what drew it)')
        elif declared[key] != sha256(path):
            problems.append(f'{r}: changed since it was declared; update its line in PROVENANCE.txt')
    for key in declared:
        if not os.path.exists(os.path.join(SHOTS_DIR, key)):
            problems.append(f'docs/screenshots/PROVENANCE.txt: {key} is declared but not there')

    for p in problems:
        print('::error::' + p if os.environ.get('GITHUB_ACTIONS') else p)
    if problems:
        print(f'{len(problems)} problem(s). See docs/README-SHOTS.md.')
        return 1
    print('README pictures: all ours.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
