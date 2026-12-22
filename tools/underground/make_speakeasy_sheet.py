#!/usr/bin/env python3
"""Makes the speakeasy's picture sheet (assets/textures/underground/speakeasy.jpg).

Two kinds of picture share one square sheet (one texture layer):

  * The three mirrors' reflections: the game's own renders of Kelly's Tap's
    speakeasy (RedlineSandbox, from each mirror's place, looking out into the
    room), flipped, softened and silvered, so a mirror shows the room behind
    you as old glass does: fixed, a little blurred, dark at the edges.
  * The three oil paintings on the west wall: painted here in code, stroke by
    stroke (a few thousand brush dabs following the forms), then varnished
    (yellowed, craquelure, the canvas weave). Our own pictures: no photos,
    no generated images.

Layout (v from the top, the game's UVs in game/src/underground/UndergroundCity.cpp):
  rows 0..256     the gilt mirror over the piano      (u 0..1)
  rows 256..512   the long mirror on the north wall   (u 0..1)
  rows 512..768   the back bar's mirror               (u 0..1)
  rows 768..1408  the lake at dusk (u 0..0.5), the steamer by the breakwater (u 0.5..1)
  rows 1408..2048 the bowl of fruit (u 0..0.5)

Run from the repository root after building RedlineSandbox (Linux: needs
xvfb-run; Windows: drop the xvfb part), then commit the result:
  python3 tools/underground/make_speakeasy_sheet.py out/build/unix-release/bin
With --paintings-only it keeps the mirrors already in the sheet and repaints the rest.
"""
import math
import os
import random
import subprocess
import sys

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

SHEET = 2048
# Speakeasy cameras (x y z yaw pitch), each at a mirror's face looking into the room.
# The aspect is the glass's own (width / height): the crop keeps it, the sheet stretches it.
MIRRORS = {
    'gilt': ('--camera -198.1 -1.0 -25.85 90 -4', 1.54 / 0.42),
    'north': ('--camera -194.1 -1.1 -24.3 0 -4', 2.86 / 0.51),
    'back': ('--camera -191.9 -0.85 -29.4 180 -9', 8.0 / 0.85),
}


