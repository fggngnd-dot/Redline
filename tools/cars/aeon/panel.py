"""The time panel: three date rows, keypad, travel log and the T-handle between the seats.

Laid out after the photos the player gave: three stepped metal boxes with red tape labels, a phone
keypad with a column of lamps, and a T-shaped lever on the console. Two things the film prop lacks
are added on purpose, because the design critique at scifiinterfaces.com is right about them:
a clear key and an AM/PM key. Every window is left dark for the game to draw in.
"""
from kit import *
from lower import DK, DK2, BLK, TI, ALU, STEEL, GOLD, CHR, WHT, RED, YEL, TIME

BOX = look(METAL, (.50, .51, .53), .46); BOX2 = look(METAL, (.30, .31, .33), .42); WIN = look(PLAIN, (.010, .010, .012)); BEZ = look(PLAIN, (.022, .022, .024))
TAPE = look(PLAIN, (.62, .035, .035)); TAPEK = look(PLAIN, (.028, .028, .030)); PAD = look(PLAIN, (.62, .60, .50)); KEY = look(PLAIN, (.80, .78, .70)); INK = look(PLAIN, (.03, .03, .035))
GRIP = look(PLAIN, (.040, .040, .043)); OFFW = look(PLAIN, (.88, .88, .86))
r4 = lambda v: [round(float(x), 5) for x in v]


def frame(n):
    n = unit(np.asarray(n, float)); r = unit(np.cross([0, 1., 0], n)); u = np.cross(n, r); B = np.stack([r, u, n], 1)
    if B[1, 1] < 0: B[:, 0] *= -1; B[:, 1] *= -1
    return B                                                   # right, up, out toward the driver


