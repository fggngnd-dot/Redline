"""Reads a vehicle's .glb into plain arrays in the game's frame (nose +Z, left +X, up +Y). numpy and Pillow only."""
import io
import json
import re
import struct

import numpy as np

KINDS = {5120: "<i1", 5121: "<u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def _matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    m[:3, :3] = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                 [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                 [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    m[:3, :3] *= np.array(node.get("scale", (1, 1, 1)))
    m[:3, 3] = node.get("translation", (0, 0, 0))
    return m


class Glb:
    """nodes: {name: (origin, [(positions, normals, triangles, material dict), ...])}, world transforms applied. parent: {name: name}."""

    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        if data[:4] != b"glTF":
            raise ValueError(path + " is not a .glb")
        n, = struct.unpack_from("<I", data, 12)
        self.j = j = json.loads(data[20:20 + n])
        self.bin = memoryview(data)[20 + n + 8:]
        self.materials = [self._material(m) for m in j.get("materials", [])]
        self.nodes, self.parent = {}, {}
        for root in j["scenes"][j.get("scene", 0)]["nodes"]:
            self._walk(root, np.eye(4), None)

    def _view(self, i):
        v = self.j["bufferViews"][i]
        return v.get("byteOffset", 0), v["byteLength"], v.get("byteStride", 0)

    def _array(self, i):
        a = self.j["accessors"][i]
        kind, w = np.dtype(KINDS[a["componentType"]]), WIDTH[a["type"]]
        off, _, stride = self._view(a["bufferView"])
        off += a.get("byteOffset", 0)
        if stride and stride != kind.itemsize * w:
            raw = np.frombuffer(self.bin, np.uint8, stride * (a["count"] - 1) + kind.itemsize * w, off)
            at = np.arange(a["count"])[:, None] * stride + np.arange(kind.itemsize * w)
            return raw[at].copy().view(kind).reshape(-1, w)
        return np.frombuffer(self.bin, kind, a["count"] * w, off).reshape(-1, w)

    def _material(self, m):
        p = m.get("pbrMetallicRoughness", {})
        col = np.array(p.get("baseColorFactor", (1, 1, 1, 1))[:3], float)
        if "baseColorTexture" in p:  # the game draws no textures on vehicles: the picture's average colour
            from PIL import Image
            img = self.j["images"][self.j["textures"][p["baseColorTexture"]["index"]]["source"]]
            off, size, _ = self._view(img["bufferView"])
            px = np.asarray(Image.open(io.BytesIO(bytes(self.bin[off:off + size]))).convert("RGB"), float) / 255
            col = col * (px ** 2.2).reshape(-1, 3).mean(0)
        return dict(name=re.sub(r"\.\d+$", "", m.get("name", "")), colour=col, metal=p.get("metallicFactor", 1.0), rough=p.get("roughnessFactor", 1.0),
                    emissive=np.array(m.get("emissiveFactor", (0, 0, 0)), float), textured="baseColorTexture" in p)

    def _walk(self, i, above, parent):
        node = self.j["nodes"][i]
        m = above @ _matrix(node)
        prims = []
        if "mesh" in node:
            r = np.linalg.inv(m[:3, :3]).T
            for q in self.j["meshes"][node["mesh"]]["primitives"]:
                P = self._array(q["attributes"]["POSITION"]).astype(float) @ m[:3, :3].T + m[:3, 3]
                N = self._array(q["attributes"]["NORMAL"]).astype(float) @ r.T
                N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
                prims.append((P, N, self._array(q["indices"]).reshape(-1, 3).astype(np.int64), self.materials[q["material"]]))
        name = node.get("name", "node%d" % i)
        self.nodes[name] = (m[:3, 3].copy(), prims)
        self.parent[name] = parent
        for c in node.get("children", []):
            self._walk(c, m, name)
