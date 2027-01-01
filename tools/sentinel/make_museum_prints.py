#!/usr/bin/env python3
"""Makes the pictures in Sentinel Tower's Skydeck museum from the game's own renders.

The museum's printed walls, the panorama behind the photo stage and the photo in
each SHY TOWN letter are frames RedlineSandbox draws of Shy Town (no outside
photos, no generated images). This script draws those frames and cuts them into
three small sheets the game paints onto the exhibits per vertex
(game/src/buildings/SentinelBase.cpp):

  assets/textures/sentinel/panorama.jpg  the city from 430 m (photo stage)
  assets/textures/sentinel/letters.jpg   seven portrait photos, one per letter
  assets/textures/sentinel/prints.jpg    eight landscape prints for the walls
  assets/textures/sentinel/sky.jpg       a summer sky (the sky panel behind the letters)
  assets/textures/sentinel/down.jpg      the city straight down (the photo stage's floor)
  assets/textures/sentinel/lounge.jpg    a wide view east over the Loop from 190 m, in two
                                         halves (top row = west half), for the Wacker lounge
Each sheet is square (the size of a texture layer); pictures are stretched into it and the
game's UVs stretch them back.

Run from the repository root after building RedlineSandbox (Linux: needs
xvfb-run; Windows: drop the xvfb part):
  python3 tools/sentinel/make_museum_prints.py out/build/unix-release/bin
The renders vary a little run to run (clouds, traffic): commit the results.
"""
import os
import subprocess
import sys

from PIL import Image, ImageEnhance, ImageFilter

SHOTS = {  # name: RedlineSandbox arguments (cameras: x y z yaw pitch)
    'pano': '--no-lens --fly-at 2 --hour 12.5 --camera 380 430 -600 70 -14',
    'pano2': '--no-lens --fly-at 2 --hour 12.5 --camera 380 430 -600 70 -22',  # steeper: the city below
    'sky': '--no-lens --fly-at 2 --hour 12.5 --camera 400 250 -500 230 42',    # a summer sky, looking up
    'down': '--no-lens --fly-at 2 --hour 12.5 --camera 650 380 -620 0 -89',    # straight down over the Loop
    's': '--time 0 --no-lens --camera -150 180 230 35 8',          # Sentinel over the Loop
    'h': '--time 1 --no-lens --camera 1350 25 -850 -82 6',         # the river at golden hour
    'y': '--time 0 --no-lens --camera 2050 45 -620 -68 -6',        # Navel Pier from the lake
    't': '--hour 12.5 --no-lens --camera 1012 3.5 -530 -61 -12',   # a street at noon
    'o': '--time 3 --no-lens --camera 2100 95 -500 -83 3',         # the skyline at night
    'w': '--time 0 --no-lens --camera 1550 130 300 -16 -19',       # the museum campus
    'n': '--time 3 --no-lens --camera 1500 250 0 -55 -8',          # downtown at night, from the air
    # The lounge print: two frames side by side, turned by one frame's width (51 degrees across
    # at 30 down), from 190 m over the tower's shoulder, near enough that the Loop is drawn in full.
    'lounge_l': '--no-lens --hour 15 --clouds 0.35 --player-at 480 -560 90 --camera 440 190 -560 64.5 -9 --camera-fov 30',
    'lounge_r': '--no-lens --hour 15 --clouds 0.35 --player-at 480 -560 90 --camera 440 190 -560 115.5 -9 --camera-fov 30',
}
SHEET = 2048  # the game's texture layers are square (2048 by default): each sheet fills one


