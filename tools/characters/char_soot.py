"""The char and soot on burnt people (game/src/CrowdMeshes.cpp paintChar): a real photo, not painted in code.

Poly Haven's "Burned Ground 01" (Rob Tuytel, CC0, https://polyhaven.com/a/burned_ground_01) is scorched earth:
black ash and charred soil with dry pine needles over it. The needles (bright strands over the local median) are
masked and filled in from the ash round them, and the result scaled to 512 px, tiling as the original does.

    python tools/characters/char_soot.py burned_ground_01_diff_1k.jpg assets/textures/fire/char_soot.png

(the 1k JPG: https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/burned_ground_01/burned_ground_01_diff_1k.jpg,
md5 dade07575754ec311051ff7be8c10af6). Needs Pillow, NumPy and SciPy.
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage


def main(src, dst):
    a = np.asarray(Image.open(src).convert("RGB")).astype(np.float32) / 255.0
    lum = a.mean(2)
    med = ndimage.median_filter(lum, 21, mode="wrap")
    needle = ndimage.binary_dilation(lum > med + 0.08, iterations=1)
    keep = (~needle).astype(np.float32)
    num = np.stack([ndimage.gaussian_filter(a[..., c] * keep, 4, mode="wrap") for c in range(3)], 2)
    den = ndimage.gaussian_filter(keep, 4, mode="wrap")[..., None] + 1e-4
    out = a.copy()
    out[needle] = (num / den)[needle]
    img = Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS)
    img.save(dst)
    print(f"{dst}: {needle.mean() * 100:.0f}% of the photo was needles, filled from the ash round them")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
