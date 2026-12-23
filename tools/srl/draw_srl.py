#!/usr/bin/env python3
"""Draws a streaming request list (.srl, engine/include/redline/StreamRequests.h)
as a map seen from above, the way the study in the research doc "How Rockstar
cuts across the map instantly" shows Rockstar's: where the camera goes, what
each shot looks at, and what the streamer was asked to load for it.

    RedlineSandbox --menu title --frames 30 --srl-out title.srl
    python tools/srl/draw_srl.py title.srl title-srl.png [--shots DIR]

The overview shows every chunk layer the list asks for (darker = more
detailed), the camera's path in each shot (a colour per shot), its view cone
at the start of each shot, and dashed lines for the cuts. With --shots DIR it
also writes one picture per shot, zoomed to that shot's needs, with its name
underneath (like the study's lower panel).

Needs Pillow (pip install pillow).
"""

import argparse
import colorsys
import math
import os
import shlex
import sys

from PIL import Image, ImageDraw, ImageFont


def read_srl(path):
    seq = {"name": "", "chunk": 0.0, "origin": (0.0, 0.0), "lods": [], "extra": [], "shots": []}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = shlex.split(line)
            kind = parts[0]
            if kind == "name":
                seq["name"] = parts[1]
            elif kind == "streamer":
                seq["chunk"] = float(parts[1])
                seq["origin"] = (float(parts[2]), float(parts[3]))
                target = None
                for w in parts[4:]:
                    if w in ("fade", "margin"):
                        target = None
                        continue
                    if w == "lods":
                        target = seq["lods"]
                    elif w == "extra":
                        target = seq["extra"]
                    elif target is not None:
                        target.append(float(w))
            elif kind == "shot":
                seq["shots"].append({"name": parts[1], "start": float(parts[2]), "end": float(parts[3]),
                                     "card": parts[4] == "card", "cams": [], "needs": []})
            elif kind == "cam":
                v = [float(x) for x in parts[1:]]
                seq["shots"][-1]["cams"].append({"t": v[0], "pos": (v[1], v[2], v[3]), "fwd": (v[4], v[5], v[6]), "fov": v[7]})
            elif kind == "need":
                layer, t = int(parts[1]), float(parts[2])
                for pair in parts[3:]:
                    x, z = pair.split(",")
                    seq["shots"][-1]["needs"].append((int(x), int(z), layer, t))
    return seq


def shot_colour(i, n):
    r, g, b = colorsys.hsv_to_rgb((i * 0.618034) % 1.0, 0.75, 1.0)
    return (int(r * 255), int(g * 255), int(b * 255))