def render(bindir, name, args, out):
    bmp = os.path.join(out, name + '.bmp')
    cmd = ['./RedlineSandbox', '--skip-menu', '--mute', '--noradio', '--fresh', '--novsync', '--frames', '10',
           '--screenshot-at', '8', bmp, '--time', '0', '--no-lens', '--ug-at', 'speakeasy'] + args.split()
    if sys.platform != 'win32':
        cmd = ['xvfb-run', '-a', '-s', '-screen 0 1600x900x24'] + cmd
    subprocess.run(cmd, cwd=bindir, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return Image.open(bmp).convert('RGB')


def silvered(im, w, h, aspect, seed):
    """A mirror's view: the frame flipped left to right, softened, the silver going at the edges."""
    rnd = random.Random(seed)
    W, H = im.size
    ch = min(H, int(W / aspect))
    cw = min(W, int(ch * aspect))
    y0, x0 = int(H * 0.5 - ch * 0.5), int(W * 0.5 - cw * 0.5)
    im = im.crop((x0, y0, x0 + cw, y0 + ch)).transpose(Image.FLIP_LEFT_RIGHT).resize((w, h), Image.LANCZOS)
    im = im.filter(ImageFilter.GaussianBlur(2.2))
    im = ImageEnhance.Color(im).enhance(0.8)
    im = ImageEnhance.Brightness(im).enhance(0.9)
    # Old glass: a faint grey-green cast, darker toward the edges, foxed spots where the silver lifted.
    tint = Image.new('RGB', (w, h), (214, 222, 212))
    im = ImageChops.multiply(im, tint)
    edge = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(edge)
    for i in range(40):
        a = int(255 * (1 - i / 40) ** 2)
        d.rectangle((i, i * h // w * 4 // 4, w - 1 - i, h - 1 - i * h // w * 4 // 4), outline=a)
    edge = edge.filter(ImageFilter.GaussianBlur(6))
    for _ in range(140):
        x = rnd.random() * w
        y = rnd.random() * h
        near = min(x, w - x, y * w / h, (h - y) * w / h) / w
        if rnd.random() > 0.15 + 2.0 * (0.25 - min(near, 0.25)):
            continue
        r = rnd.uniform(1.5, 7.0)
        d.ellipse((x - r, y - r * 0.8, x + r, y + r * 0.8), fill=rnd.randint(90, 200))
    edge = edge.filter(ImageFilter.GaussianBlur(1.2))
    dark = Image.new('RGB', (w, h), (22, 22, 20))
    return Image.composite(dark, im, edge)


# ---- The paintings -------------------------------------------------------------------------------

def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def underpainting(scene, w, h, rnd):
    """The composition, blocked in flat (the brushwork goes on over it)."""
    im = Image.new('RGB', (w, h))
    d = ImageDraw.Draw(im)
    if scene == 0:  # the lake at dusk: banded sky, the far shore, the sun's path, a sailboat
        sky = [(30, 33, 62), (66, 52, 78), (134, 78, 72), (200, 124, 66)]
        horizon = int(h * 0.55)
        for y in range(horizon):
            t = y / horizon * (len(sky) - 1)
            k = min(int(t), len(sky) - 2)
            d.line((0, y, w, y), fill=lerp(sky[k], sky[k + 1], t - k))
        d.ellipse((w * 0.6 - 40, horizon - 70, w * 0.6 + 40, horizon + 10), fill=(244, 186, 98))
        for x in range(0, w, 6):  # the far shore's trees, ragged
            top = horizon - 10 - rnd.randint(0, 34) * (0.5 + 0.5 * math.sin(x * 0.01))
            d.line((x, top, x, horizon + 6), fill=(22, 22, 28), width=7)
        for y in range(horizon, h):
            t = (y - horizon) / (h - horizon)
            d.line((0, y, w, y), fill=lerp((54, 48, 70), (26, 28, 44), t))
        for y in range(horizon + 6, h, 3):  # the sun's path on the water
            t = (y - horizon) / (h - horizon)
            half = 30 + 90 * t
            d.line((w * 0.6 - half * rnd.uniform(0.3, 1), y, w * 0.6 + half * rnd.uniform(0.3, 1), y), fill=lerp((236, 160, 84), (120, 72, 56), t))
        bx, by = w * 0.3, h * 0.8
        d.polygon([(bx - 70, by), (bx + 60, by), (bx + 40, by + 18), (bx - 55, by + 18)], fill=(16, 14, 14))
        d.line((bx, by, bx, by - 190), fill=(16, 14, 14), width=5)
        d.polygon([(bx + 4, by - 180), (bx + 4, by - 10), (bx + 80, by - 14)], fill=(214, 196, 160))
        d.polygon([(bx - 4, by - 160), (bx - 4, by - 14), (bx - 56, by - 16)], fill=(190, 170, 140))
    elif scene == 1:  # a steamer passing the breakwater light, smoke trailing, a grey chop
        for y in range(h):
            t = y / h
            if t < 0.45:
                c = lerp((150, 162, 170), (176, 174, 156), t / 0.45)
            elif t < 0.62:
                c = lerp((168, 164, 144), (120, 130, 128), (t - 0.45) / 0.17)
            else:
                c = lerp((62, 82, 86), (40, 56, 62), (t - 0.62) / 0.38)
            d.line((0, y, w, y), fill=c)
        sea = int(h * 0.62)
        d.rectangle((0, sea - 22, int(w * 0.45), sea + 8), fill=(86, 78, 70))  # the breakwater
        d.rectangle((int(w * 0.08), sea - 150, int(w * 0.12), sea - 22), fill=(212, 206, 190))  # its light
        d.rectangle((int(w * 0.075), sea - 172, int(w * 0.125), sea - 150), fill=(128, 34, 24))
        hx0, hx1 = int(w * 0.5), int(w * 0.92)
        d.polygon([(hx0, sea - 40), (hx1, sea - 40), (hx1 - 20, sea + 6), (hx0 + 12, sea + 6)], fill=(26, 24, 24))
        d.rectangle((int(w * 0.56), sea - 80, int(w * 0.86), sea - 40), fill=(220, 214, 198))
        d.rectangle((int(w * 0.66), sea - 160, int(w * 0.71), sea - 80), fill=(46, 36, 30))
        d.rectangle((int(w * 0.66), sea - 150, int(w * 0.71), sea - 138), fill=(160, 52, 26))
        for k in range(7):  # the smoke
            cx, cy, r = w * (0.64 - 0.07 * k), sea - 190 - 22 * k, 34 + 12 * k
            g = 96 + 10 * k
            d.ellipse((cx - r * 1.4, cy - r, cx + r * 1.4, cy + r), fill=(g, g, g + 4))
    else:  # still life: a bowl of fruit on a dark table, a pear beside it
        d.rectangle((0, 0, w, h), fill=(32, 26, 22))
        for y in range(int(h * 0.68), h):
            d.line((0, y, w, y), fill=lerp((86, 52, 30), (52, 30, 18), (y - h * 0.68) / (h * 0.32)))
        bx, by = w * 0.48, h * 0.66
        d.ellipse((bx - w * 0.3, by - h * 0.09, bx + w * 0.3, by + h * 0.09), fill=(170, 164, 140))
        fruit = [(150, 30, 20), (196, 136, 34), (108, 128, 40), (170, 84, 22), (92, 32, 64), (160, 40, 24)]
        for k in range(6):
            fx = bx - w * 0.2 + w * 0.08 * k + rnd.uniform(-8, 8)
            fy = by - h * 0.1 - (h * 0.06 if k % 2 else 0)
            r = w * 0.075
            c = fruit[k]
            d.ellipse((fx - r, fy - r, fx + r, fy + r), fill=tuple(v * 55 // 100 for v in c))  # the shadow side
            d.ellipse((fx - r * 0.95, fy - r, fx + r * 0.75, fy + r * 0.8), fill=c)
            d.ellipse((fx - r * 0.55, fy - r * 0.7, fx - r * 0.1, fy - r * 0.3), fill=tuple(min(255, v + 70) for v in c))  # the window's light
        px, py = w * 0.84, h * 0.74
        d.ellipse((px - w * 0.06, py - h * 0.05, px + w * 0.06, py + h * 0.05), fill=(178, 166, 64))
        d.ellipse((px - w * 0.1, py - h * 0.04, px - w * 0.02, py + h * 0.03), fill=(178, 166, 64))
    return im


def brushwork(base, rnd, strokes, size):
    """Paints the underpainting over in dabs: each takes the colour under it (a little off), lies
    along the forms (across the gradient), and has a lighter ridge where the paint built up."""
    w, h = base.size
    out = base.filter(ImageFilter.GaussianBlur(3))
    lum = base.convert('L').filter(ImageFilter.GaussianBlur(5))
    px, lp = base.load(), lum.load()
    d = ImageDraw.Draw(out)
    for i in range(strokes):
        x, y = rnd.randrange(2, w - 2), rnd.randrange(2, h - 2)
        gx = lp[min(x + 2, w - 1), y] - lp[max(x - 2, 0), y]
        gy = lp[x, min(y + 2, h - 1)] - lp[x, max(y - 2, 0)]
        ang = math.atan2(gy, gx) + math.pi / 2 if abs(gx) + abs(gy) > 3 else rnd.uniform(-0.25, 0.25)
        ln = rnd.uniform(0.6, 1.4) * size * (1.6 if abs(gx) + abs(gy) <= 3 else 1.0)
        wd = max(2, int(rnd.uniform(0.25, 0.45) * size))
        c = px[x, y]
        j = rnd.uniform(-14, 14)
        c = tuple(max(0, min(255, int(v + j + rnd.uniform(-6, 6)))) for v in c)
        dx, dy = math.cos(ang) * ln * 0.5, math.sin(ang) * ln * 0.5
        d.line((x - dx, y - dy, x + dx, y + dy), fill=c, width=wd)
        if i % 3 == 0:  # the ridge of the stroke catching the light
            hi = tuple(min(255, int(v * 1.12 + 6)) for v in c)
            d.line((x - dx * 0.8 - 1, y - dy * 0.8 - 1, x + dx * 0.8 - 1, y + dy * 0.8 - 1), fill=hi, width=max(1, wd // 3))
    return out


def varnished(im, rnd):
    """Old varnish: yellowed and darkened, a canvas weave, fine craquelure."""
    w, h = im.size
    im = ImageChops.multiply(im, Image.new('RGB', (w, h), (240, 222, 180)))
    weave = Image.new('L', (w, h), 255)
    d = ImageDraw.Draw(weave)
    for x in range(0, w, 4):
        d.line((x, 0, x, h), fill=236)
    for y in range(0, h, 4):
        d.line((0, y, w, y), fill=240)
    im = ImageChops.multiply(im, Image.merge('RGB', (weave, weave, weave)))
    crack = Image.new('L', (w, h), 255)
    d = ImageDraw.Draw(crack)
    for _ in range(320):
        x, y = rnd.uniform(0, w), rnd.uniform(0, h)
        a = rnd.uniform(0, math.tau)
        for _ in range(rnd.randint(2, 5)):
            nx, ny = x + math.cos(a) * rnd.uniform(6, 22), y + math.sin(a) * rnd.uniform(6, 22)
            d.line((x, y, nx, ny), fill=rnd.randint(196, 228), width=1)
            x, y, a = nx, ny, a + rnd.uniform(-1.2, 1.2)
    im = ImageChops.multiply(im, Image.merge('RGB', (crack, crack, crack)))
    # Darker at the edges, where the frame's rebate kept it from the light (and the cleaner's rag).
    vig = Image.radial_gradient('L').resize((w, h)).point(lambda v: 255 - max(0, v - 120) // 2)
    return ImageChops.multiply(im, Image.merge('RGB', (vig, vig, vig)))


def painting(scene, w, h, seed):
    rnd = random.Random(seed)
    big = underpainting(scene, w * 2, h * 2, rnd)
    big = brushwork(big, rnd, 26000, 26)
    big = brushwork(big, rnd, 9000, 12)  # the detail, in smaller strokes
    return varnished(big.resize((w, h), Image.LANCZOS), rnd)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    only = '--paintings-only' in sys.argv
    bindir = os.path.abspath(args[0] if args else 'out/build/unix-release/bin')
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    dest = os.path.join(repo, 'assets', 'textures', 'underground')
    os.makedirs(dest, exist_ok=True)
    path = os.path.join(dest, 'speakeasy.jpg')
    sheet = Image.open(path).convert('RGB') if only and os.path.exists(path) else Image.new('RGB', (SHEET, SHEET))
    if not only:
        work = os.path.join(repo, 'out', 'speakeasy_sheet')
        os.makedirs(work, exist_ok=True)
        for i, (k, (a, aspect)) in enumerate(MIRRORS.items()):
            sheet.paste(silvered(render(bindir, k, a, work), SHEET, 256, aspect, i + 7), (0, 256 * i))
    # Painted at the pictures' own shapes, then fitted to their cells (the game's UVs undo it).
    for k, (scene, pw, ph, cell) in enumerate([(0, 1100, 600, (0, 768)), (1, 900, 600, (1024, 768)), (2, 500, 640, (0, 1408))]):
        sheet.paste(painting(scene, pw, ph, 31 + k).resize((1024, 640), Image.LANCZOS), cell)
    sheet.save(path, quality=90)
    print('wrote', path)


if __name__ == '__main__':
    main()
