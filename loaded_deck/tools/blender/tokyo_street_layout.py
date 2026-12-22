"""Where everything sits in the street kit's three texture sheets (2048 x 2048 each).

street_wood / street_metal are trim sheets: each strip runs the full width and
repeats along u (4 m to a repeat), and a part's width runs across the strip.
street_print is an atlas of everything printed, painted or dyed.
Shared by paint_tokyo_street.py (paints them) and make_tokyo_street.py (maps to them).
"""
SIZE = 2048
METRES = 4.0  # one repeat of a trim sheet along u; 512 pixels to the metre


def _stack(rows):
    out, y = {}, 0
    for name, h in rows:
        out[name] = (y, h)
        y += h
    assert y == SIZE, y
    return out


WOOD = _stack([("concrete", 512), ("tile", 256), ("creosote", 256), ("plank", 256), ("log", 128), ("straw", 128),
               ("canvas", 128), ("granite", 256), ("rubber", 128)])
METAL = _stack([(n, 128) for n in ("galv", "rust", "iron", "green", "cream", "red", "white", "grey", "navy", "poly",
                                   "hazard", "chrome", "brass", "porcelain", "oxide", "bottle")])

# name: (x, y, w, h) in pixels
PRINT = {
    "lantern_red": (0, 0, 512, 512), "lantern_white": (512, 0, 512, 512),
    "dial": (1024, 0, 256, 256), "phone_card": (1024, 256, 256, 128), "coin_label": (1024, 384, 256, 128),
    "sign_police": (1280, 0, 768, 192), "sign_phone": (1280, 192, 768, 128),
    "sign_oden": (1280, 320, 384, 192), "zebra": (1664, 320, 384, 192),
    "noren_indigo": (0, 512, 1024, 384), "noren_red": (1024, 512, 1024, 384),
    "noren_white": (0, 896, 1024, 320), "awning": (1024, 896, 512, 320),
    "valance": (1536, 896, 512, 160), "crate": (1536, 1056, 512, 160),
    **{f"poster_{i}": (i * 341, 1216, 341, 512) for i in range(6)},
    **{f"pole_ad_{i}": (i * 128, 1728, 128, 320) for i in range(4)},
    "tram_sign": (512, 1728, 256, 320), "works_sign": (768, 1728, 320, 320), "works_board": (1088, 1728, 320, 320),
    "post_label": (1408, 1728, 160, 160), "beer_label": (1408, 1888, 160, 160),
    "typhoon_notice": (1568, 1728, 240, 320), "tram_lines": (1808, 1728, 240, 320),
}