O1, B1 = np.array([0, .636, .596]), frame((.12, .42, -.90)); O2, B2 = np.array([0, .489, .562]), frame((.12, .62, -.78))
w1 = lambda x, y, z=0.: O1 + B1 @ np.array([x, y, z]); w2 = lambda x, y, z=0.: O2 + B2 @ np.array([x, y, z])
ROWS = (("destination", "DESTINATION TIME"), ("present", "PRESENT TIME"), ("departed", "LAST TIME DEPARTED"))
FIELDS = (("month", "MONTH", -.0870, 3), ("day", "DAY", -.0445, 2), ("year", "YEAR", .0045, 4), ("hour", "HOUR", .0615, 2), ("min", "MIN", .0995, 2))
PITCH, LIT_H, HALF = .0125, .0158, .1215
KEYS = {str(d): (-.0955 + ((d - 1) % 3) * .0180, .0350 - ((d - 1) // 3) * .0200) for d in range(1, 10)} | {"clear": (-.0955, -.0250), "0": (-.0775, -.0250), "enter": (-.0595, -.0250), "up": (-.0360, .0350), "down": (-.0360, .0150), "ampm": (-.0360, -.0250)}
LAMPS = (("ready", .0350, (.05, .30, .10)), ("fuel", .0150, (.36, .24, .04)), ("error", -.0050, (.34, .04, .03)))
LOG = (.0480, .0100, .1300, .0640)                             # centre x, y, lit width, lit height
KW, KH, KT = .0148, .0150, .0060                               # key cap, and how far it stands proud
LEVER = np.array([-.040, .3690, .255]); LEVER_DEG = 42.0; REST = -16.0


def window(p, w, B, x, y, W, H, z, fine):
    """A dark window in a raised bezel. Its face is at z; the game draws half a millimetre in front."""
    prism(p, fillet([(-W / 2 - .0034, -H / 2 - .0030), (W / 2 + .0034, -H / 2 - .0030), (W / 2 + .0034, H / 2 + .0030), (-W / 2 - .0034, H / 2 + .0030)], .0014, 3), w(x, y, z - .0040), B[:, 0], B[:, 1], .0040, WIN)
    if fine:
        o = np.array([(-1, -1), (1, -1), (1, 1), (-1, 1)], float); a, b = np.array([W / 2 + .0034, H / 2 + .0030]), np.array([W / 2 + .0022, H / 2 + .0019]); q = lambda s, h: np.array([w(x + k[0] * s[0], y + k[1] * s[1], h) for k in o])
        loft(p, np.stack([q(a, z - .003), q(a, z + .0011), q(b, z + .0011), q(b, z - .0002)]), BEZ, crease=20)


def tape(p, w, B, x, y, s, W, lk, z, size=.0046, H=.0066):
    """Embossed label tape: a thin strip with raised white letters."""
    box(p, w(x, y, z + .0003), (W / 2, H / 2, .0003), lk, B, .0002); text(p, s, size, w(x, y, z + .0007), B[:, 0], B[:, 1], OFFW, .0002)


def lens(p, c, n, r, col):
    lathe(p, [(r * 1.45, -.001), (r * 1.45, .0016), (r * 1.10, .0022), (r * 1.02, .0010)], c, n, CHR, 18); lathe(p, [(r, .0008), (r * .86, .0026), (r * .5, .0038), (0, .0042)], c, n, look(PLAIN, col), 16, 60)


def panel(fine=True):
    """Returns the fixed part, the keys and the lever as separate parts, and what the game needs to know."""
    p = Part("panel"); disp = []; out = {}
    # one folded steel bracket carries the three boxes; each steps toward the driver
    prism(p, fillet([(-.112, -.080), (.112, -.080), (.112, .072), (-.112, .072)], .006, 3), w1(0, 0, -.070), B1[:, 0], B1[:, 1], .058, BOX2, .002)
    for i, (nm, lb) in enumerate(ROWS):
        y, z = .0475 - i * .0480, -.004 + i * .0085; f = {}
        prism(p, fillet([(-HALF, -.0225), (HALF, -.0225), (HALF, .0225), (-HALF, .0225)], .0020, 3), w1(0, y, z - .040), B1[:, 0], B1[:, 1], .040, BOX, .0012)
        yw = y + .0002; zw = z + .0020
        for k, t, x, n in FIELDS:
            W = n * PITCH; window(p, w1, B1, x, yw, W, LIT_H, zw, fine)
            f[k] = dict(centre=r4(w1(x, yw, zw + .0005)), width=W, height=LIT_H, digits=n)
            if fine: tape(p, w1, B1, x, y + .0165, t, min(W + .002, .026), TAPE, z, .0047)
        for k, dy in (("am", .0052), ("pm", -.0052)):
            c = w1(.0420, yw + dy - .0015, z + .0008); lathe(p, [(.0019, -.001), (.0019, 0), (0, 0)], c, B1[:, 2], WIN, 12)
            f[k] = dict(centre=r4(c + B1[:, 2] * .0005), width=.0034, height=.0034, digits=0)
            if fine: torus(p, c, B1[:, 2], .0022, .0004, STEEL, 14, 5); tape(p, w1, B1, .0362, yw + dy - .0015, k.upper(), .0062, TAPE, z, .0036, .0052)
        for k, dy in (("colon_top", .0036), ("colon_bottom", -.0036)):
            c = w1(.0806, yw + dy, z + .0008); lathe(p, [(.0015, -.001), (.0015, 0), (0, 0)], c, B1[:, 2], WIN, 10); f[k] = dict(centre=r4(c + B1[:, 2] * .0005), width=.0024, height=.0024, digits=0)
        disp.append(dict(name=nm, centre=r4(w1(.0035, yw, zw + .0005)), right=r4(B1[:, 0]), up=r4(B1[:, 1]), width=.220, height=LIT_H, fields=f))
        if fine:
            tape(p, w1, B1, 0, y - .0170, lb, .0036 * len(lb) + .006, TAPEK, z, .0052, .0072)
            for sx in (1, -1):
                for sy in (1, -1): bolt(p, w1(.1172 * sx, y + .0185 * sy, z), B1[:, 2], .0018, TI, .0009)
                for dy in (-.010, .010): bolt(p, w1(HALF * sx, y + dy, z - .016), B1[:, 0] * sx, .0022, STEEL, .0012)
            for k in range(6):                                 # cooling slots in the top box's lid, solder-side cooling holes on the flanks
                box(p, w1(-.075 + .030 * k, y + .0226, z - .020), (.010, .0003, .0016), BLK, B1) if i == 0 else None
    # lower unit: keypad, lamps, travel log
    prism(p, fillet([(-HALF, -.0520), (HALF, -.0520), (HALF, .0520), (-HALF, .0520)], .005, 4), w2(0, 0, -.060), B2[:, 0], B2[:, 1], .060, BOX2, .002)
    prism(p, fillet([(-.1165, -.0380), (-.0265, -.0380), (-.0265, .0475), (-.1165, .0475)], .004, 4), w2(0, 0, 0), B2[:, 0], B2[:, 1], .0030, PAD, .0012)
    keys = {}; info = {}; zk = .0030
    if fine: text(p, "TIME DATE ENTRY", .0050, w2(-.0715, -.0440, .0004), B2[:, 0], B2[:, 1], OFFW, .0002)
    for k, (x, y) in KEYS.items():
        q = Part("key_" + k); lk = {"clear": look(PLAIN, (.62, .08, .06)), "enter": look(PLAIN, (.10, .42, .20)), "ampm": look(PLAIN, (.80, .52, .10)), "up": look(PLAIN, (.30, .32, .35)), "down": look(PLAIN, (.30, .32, .35))}.get(k, KEY)
        a = fillet([(-KW / 2, -KH / 2), (KW / 2, -KH / 2), (KW / 2, KH / 2), (-KW / 2, KH / 2)], .0022, 4)
        # a cap that narrows upward with a dished top
        R = [np.array([w2(x + u * s, y + v * s, h) for u, v in a]) for s, h in ((1.0, zk - .0025), (1.0, zk + .0016), (.95, zk + KT - .0009), (.90, zk + KT - .0001), (.82, zk + KT), (.55, zk + KT - .0005))]; R.append(np.repeat(w2(x, y, zk + KT - .0007)[None], len(a), 0))
        loft(q, np.stack(R), lk, crease=45); c = w2(x, y, zk + KT)
        ink = OFFW if k in ("clear", "enter", "up", "down") else INK
        if k in ("up", "down"):
            s = 1 if k == "up" else -1; t = [w2(x + a_, y + b_ * s, zk + KT - .0001) for a_, b_ in ((-.0042, -.0025), (.0042, -.0025), (0, .0038))]; q.add(np.array(t), [(0, 1, 2) if s > 0 else (0, 2, 1)], ink)
        else:
            text(q, {"clear": "CLR", "enter": "ENT", "ampm": "AM/PM"}.get(k, k), {"clear": .0056, "enter": .0056, "ampm": .0040}.get(k, .0098), w2(x, y, zk + KT - .0002), B2[:, 0], B2[:, 1], ink, .0002)
        prism(p, fillet([(-KW / 2 - .0008, -KH / 2 - .0008), (KW / 2 + .0008, -KH / 2 - .0008), (KW / 2 + .0008, KH / 2 + .0008), (-KW / 2 - .0008, KH / 2 + .0008)], .0026, 3), w2(x, y, zk - .0002), B2[:, 0], B2[:, 1], .0003, BLK)
        keys["key_" + k] = q; info["key_" + k] = dict(centre=r4(c), right=r4(B2[:, 0]), up=r4(B2[:, 1]), normal=r4(B2[:, 2]), width=KW, height=KH, travel=.0032)
    lamps = {}
    for k, y, col in LAMPS:
        c = w2(-.1110, y, zk); lens(p, c, B2[:, 2], .0026, col); lamps[k] = dict(centre=r4(c + B2[:, 2] * .0047), right=r4(B2[:, 0]), up=r4(B2[:, 1]), width=.0052, height=.0052)
    x, y, W, H = LOG; window(p, w2, B2, x, y, W, H, .0024, fine)
    log = dict(name="log", centre=r4(w2(x, y, .0029)), right=r4(B2[:, 0]), up=r4(B2[:, 1]), width=W, height=H, rows=4, columns=20)
    if fine:
        tape(p, w2, B2, x, .0478, "WHERE YOU HAVE BEEN", .074, TAPEK, 0, .0050, .0068)
        for i, (t, lk) in enumerate((("COIL", (.05, .30, .10)), ("PUMP", (.36, .24, .04)), ("FEED", (.05, .30, .10)), ("VENT", (.34, .04, .03)), ("AUX", (.05, .20, .34)))):
            c = w2(-.0060 + i * .0265, -.0385, 0); lathe(p, [(.0050, 0), (.0050, .0018), (.0034, .0032), (0, .0032)], c, B2[:, 2], STEEL, 10); s = 1 if i % 2 else -1
            tube(p, [c + B2[:, 2] * .002, c + B2 @ np.array([0, .0055 * s, .0125])], [.0011, .0020], CHR, 8); text(p, t, .0042, w2(.0060 + i * .0265, -.0360, .0002), B2[:, 0], B2[:, 1], OFFW, .0002); lens(p, w2(.0060 + i * .0265, -.0425, 0), B2[:, 2], .0013, lk)
        for sx in (1, -1):
            for sy in (1, -1): bolt(p, w2(.1175 * sx, .0480 * sy, 0), B2[:, 2], .0022, TI, .001)
        # ribbon and loom out of the side of the boxes, as on the photos
        for j, col in enumerate(((.75, .10, .08), (.85, .62, .08), (.10, .35, .72), (.10, .10, .11), (.80, .80, .78), (.12, .48, .20))):
            q = catmull([w1(-HALF - .001, .030 - .006 * j, -.030), w1(-HALF - .026 - .0016 * j, .010 - .006 * j, -.026 - .002 * j), w1(-HALF - .028 + .001 * j, -.055, -.030), w2(-HALF - .016, .010 - .004 * j, -.030), w2(-HALF - .001, -.012 - .004 * j, -.034)], 7); tube(p, q, .0021, look(PLAIN, col), 7)
        for q in (w1(-HALF - .029, -.035, -.032),): torus(p, q, B1[:, 1], .0085, .0016, BLK, 16, 6)
    # the lever's gate on the console, with its off and on lamps
    c = LEVER; top = np.stack([np.array([-1., 0, 0]), unit([0, .1233, 1.]), unit([0, 1., -.1233])], 1); t = lambda x, z, y=0.: c + top @ np.array([x, z, y + .0012])
    prism(p, fillet([(-.030, -.062), (.030, -.062), (.030, .066), (-.030, .066)], .006, 4), t(0, 0, -.012), top[:, 0], top[:, 1], .0135, BOX2, .0015)
    prism(p, fillet([(-.0085, -.040), (.0085, -.040), (.0085, .052), (-.0085, .052)], .008, 5), t(0, 0, .0014), top[:, 0], top[:, 1], .0004, BLK)
    if fine:
        for z, s, col in ((-.0525, "OFF", (.34, .04, .03)), (.0585, "ON", (.05, .30, .10))):
            text(p, s, .0070, t(-.012, z, .0018), top[:, 0], top[:, 1], OFFW, .0002); lens(p, t(.010, z, .0015), top[:, 2], .0030, col)
        for x, z in ((-.025, -.057), (.025, -.057), (-.025, .061), (.025, .061)): bolt(p, t(x, z, .0015), top[:, 2], .0022, TI, .001)
    for k, z in (("off", -.0525), ("on", .0585)): lamps["lever_" + k] = dict(centre=r4(t(.010, z, .0065)), right=r4(top[:, 0]), up=r4(top[:, 1]), width=.0060, height=.0060)
    lv = Part("lever_jump"); a = np.radians(REST); d = np.array([0, np.cos(a), np.sin(a)]); s_ = np.array([1., 0, 0]); f_ = np.cross(s_, d)
    cyl(lv, c - s_ * .0075, c + s_ * .0075, .0120, STEEL, 20, bevel=.001)
    tube(lv, [c, c + d * .050, c + d * .098, c + d * .128 + f_ * 0], [.0072, .0066, .0066, .0066], CHR, 16)
    lathe(lv, [(.0066, .018), (.0125, .020), (.0125, .034), (.0066, .036)], c, d, GOLD, 24); torus(lv, c + d * .041, d, .0085, .0021, TIME, 24, 8)
    lathe(lv, [(.0066, .070), (.0112, .073), (.0128, .082), (.0128, .110), (.0100, .118)], c, d, BLK, 24)
    h = c + d * .132; g = np.linspace(-.047, .047, 64 if fine else 6); rr = .0118 + (.0011 * (np.sin(g * 2 * np.pi / .0058) > 0) if fine else 0) * (np.abs(g) < .040) * (np.abs(g) > .012)
    tube(lv, h + np.outer(g, s_), rr, GRIP, 18)
    for s in (1, -1): lathe(lv, [(.0118, 0), (.0134, .001), (.0134, .005), (.0105, .0075), (0, .008)], h + s_ * .046 * s, s_ * s, ALU, 24)
    lathe(lv, [(.0118, .126), (.0140, .128), (.0140, .1375), (.0118, .1395)], c, d, ALU, 24) if False else None
    if fine: text(lv, "PULL TO PRIME" if False else "TIME CIRCUITS", .0052, h - f_ * .0 + unit(d - f_ * .0) * .0124, -s_, unit(np.cross(d, -s_)), OFFW, .0003)
    tgt = (w1(0, .0100) + w2(0, .0100)) / 2 + 0; n = unit(B1[:, 2] + B2[:, 2] + np.array([.10, .10, 0])); eye = tgt + n * .42
    return p, keys, lv, dict(displays=disp + [log], panel=dict(keys=info, lamps=lamps, view=dict(eye=r4(eye), target=r4(tgt), fov=44)), lever=dict(pivot=r4(c), axis=[1, 0, 0], openDegrees=LEVER_DEG))


# --- sample read-outs, for pictures only: the game draws its own ---
SEG7 = dict(zip("0123456789", ("abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg")))
SEG14 = {"A": "abcefgh", "C": "adef", "D": "abcdil", "E": "adefgh", "J": "bcde", "N": "bcefjm", "U": "bcdef", "V": "efkn", "O": "abcdef", "P": "abefgh", "R": "abefghm", "M": "bcefjk", "S": "acdfgh", "T": "ail", "Y": "jkl", "B": "abcdhil", "F": "aefgh", "G": "acdefh", "L": "def", " ": "", ":": "", "-": "gh"}


def glyph(p, ch, c, R, U, h, lk, fourteen):
    w = h * .54; t = h * .052; sl = .10; X = lambda x, y: c + R * (x * w / 2 + y * h / 2 * sl) + U * (y * h / 2)
    e = .90; S = dict(a=((-e, 1), (e, 1)), b=((1, .92), (1, .08)), c=((1, -.08), (1, -.92)), d=((-e, -1), (e, -1)), e=((-1, -.08), (-1, -.92)), f=((-1, .92), (-1, .08)), g=((-e, 0), (-.1, 0)), h=((.1, 0), (e, 0)), i=((0, .9), (0, .1)), l=((0, -.1), (0, -.9)), j=((-.85, .85), (-.15, .12)), k=((.85, .85), (.15, .12)), m=((.15, -.12), (.85, -.85)), n=((-.15, -.12), (-.85, -.85)))
    q = SEG14.get(ch, "") if (fourteen or not ch.isdigit()) and not ch.isdigit() else SEG7[ch] + ("h" if "g" in SEG7[ch] else "")
    if ch.isdigit() and "g" in q: q = q.replace("h", "") + "h"
    for s in q:
        a, b = X(*S[s][0]), X(*S[s][1]); d = unit(b - a); v = np.cross(np.cross(R, U), d) * t; p.add(np.array([a, a + d * t + v, b - d * t + v, b, b - d * t - v, a + d * t - v]), [(0, 5, 4), (0, 4, 3), (0, 3, 2), (0, 2, 1)], lk)


def sample(F):
    """Dates on the displays of time-car.json, to see them lit in a picture."""
    p = Part("sample"); C = dict(destination=look(EMIT, (1, .10, .05)), present=look(EMIT, (.15, 1, .35)), departed=look(EMIT, (1, .60, .08)), log=look(EMIT, (.35, .85, 1)))
    T = dict(destination=("JUN", "14", "1955", "09", "30", "am"), present=("DEC", "22", "2026", "08", "45", "pm"), departed=("OCT", "03", "1955", "07", "15", "am")); L = ("OCT 03 1955 07:15 AM", "DEC 21 2026 11:40 PM", "JUL 04 1955 02:05 PM", "DEC 21 2026 06:30 PM")
    for d in F["displays"]:
        R, U = np.array(d["right"]), np.array(d["up"]); lk = C[d["name"]]; c = np.array(d["centre"])
        if d["name"] == "log":
            for r in range(d["rows"]):
                for k, ch in enumerate(L[r]):
                    q = c + R * ((k - 9.5) * d["width"] / 20) + U * ((1.5 - r) * d["height"] / 4)
                    if ch == ":": [ball(p, q + U * s * .0016, .0005, lk, 6, 4) for s in (1, -1)]
                    else: glyph(p, ch, q, R, U, .0092, lk, True)
            continue
        f = d["fields"]
        for k, s in zip(("month", "day", "year", "hour", "min"), T[d["name"]]):
            for j, ch in enumerate(s): glyph(p, ch, np.array(f[k]["centre"]) + R * (j - (len(s) - 1) / 2) * f[k]["width"] / len(s), R, U, .0135, lk, k == "month")
        for k in (T[d["name"]][5], "colon_top", "colon_bottom"): lathe(p, [(f[k]["width"] / 2, 0), (0, 0)], np.array(f[k]["centre"]), np.cross(R, U), lk, 12)
    k = F["panel"]["lamps"]["ready"]; ball(p, k["centre"], .0024, C["present"], 10, 6); return p