def font(size):
    for name in ("DejaVuSans-Bold.ttf", "arialbd.ttf", "Arial Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()


class View:
    """World X/Z -> picture pixels (north, -Z, up)."""

    def __init__(self, xmin, zmin, xmax, zmax, width):
        pad = 0.04 * max(xmax - xmin, zmax - zmin)
        self.x0, self.z0 = xmin - pad, zmin - pad
        span = max(xmax - xmin, zmax - zmin) + 2 * pad
        self.scale = width / span
        self.w = width
        self.h = int(math.ceil((zmax - zmin + 2 * pad) * self.scale))

    def px(self, x, z):
        return ((x - self.x0) * self.scale, (z - self.z0) * self.scale)


def draw(seq, shots, out_path, width, title=None):
    chunk = seq["chunk"]
    ox, oz = seq["origin"]
    needs = [n for s in shots for n in s["needs"]]
    cams = [c for s in shots for c in s["cams"]]
    xs = [ox + n[0] * chunk for n in needs] + [ox + (n[0] + 1) * chunk for n in needs] + [c["pos"][0] for c in cams]
    zs = [oz + n[1] * chunk for n in needs] + [oz + (n[1] + 1) * chunk for n in needs] + [c["pos"][2] for c in cams]
    if not xs:
        return
    v = View(min(xs), min(zs), max(xs), max(zs), width)
    img = Image.new("RGB", (v.w, v.h + 40), (22, 26, 34))
    d = ImageDraw.Draw(img, "RGBA")

    # What's asked for: the finest level asked for in each chunk, darker = more detailed.
    lods = max(1, len(seq["lods"]))
    finest = {}
    for x, z, layer, _ in needs:
        if layer < lods:
            finest[(x, z)] = min(finest.get((x, z), 99), layer)
    for (x, z), layer in finest.items():
        a = v.px(ox + x * chunk, oz + z * chunk)
        b = v.px(ox + (x + 1) * chunk, oz + (z + 1) * chunk)
        shade = 70 + int(110 * layer / max(1, lods - 1))
        d.rectangle([a, b], fill=(shade, shade + 8, shade + 22, 255), outline=(30, 34, 44, 255))

    # Cuts: dashed lines from the end of one shot to the start of the next.
    last = None
    for s in shots:
        if not s["cams"]:
            continue
        if last is not None:
            a, b = v.px(*last), v.px(s["cams"][0]["pos"][0], s["cams"][0]["pos"][2])
            length = math.hypot(b[0] - a[0], b[1] - a[1])
            steps = max(1, int(length / 10))
            for k in range(0, steps, 2):
                p = (a[0] + (b[0] - a[0]) * k / steps, a[1] + (b[1] - a[1]) * k / steps)
                q = (a[0] + (b[0] - a[0]) * (k + 1) / steps, a[1] + (b[1] - a[1]) * (k + 1) / steps)
                d.line([p, q], fill=(255, 255, 255, 110), width=1)
        last = (s["cams"][-1]["pos"][0], s["cams"][-1]["pos"][2])

    label = font(max(11, width // 110))
    for i, s in enumerate(shots):
        if s["card"] or not s["cams"]:
            continue
        col = shot_colour(seq["shots"].index(s), len(seq["shots"]))
        # View cone at the start of the shot, out 600 m.
        c0 = s["cams"][0]
        fx, fz = c0["fwd"][0], c0["fwd"][2]
        flat = math.hypot(fx, fz)
        if flat > 1e-3:
            yaw = math.atan2(fz, fx)
            half = math.radians(c0["fov"]) * 0.5 * 16 / 9 * 0.9
            reach = 600.0
            pts = [v.px(c0["pos"][0], c0["pos"][2])]
            for k in range(9):
                a = yaw - half + 2 * half * k / 8
                pts.append(v.px(c0["pos"][0] + math.cos(a) * reach, c0["pos"][2] + math.sin(a) * reach))
            d.polygon(pts, fill=col + (60,), outline=col + (200,))
        # The path.
        path = [v.px(c["pos"][0], c["pos"][2]) for c in s["cams"]]
        if len(path) > 1:
            d.line(path, fill=col + (255,), width=3)
        p = path[0]
        d.ellipse([p[0] - 5, p[1] - 5, p[0] + 5, p[1] + 5], fill=(255, 70, 90, 255), outline=(255, 255, 255, 255))
        d.text((p[0] + 8, p[1] - 8), s["name"], font=label, fill=(255, 255, 255, 230), stroke_width=2, stroke_fill=(0, 0, 0, 200))

    caption = title or seq["name"]
    layers = len({(n[0], n[1], n[2]) for n in needs})
    d.text((12, v.h + 10), f"{caption}   ·   {layers} chunk layers asked for", font=font(16), fill=(230, 232, 240))
    img.save(out_path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("srl")
    ap.add_argument("out")
    ap.add_argument("--width", type=int, default=1800)
    ap.add_argument("--shots", help="also write one picture per shot into this folder")
    a = ap.parse_args()
    seq = read_srl(a.srl)
    if not seq["shots"]:
        sys.exit("no shots in " + a.srl)
    draw(seq, seq["shots"], a.out, a.width)
    print(f"{a.out}: {len(seq['shots'])} shots")
    if a.shots:
        os.makedirs(a.shots, exist_ok=True)
        for i, s in enumerate(seq["shots"]):
            if s["card"]:
                continue
            safe = "".join(ch if ch.isalnum() else "-" for ch in s["name"]).strip("-").lower()
            draw(seq, [s], os.path.join(a.shots, f"{i:02d}-{safe}.png"), 900, s["name"])


if __name__ == "__main__":
    main()
