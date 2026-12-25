"""Reads the handed-over car files (.glb: one node per piece) into plain numpy meshes in the game's car frame.

The files stand nose +Z, up +Y, the car's left +X, ground at y = 0 (research/game-guide.md), once each
node's transform down from the scene root is applied. Only what the cars use is read: triangle lists
with POSITION, NORMAL and indices, and each primitive's material (name, base colour, metal, roughness).
"""
import json
import os
import struct

import numpy as np

_COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_SIZE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def _quat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def _local(n):
    if "matrix" in n:
        return np.array(n["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    r = _quat(n.get("rotation", [0, 0, 0, 1])) * np.array(n.get("scale", [1, 1, 1]), float)[None, :]
    m[:3, :3] = r
    m[:3, 3] = n.get("translation", [0, 0, 0])
    return m


# Patterned textures (cloth, checks, prints) go into the packs by colour, cut into triangles about this far apart (m);
# REDLINE_NO_BAKE=1 leaves every texture as its average colour, as before 12-25.
BAKE = os.environ.get("REDLINE_NO_BAKE") != "1"
BAKE_STEP = 0.005
BAKE_MAX = 40000       # small triangles at most from one primitive (a seat's cloth: about 40k, the near pack only draws)
BAKE_CONTRAST = 0.12   # sRGB luminance spread under which a texture reads as one colour (a leather grain)


class Glb:
    def __init__(self, path):
        self.path = path
        self.bake = BAKE  # the light packs' LODs are read with this off: a pattern only shows near
        d = open(path, "rb").read()
        assert d[:4] == b"glTF", path
        at = 12
        self.j, self.bin = None, b""
        while at < len(d):
            n, kind = struct.unpack_from("<II", d, at)
            chunk = d[at + 8:at + 8 + n]
            if kind == 0x4E4F534A:
                self.j = json.loads(chunk)
            elif kind == 0x004E4942:
                self.bin = chunk
            at += 8 + n
        self.world = {}
        parents = {}
        for i, n in enumerate(self.j["nodes"]):
            for c in n.get("children", []):
                parents[c] = i
        for i in range(len(self.j["nodes"])):
            m, k = np.eye(4), i
            while k is not None:
                m = _local(self.j["nodes"][k]) @ m
                k = parents.get(k)
            self.world[i] = m
        self.parents = parents

    def _acc(self, i):
        a = self.j["accessors"][i]
        v = self.j["bufferViews"][a["bufferView"]]
        kind, n = _COMP[a["componentType"]], _SIZE[a["type"]]
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = v.get("byteStride", 0)
        item = np.dtype(kind).itemsize * n
        if stride and stride != item:
            raw = np.frombuffer(self.bin, np.uint8, a["count"] * stride, start).reshape(-1, stride)[:, :item]
            out = raw.copy().view(kind).reshape(a["count"], n)
        else:
            out = np.frombuffer(self.bin, kind, a["count"] * n, start).reshape(a["count"], n)
        return out.astype(np.float64 if kind == np.float32 else np.int64)

    def texture_mean(self, t):
        """The mean linear colour of a texture (a carbon weave, a leather grain): the games' packs carry colours,
        not images, so a textured material takes its image's average under its colour factor."""
        if not hasattr(self, "_means"):
            self._means = {}
        if t not in self._means:
            import io
            from PIL import Image
            img = self.j["images"][self.j["textures"][t]["source"]]
            v = self.j["bufferViews"][img["bufferView"]]
            data = self.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
            px = np.asarray(Image.open(io.BytesIO(data)).convert("RGB").resize((64, 64)), np.float64) / 255.0
            lin = np.where(px <= 0.04045, px / 12.92, ((px + 0.055) / 1.055) ** 2.4)
            self._means[t] = list(lin.reshape(-1, 3).mean(0)) + [1.0]
        return self._means[t]

    def _image(self, t):
        """A texture's pixels, linear RGB (h, w, 3) float32, and its image size."""
        if not hasattr(self, "_images"):
            self._images = {}
        if t not in self._images:
            import io
            from PIL import Image
            img = self.j["images"][self.j["textures"][t]["source"]]
            v = self.j["bufferViews"][img["bufferView"]]
            data = self.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
            im = Image.open(io.BytesIO(data)).convert("RGB")
            if max(im.size) > 1024:
                im = im.resize((min(im.size[0], 1024), min(im.size[1], 1024)))
            px = np.asarray(im, np.float32) / 255.0
            self._images[t] = np.where(px <= 0.04045, px / 12.92, ((px + 0.055) / 1.055) ** 2.4).astype(np.float32)
        return self._images[t]

    def palette(self, t):
        """A woven or printed pattern's few colours (linear), or None for a texture that reads as one colour at a few
        metres (a leather grain, a fine weave). Houndstooth cloth, checks and two-tone prints go in by colour: the
        packs carry colours, not images, and their average is a flat tone that reads as nothing (the Baron 3S's
        houndstooth seat inserts, averaged to one beige, looked like holes onto the showroom wall)."""
        if not hasattr(self, "_palettes"):
            self._palettes = {}
        if t not in self._palettes:
            px = self._image(t)
            small = px[::max(1, px.shape[0] // 96), ::max(1, px.shape[1] // 96)].reshape(-1, 3)
            srgb = np.where(small <= 0.0031308, small * 12.92, 1.055 * np.power(np.maximum(small, 0), 1 / 2.4) - 0.055)
            lum = srgb @ np.array([0.2126, 0.7152, 0.0722])
            out = None
            if lum.std() > BAKE_CONTRAST:
                # Two to four colours (k-means in sRGB, from the darkest and lightest up): the fewest that leave
                # under a fifth of the spread.
                total = ((srgb - srgb.mean(0)) ** 2).sum()
                for k in (2, 3, 4):
                    c = srgb[np.argsort(lum)[np.linspace(0, len(lum) - 1, k).astype(int)]]
                    for _ in range(20):
                        lab = ((srgb[:, None] - c[None]) ** 2).sum(2).argmin(1)
                        c = np.array([srgb[lab == i].mean(0) if (lab == i).any() else c[i] for i in range(k)])
                    left = ((srgb - c[lab]) ** 2).sum()
                    if left < 0.2 * total:
                        break
                gap = min(np.abs(c[a] - c[b]).max() for a in range(len(c)) for b in range(a + 1, len(c)))
                if gap > 0.2:
                    out = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
            self._palettes[t] = out
        return self._palettes[t]

    def _bake(self, p, P, N, T):
        """[(P, N, T, material)]: a patterned primitive cut into small triangles, each taking the pattern's colour
        under its middle (as new materials, one per colour, with the original's name and look). None if p isn't."""
        m = p.get("material", -1)
        if not self.bake or m < 0:
            return None
        pbr = self.j["materials"][m].get("pbrMetallicRoughness", {})
        tex = pbr.get("baseColorTexture")
        if tex is None or "images" not in self.j:
            return None
        uvname = "TEXCOORD_%d" % tex.get("texCoord", 0)
        if uvname not in p["attributes"] or self.palette(tex["index"]) is None:
            return None
        UV = self._acc(p["attributes"][uvname])
        tr = tex.get("extensions", {}).get("KHR_texture_transform")
        if tr:
            UV = UV * np.array(tr.get("scale", [1, 1])) + np.array(tr.get("offset", [0, 0]))
        pal = self.palette(tex["index"]); px = self._image(tex["index"])
        # Cut every triangle into the same n x n (n from the longer edges, BAKE_STEP apart, at most 12, fewer where
        # the primitive would pass BAKE_MAX). The same n all over: a neighbour cut finer would put points along a
        # shared edge that this side lacks (T-junctions), and the rasterizer leaves pinholes of light along them.
        q = P[T]
        edge = np.max([np.linalg.norm(q[:, a] - q[:, b], axis=1) for a, b in ((0, 1), (1, 2), (2, 0))], axis=0)
        n = int(np.clip(np.ceil(np.percentile(edge, 90) / BAKE_STEP), 1, 12))
        n = max(1, min(n, int((BAKE_MAX / max(len(T), 1)) ** 0.5)))
        n_of = np.full(len(T), n)
        outP, outN, outT, outK = [], [], [], []
        at = 0
        for n in np.unique(n_of):
            tri = T[n_of == n]
            # barycentric grid points and the n*n small triangles over them
            ij = [(i, j) for i in range(n + 1) for j in range(n + 1 - i)]
            idx = {v: k for k, v in enumerate(ij)}
            B = np.array([(1 - (i + j) / n, i / n, j / n) for i, j in ij])
            small = []
            for i in range(n):
                for j in range(n - i):
                    small.append((idx[(i, j)], idx[(i + 1, j)], idx[(i, j + 1)]))
                    if i + j < n - 1:
                        small.append((idx[(i + 1, j)], idx[(i + 1, j + 1)], idx[(i, j + 1)]))
            small = np.array(small)
            G = len(B)
            Pp = np.einsum("gk,tkd->tgd", B, P[tri]).reshape(-1, 3)
            Nn = np.einsum("gk,tkd->tgd", B, N[tri]).reshape(-1, 3)
            Uu = np.einsum("gk,tkd->tgd", B, UV[tri])
            ts = (small[None] + (np.arange(len(tri)) * G)[:, None, None]).reshape(-1, 3)
            uvc = Uu[:, small].mean(2).reshape(-1, 2)
            h, w = px.shape[:2]
            x = (np.mod(uvc[:, 0], 1.0) * w).astype(int).clip(0, w - 1)
            y = (np.mod(uvc[:, 1], 1.0) * h).astype(int).clip(0, h - 1)
            col = px[y, x]
            k = ((col[:, None] - pal[None]) ** 2).sum(2).argmin(1)
            outP.append(Pp); outN.append(Nn); outT.append(ts + at); outK.append(k)
            at += len(Pp)
        Pa, Na, Ta, Ka = np.concatenate(outP), np.concatenate(outN), np.concatenate(outT), np.concatenate(outK)
        Na /= np.maximum(np.linalg.norm(Na, axis=1, keepdims=True), 1e-12)
        out = []
        for k in range(len(pal)):
            sel = Ka == k
            if sel.any():
                out.append((Pa, Na, Ta[sel], self._colour_material(m, tex["index"], k)))
        return out

    def _colour_material(self, m, t, k):
        """The index of a copy of material m that is the pattern's k-th colour, flat (made once)."""
        if not hasattr(self, "_made"):
            self._made = {}
        if (m, k) not in self._made:
            import copy
            new = copy.deepcopy(self.j["materials"][m])
            pbr = new.setdefault("pbrMetallicRoughness", {})
            pbr.pop("baseColorTexture", None)
            f = list(pbr.get("baseColorFactor", [1, 1, 1, 1]))
            c = self.palette(t)[k]
            pbr["baseColorFactor"] = [f[0] * c[0], f[1] * c[1], f[2] * c[2], f[3] if len(f) > 3 else 1.0]
            self.j["materials"].append(new)
            self._made[(m, k)] = len(self.j["materials"]) - 1
        return self._made[(m, k)]

    def material(self, i):
        m = self.j["materials"][i]
        pbr = m.get("pbrMetallicRoughness", {})
        color = list(pbr.get("baseColorFactor", [1, 1, 1, 1]))
        tex = pbr.get("baseColorTexture")
        if tex is not None and "images" in self.j:
            mean = self.texture_mean(tex["index"])
            color = [color[k] * mean[k] for k in range(3)] + [color[3] if len(color) > 3 else 1.0]
        return {"name": m.get("name", ""), "color": color,
                "metal": pbr.get("metallicFactor", 1.0), "rough": pbr.get("roughnessFactor", 1.0),
                "emit": m.get("emissiveFactor", [0, 0, 0]), "alpha": m.get("alphaMode", "OPAQUE")}

    def nodes(self):
        """[(name, world 4x4, [(P, N, T, material index)])] for every node that has a mesh."""
        out = []
        for i, n in enumerate(self.j["nodes"]):
            if "mesh" not in n:
                continue
            w = self.world[i]
            rot = w[:3, :3]
            nrm = np.linalg.inv(rot).T
            prims = []
            for p in self.j["meshes"][n["mesh"]]["primitives"]:
                if p.get("mode", 4) != 4:
                    continue
                P = self._acc(p["attributes"]["POSITION"])
                N = self._acc(p["attributes"]["NORMAL"]) if "NORMAL" in p["attributes"] else np.zeros_like(P)
                T = self._acc(p["indices"]).reshape(-1, 3) if "indices" in p else np.arange(len(P)).reshape(-1, 3)
                P = P @ rot.T + w[:3, 3]
                N = N @ nrm.T
                N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
                baked = self._bake(p, P, N, T)
                if baked is not None:
                    prims.extend(baked)
                    continue
                prims.append((P, N, T, p.get("material", -1)))
            out.append((n.get("name", ""), w, prims))
        return out