def render(bindir, name, args, out):
    bmp = os.path.join(out, name + '.bmp')
    cmd = ['./RedlineSandbox', '--skip-menu', '--mute', '--noradio', '--fresh', '--novsync',
           '--frames', '10', '--screenshot-at', '8', bmp] + args.split()
    if sys.platform != 'win32':
        cmd = ['xvfb-run', '-a', '-s', '-screen 0 1600x900x24'] + cmd
    subprocess.run(cmd, cwd=bindir, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return Image.open(bmp).convert('RGB')


def crop(im, cx, cy, w_frac, aspect):
    """A crop centred at (cx, cy) (fractions of the frame), w_frac of its width, w/h = aspect."""
    W, H = im.size
    w = int(W * w_frac)
    h = int(w / aspect)
    x0 = max(0, min(W - w, int(cx * W - w / 2)))
    y0 = max(0, min(H - h, int(cy * H - h / 2)))
    return im.crop((x0, y0, x0 + w, y0 + h))


def main():
    bindir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'out/build/unix-release/bin')
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    work = os.path.join(repo, 'out', 'museum_prints')
    os.makedirs(work, exist_ok=True)
    dest = os.path.join(repo, 'assets', 'textures', 'sentinel')
    os.makedirs(dest, exist_ok=True)
    only = sys.argv[2] if len(sys.argv) > 2 else None  # e.g. "lounge": only that sheet
    im = {k: render(bindir, k, a, work) for k, a in SHOTS.items() if not only or k.startswith(only)}

    # Printed film is a little brighter and richer than the frame on screen.
    def film(img):
        return ImageEnhance.Brightness(ImageEnhance.Color(img).enhance(1.25)).enhance(1.08)

    # The lounge print (6 m by 1.6 m): each half a 15 : 8 band of its frame, a 2048 by 1024 row.
    if 'lounge_l' in im:
        sheet = Image.new('RGB', (SHEET, SHEET))
        for row, k in enumerate(('lounge_l', 'lounge_r')):
            half = ImageEnhance.Contrast(im[k].filter(ImageFilter.UnsharpMask(1.5, 60, 2))).enhance(1.1)
            sheet.paste(film(crop(half, 0.5, 0.5, 1.0, 15 / 8)).resize((SHEET, SHEET // 2), Image.LANCZOS), (0, row * (SHEET // 2)))
        sheet.save(os.path.join(dest, 'lounge.jpg'), quality=92)
    if only:
        print('wrote', dest)
        return

    # The sky panel: the summer sky looking up, clear of the tower in the frame (2 : 1).
    film(crop(im['sky'], 0.33, 0.45, 0.66, 2.0)).resize((SHEET, SHEET), Image.LANCZOS).save(os.path.join(dest, 'sky.jpg'), quality=90)

    # The panorama: that sky over the city from 430 m, joined where the haze of the horizon
    # was (a 2 : 1 picture, stretched to the square sheet; the game maps it back).
    W, H = 2048, 1024
    pano = Image.new('RGB', (W, H))
    sky = crop(im['sky'], 0.33, 0.4, 0.66, 2048 / 520).resize((W, 520), Image.LANCZOS)
    city = crop(im['pano2'], 0.5, 0.55, 1.0, 2048 / 860).resize((W, 860), Image.LANCZOS)
    # Crisper and with more contrast than the hazy frame, so the printed city reads close up.
    city = ImageEnhance.Contrast(city.filter(ImageFilter.UnsharpMask(2, 80, 2))).enhance(1.18)
    city = ImageEnhance.Brightness(city).enhance(0.9)
    pano.paste(city, (0, H - 860))
    # The sky fades out over the city's hazy horizon (rows 200 to 470).
    mask = Image.linear_gradient('L').resize((W, 520)).point(lambda v: 255 if v < 98 else max(0, 255 - (v - 98) * 255 // 132))
    pano.paste(sky, (0, 0), mask)
    # A deep summer blue overhead, paling toward the lake's horizon (as a real panorama print).
    deep = Image.new('RGB', (W, 520), (34, 92, 190))
    pano.paste(deep, (0, 0), Image.linear_gradient('L').resize((W, 520)).point(lambda v: max(0, 150 - v * 150 // 255)))
    film(pano).resize((SHEET, SHEET), Image.LANCZOS).save(os.path.join(dest, 'panorama.jpg'), quality=90)

    # The photo stage's floor: the city straight down from over the tower (square).
    film(crop(im['down'], 0.5, 0.5, 0.5625, 1.0)).resize((SHEET, SHEET), Image.LANCZOS).save(os.path.join(dest, 'down.jpg'), quality=90)

    # One portrait photo per letter, S H Y T O W N (3 : 4), side by side.
    # (The T gets the city straight down: a bright frame, so its thin crossbar still reads.)
    shotFor = {'t': 'down'}
    picks = {'s': (0.36, 0.5), 'h': (0.42, 0.5), 'y': (0.75, 0.55), 't': (0.5, 0.5),
             'o': (0.6, 0.6), 'w': (0.45, 0.6), 'n': (0.6, 0.55)}
    cw = SHEET // 7
    sheet = Image.new('RGB', (SHEET, SHEET))
    for i, k in enumerate('shytown'):
        cx, cy = picks[k]
        sheet.paste(film(crop(im[shotFor.get(k, k)], cx, cy, 0.34, 0.75)).resize((cw, SHEET), Image.LANCZOS), (i * cw, 0))
    sheet.save(os.path.join(dest, 'letters.jpg'), quality=90)

    # Eight landscape prints for the gallery walls (3 : 2), four across, two down.
    prints = [('pano', 0.3, 0.6), ('s', 0.5, 0.45), ('h', 0.5, 0.45), ('y', 0.5, 0.5),
              ('o', 0.5, 0.6), ('w', 0.5, 0.55), ('n', 0.5, 0.55), ('pano', 0.7, 0.62)]
    sheet = Image.new('RGB', (SHEET, SHEET))
    for i, (k, cx, cy) in enumerate(prints):
        sheet.paste(film(crop(im[k], cx, cy, 0.6, 1.5)).resize((SHEET // 4, SHEET // 2), Image.LANCZOS),
                    ((i % 4) * (SHEET // 4), (i // 4) * (SHEET // 2)))
    sheet.save(os.path.join(dest, 'prints.jpg'), quality=90)
    print('wrote', dest)


if __name__ == '__main__':
    main()
