"""Renders a baked Mantaflow fire (bake_fire.py, .uni cache) into the game's
looping flipbook: a ray march from the side through the flame and soot grids.

    python3 tools/fire/render_flipbook.py CACHE_DIR NAME OUT_DIR [--loop-start N] [--preview]

Writes OUT_DIR/fire_NAME_color.png (RGB: the flame's light, sRGB, scaled so
the brightest frame reaches 1; smoke draws nothing), fire_NAME_mask.png
(R: opacity of flame + smoke, G: how much of that is flame, B: soot),
fire_NAME_motion.png (RG: where each pixel moves by the next frame, 0.5 =
still, +-0.5 = +-MOTION_RANGE of a frame's width/height; B makes it a unit
vector, as the game loads it as a normal map) and a preview strip.
The atlas is 8 x 4 frames of 256 x 512 (2048 x 2048), frame 0 top left.
The loop's last FADE frames are crossfaded into the frames before its start,
so frame 31 runs into frame 0 without a jump. Needs numpy, OpenCV, Pillow.
"""
import gzip, os, sys, json
import numpy as np
import cv2
from PIL import Image

LOOP, FADE = 32, 12
COLS, ROWS = 8, 4
FW, FH = 256, 512
MOTION_RANGE = 0.08  # a frame moves at most 8% of its size per frame
# How much of the domain each frame shows (from the ground up, centred), so the
# fire fills the frame: the game's card for NAME is CROP x the domain wide
# (fx::fireSimWidth in game/src/fx/FireFlipbooks.cpp).
CROP = {'engine': 0.9, 'licks': 0.8, 'small': 0.8, 'wisps': 0.8, 'plume': 0.8}


def read_uni(path):
    b = gzip.open(path).read()
    dx, dy, dz, gtype, etype, bpe = np.frombuffer(b[4:28], dtype=np.int32)
    n = int(dx) * int(dy) * int(dz) * int(bpe) // 4
    a = np.frombuffer(b[len(b) - n * 4:], dtype=np.float32)
    comps = int(bpe) // 4
    return a.reshape(int(dz), int(dy), int(dx), comps) if comps > 1 else a.reshape(int(dz), int(dy), int(dx))


def ramp(t):
    # Flame colour by how far it has burned: deep red edges, orange body,
    # yellow-white core (matches what car-fire photos show).
    keys = np.array([0.0, 0.08, 0.3, 0.6, 1.0])
    cols = np.array([[0, 0, 0], [0.32, 0.035, 0.008], [1.0, 0.26, 0.03], [1.0, 0.58, 0.16], [1.0, 0.93, 0.78]])
    t = np.clip(t, 0, 1)
    return np.stack([np.interp(t, keys, cols[:, c]) for c in range(3)], axis=-1)


def render_smoke(cache, fr, kd, crop=1.0):
    """A smoke column (bake_fire.py 'plume'): soot only. Returns (light, alpha, 0): light is
    the average light of the smoke seen along each ray, as three shares the game colours
    itself: R the sun from above (the column's own shadow inside it), G the sky (light from
    every side, softer), B the fire's glow from below (bright at the foot, gone up inside)."""
    dens = np.maximum(read_uni(os.path.join(cache, 'data', 'density_%04d.uni' % fr)), 0)
    nz, ny, nx = dens.shape
    sig = kd * dens / 80.0  # optical depth per cell (per domain width / 80, as the flames)
    att = np.exp(-sig)
    # Light reaching each cell from straight above (z = top) and from below (z = 0).
    above = np.cumsum(sig[::-1], axis=0)[::-1] - sig
    below = np.cumsum(sig, axis=0) - sig
    t_sun = np.exp(-above * 0.8)
    t_fire = np.exp(-below * 0.6)
    # The sky: from above and from the sides, so soft; a blurred share of the sun's path, and a floor.
    t_sky = 0.3 + 0.7 * cv2.GaussianBlur(np.exp(-above * 0.35).reshape(nz, ny * nx).astype(np.float32), (0, 0), 3).reshape(nz, ny, nx)
    T = np.cumprod(np.concatenate([np.ones((nz, 1, nx)), att[:, :-1, :]], axis=1), axis=1)
    w = (1 - att) * T
    alpha = w.sum(axis=1)
    light = np.stack([(w * t_sun).sum(axis=1), (w * t_sky).sum(axis=1), (w * t_fire).sum(axis=1)], axis=-1)
    light = light / np.maximum(alpha, 1e-4)[..., None]
    light, alpha = light[::-1], alpha[::-1]
    if crop < 1.0:
        h, wd = int(round(nz * crop)), int(round(nx * crop))
        x0 = (nx - wd) // 2
        light, alpha = light[nz - h:, x0:x0 + wd], alpha[nz - h:, x0:x0 + wd]
    light = cv2.GaussianBlur(light.astype(np.float32), (0, 0), 0.9)
    alpha = cv2.GaussianBlur(alpha.astype(np.float32), (0, 0), 0.9)
    return light.astype(np.float32), alpha.astype(np.float32), np.zeros_like(alpha, np.float32)


