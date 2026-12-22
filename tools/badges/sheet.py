"""Contact sheet: every make's badge through its eras, with its lettering, as one HTML page
(and a PNG of it, drawn by headless Chromium through tools/badges/shoot.js).

Run: python3 tools/badges/sheet.py OUT_DIR [--group car|work|other|all] [--only slug,slug]
"""
import argparse
import html
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import makes as M  # noqa: E402
import svg as S  # noqa: E402
from badge import era_of  # noqa: E402

ERA_NAME = {'classic': 'pre-war', 'chrome': '50s-60s', 'plastic': '70s-80s', 'jewel': '90s-00s', 'flat': 'today'}


def card(m):
    cells = []
    for y in m.eras():
        try:
            s = S.badge_svg(m.badge(y), size=118)
        except Exception as e:  # keep the sheet going; show the error in the cell
            s = '<div class="err">%s</div>' % html.escape(repr(e))
        cells.append('<div class="cell">%s<div class="era">%s</div></div>' % (s, ERA_NAME[era_of(max(y, m.founded))]))
    wm = S.shape_svg(m.wordmark(year=2024), colour='#d9dce1', size=26)
    fam = ', '.join(m.families)
    return ('<div class="card"><div class="head"><div class="name">%s</div><div class="meta">%s, %d &middot; %s</div>'
            '<div class="fam">%s</div></div><div class="row">%s</div><div class="wm">%s</div></div>'
            % (html.escape(m.name), html.escape(m.country), m.founded, html.escape(m.known), html.escape(fam),
               ''.join(cells), wm))


PAGE = """<!doctype html><html><head><meta charset="utf-8"><style>
body{margin:0;background:#1b1d21;font-family:Helvetica,Arial,sans-serif;color:#e6e6e6;padding:28px}
h1{font-weight:600;font-size:26px;margin:0 0 4px} .sub{color:#9aa0a8;font-size:14px;margin-bottom:22px}
.grid{display:grid;grid-template-columns:repeat(%d,1fr);gap:16px}
.card{background:#24272c;border-radius:10px;padding:12px 14px}
.name{font-size:18px;font-weight:700}.meta{font-size:12px;color:#9aa0a8}.fam{font-size:11px;color:#7d848c;margin-top:2px}
.row{display:flex;gap:6px;align-items:flex-end;margin-top:8px;flex-wrap:wrap}.cell{text-align:center;background:#2d3137;border-radius:8px;padding:6px 4px 3px}
.cell svg{display:block;margin:auto;height:118px;width:auto;max-width:118px}
.era{font-size:10px;color:#8b9199;margin-top:2px}.wm{margin-top:8px}.wm svg{max-width:100%%}
.err{width:118px;height:118px;font-size:9px;color:#f66;overflow:hidden}
</style></head><body><h1>%s</h1><div class="sub">%s</div><div class="grid">%s</div></body></html>"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--group', default='car')
    ap.add_argument('--only', default='')
    ap.add_argument('--cols', type=int, default=3)
    ap.add_argument('--title', default='Redline makes: badges by era')
    ap.add_argument('--png', action='store_true')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    only = [s for s in a.only.split(',') if s]
    ms = [m for m in M.MAKES.values() if (a.group == 'all' or m.group == a.group) and (not only or m.slug in only)]
    page = PAGE % (a.cols, html.escape(a.title),
                   'Drawn in code (tools/badges). One mark per make, restyled for each era it was on sale. '
                   'Lettering: SIL Open Font License faces, turned into outlines.',
                   ''.join(card(m) for m in ms))
    name = 'sheet-%s' % a.group
    p = os.path.join(a.out, name + '.html')
    with open(p, 'w') as f:
        f.write(page)
    print(p)
    if a.png:
        js = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'shoot.js')
        subprocess.check_call(['node', js, p, os.path.join(a.out, name + '.png')])


if __name__ == '__main__':
    main()
