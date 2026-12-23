"""Reads the handed-over car files (.glb: one node per piece) into plain numpy meshes in the game's car frame.

The files stand nose +Z, up +Y, the car's left +X, ground at y = 0 (research/game-guide.md), once each
node's transform down from the scene root is applied. Only what the cars use is read: triangle lists
with POSITION, NORMAL and indices, and each primitive's material (name, base colour, metal, roughness).
"""
import json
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


class Glb:
    def __init__(self, path):
        self.path = path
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
                prims.append((P, N, T, p.get("material", -1)))
            out.append((n.get("name", ""), w, prims))
        return out