def render(cache, fr, kd, kf, ke, crop=1.0):
    noise = os.path.join(cache, 'noise')
    src = noise if os.path.exists(os.path.join(noise, 'density_noise_%04d.uni' % fr)) else os.path.join(cache, 'data')
    suf = '_noise' if src == noise else ''
    dens = read_uni(os.path.join(src, 'density%s_%04d.uni' % (suf, fr)))
    flame = read_uni(os.path.join(src, 'flame%s_%04d.uni' % (suf, fr)))
    nz, ny, nx = dens.shape
    dy = 1.0 / nx  # cell size as a share of the domain width (optical depths below are per domain width)
    sig = (kd * np.maximum(dens, 0) + kf * np.maximum(flame, 0)) * dy * nx / 80.0
    # Flame glows only where it really burns (the faint edge of the flame field
    # stays dark), from dull red at its cool edge to yellow-white in its core.
    t = np.clip((flame - 0.2) / 0.7, 0, 1)
    t = t * t * (3 - 2 * t)
    emis = ramp(t * 0.8) * (ke * t ** 2.0)[..., None] * dy * nx / 80.0
    # March from the camera (y = 0 side) into the domain.
    att = np.exp(-sig)
    T = np.cumprod(np.concatenate([np.ones((nz, 1, nx)), att[:, :-1, :]], axis=1), axis=1)
    color = (emis * T[..., None]).sum(axis=1)
    alpha = 1.0 - T[:, -1, :] * att[:, -1, :]
    fl = ((1 - att) * T * (kf * flame / np.maximum(kd * dens + kf * flame, 1e-6))).sum(axis=1)
    # Images are drawn top row first; the grid's z = 0 is the ground.
    color, alpha, fl = color[::-1], alpha[::-1], fl[::-1]
    if crop < 1.0:
        h, w = int(round(nz * crop)), int(round(nx * crop))
        x0 = (nx - w) // 2
        color, alpha, fl = color[nz - h:, x0:x0 + w], alpha[nz - h:, x0:x0 + w], fl[nz - h:, x0:x0 + w]
    # A cell's worth of blur: the solver's single-cell speckle reads as grit, not flame.
    color = cv2.GaussianBlur(color.astype(np.float32), (0, 0), 0.7)
    alpha = cv2.GaussianBlur(alpha.astype(np.float32), (0, 0), 0.7)
    fl = cv2.GaussianBlur(fl.astype(np.float32), (0, 0), 0.7)
    return color.astype(np.float32), alpha.astype(np.float32), fl.astype(np.float32)


def main():
    cache, name, out = sys.argv[1], sys.argv[2], sys.argv[3]
    preview = '--preview' in sys.argv
    start = int(sys.argv[sys.argv.index('--loop-start') + 1]) if '--loop-start' in sys.argv else None
    os.makedirs(out, exist_ok=True)
    kd, kf, ke = 20.0, 3.0, 40.0
    smoke = '--smoke' in sys.argv
    if smoke:
        kd = 80.0  # (thick soot: the column's core goes opaque a metre or so in)
    draw = (lambda fr: render_smoke(cache, fr, kd, CROP.get(name, 1.0))) if smoke else \
        (lambda fr: render(cache, fr, kd, kf, ke, CROP.get(name, 1.0)))
    frames = sorted(int(f[-8:-4]) for f in os.listdir(os.path.join(cache, 'data')) if f.startswith('density_'))
    if start is None:
        start = frames[-1] - LOOP - 1
    if preview:
        c, a, f = draw(start + LOOP // 2)
        img = np.concatenate([np.clip(c, 0, 1) ** (1 / 2.2), np.repeat(a[..., None], 3, -1)], axis=1)
        Image.fromarray((img * 255).astype(np.uint8)).resize((img.shape[1] * 4, img.shape[0] * 4)).save(
            os.path.join(out, 'preview_%s.png' % name))
        return
    raw = {}
    for fr in range(start - FADE, start + LOOP + 1):
        c, a, f = draw(fr)
        raw[fr] = (cv2.resize(c, (FW, FH), interpolation=cv2.INTER_CUBIC).clip(0),
                   cv2.resize(a, (FW, FH), interpolation=cv2.INTER_CUBIC).clip(0, 1),
                   cv2.resize(f, (FW, FH), interpolation=cv2.INTER_CUBIC).clip(0, 1))
    # The loop: frames start .. start+LOOP-1, the last FADE eased into the ones before start.
    loop = []
    for i in range(LOOP + 1):
        j = i % LOOP
        c, a, f = raw[start + j]
        if j >= LOOP - FADE:
            w = (j - (LOOP - FADE) + 1) / (FADE + 1)
            w = w * w * (3 - 2 * w)
            c2, a2, f2 = raw[start + j - LOOP]
            c, a, f = c * (1 - w) + c2 * w, a * (1 - w) + a2 * w, f * (1 - w) + f2 * w
        loop.append((c, a, f))
    peak = 1.0 if smoke else max(np.percentile(c, 99.9) for c, _, _ in loop[:LOOP])
    color = np.zeros((ROWS * FH, COLS * FW, 3), np.float32)
    mask = np.zeros((ROWS * FH, COLS * FW, 3), np.float32)
    motion = np.full((ROWS * FH, COLS * FW, 3), 0.5, np.float32)
    motion[..., 2] = 1.0
    for i in range(LOOP):
        c, a, f = loop[i]
        cn, an, _ = loop[i + 1]
        # Where things move by the next frame (optical flow of the glow + cover).
        g0 = (np.clip(0.6 * a + 0.4 * np.clip(c.mean(-1) / peak, 0, 1), 0, 1) * 255).astype(np.uint8)
        g1 = (np.clip(0.6 * an + 0.4 * np.clip(cn.mean(-1) / peak, 0, 1), 0, 1) * 255).astype(np.uint8)
        flow = cv2.calcOpticalFlowFarneback(g0, g1, None, 0.5, 4, 21, 4, 7, 1.5, 0)
        flow[..., 0] /= FW
        flow[..., 1] /= FH
        r, k = divmod(i, COLS)
        ys, xs = slice(r * FH, (r + 1) * FH), slice(k * FW, (k + 1) * FW)
        # Fade everything out over the frame's last few pixels so mips and
        # filtering never bleed one frame into the next.
        edge = np.ones((FH, FW), np.float32)
        ramp_px = 6
        lin = np.clip(np.arange(FW) / ramp_px, 0, 1) * np.clip((FW - 1 - np.arange(FW)) / ramp_px, 0, 1)
        col = np.clip(np.arange(FH) / ramp_px, 0, 1) * np.clip((FH - 1 - np.arange(FH)) / ramp_px, 0, 1)
        edge = col[:, None] * lin[None, :]
        color[ys, xs] = np.clip(c / peak, 0, 1) * edge[..., None]
        mask[ys, xs, 0] = a * edge
        mask[ys, xs, 1] = np.clip(f / np.maximum(a, 1e-4), 0, 1) * (a > 0.003) * edge
        mask[ys, xs, 2] = np.clip(a - f, 0, 1) * edge
        if smoke:  # the light shares are averages, not light: no edge fade (the cover fades it)
            color[ys, xs] = np.clip(c, 0, 1)
        motion[ys, xs, 0] = 0.5 + np.clip(flow[..., 0] / MOTION_RANGE, -1, 1) * 0.5
        motion[ys, xs, 1] = 0.5 + np.clip(flow[..., 1] / MOTION_RANGE, -1, 1) * 0.5
        # Stored as a unit vector, like a normal map (the texture loader renormalises its mips).
        mx, my = motion[ys, xs, 0] * 2 - 1, motion[ys, xs, 1] * 2 - 1
        motion[ys, xs, 2] = 0.5 + 0.5 * np.sqrt(np.clip(1 - mx * mx - my * my, 0, 1))
    srgb = np.where(color <= 0.0031308, color * 12.92, 1.055 * np.power(color, 1 / 2.4) - 0.055)
    Image.fromarray((srgb * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, 'fire_%s_color.png' % name))
    Image.fromarray((mask * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, 'fire_%s_mask.png' % name))
    Image.fromarray((motion * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, 'fire_%s_motion.png' % name))
    json.dump({'name': name, 'frames': LOOP, 'cols': COLS, 'rows': ROWS, 'motion_range': MOTION_RANGE,
               'peak': float(peak), 'loop_start': start, 'crop': CROP.get(name, 1.0)}, open(os.path.join(out, 'fire_%s.json' % name), 'w'), indent=1)
    print('wrote', name, 'peak', peak)


if __name__ == '__main__':
    main()
