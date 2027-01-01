"""Redraws a handed-over car's model lettering under a new name, in the make's own lettering, straight in its glb.

    REDLINE_BADGES=<handoff>/scripts/badges python3 reletter.py SRC.glb OUT.glb TEXT FLIP [MESH [MATERIAL]]

Used when vvslov keeps two cars that share a name and one is renamed (12-24: the first-24 Ronin GTR-6 became the
Kensei): the full file's lettering_rear piece, then the LOD file's trunk_LOD1 primitive in the lettering's
material. The word keeps the old one's letter height and middle, sits on the panel (the old word's back at its
middle) and follows the lid's curve. FLIP -1 mirrors it if it reads backwards. Needs vvslov's badge tools from
the handoff (scripts/badges: redline_badges.py, its packs and OFL fonts) plus shapely, fonttools, mapbox_earcut.
"""
import json
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.environ["REDLINE_BADGES"])
import redline_badges as rb  # noqa: E402
src, dst, text, flip = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
mesh_name = sys.argv[5] if len(sys.argv) > 5 else 'lettering_rear'
mat_name = sys.argv[6] if len(sys.argv) > 6 else None
b = open(src, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20+n])
binstart = 20 + n + 8; blen = struct.unpack('<I', b[20+n:24+n])[0]; BIN = bytearray(b[binstart:binstart+blen])
mi = [i for i, m in enumerate(j['meshes']) if m['name'] == mesh_name][0]
pr = [q for q in j['meshes'][mi]['primitives'] if mat_name is None or j['materials'][q['material']]['name'] == mat_name][0]
def acc(i):
    a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; k = {'VEC3': 3, 'VEC2': 2, 'SCALAR': 1}[a['type']]
    dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']]
    return np.frombuffer(BIN, dt, a['count'] * k, v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, k) if k > 1 else np.frombuffer(BIN, dt, a['count'], v.get('byteOffset', 0) + a.get('byteOffset', 0))
P0 = acc(pr['attributes']['POSITION']).copy(); N0 = acc(pr['attributes']['NORMAL']).copy()
lo, hi = P0.min(0), P0.max(0); h0 = hi[1] - lo[1]
face = np.sign(N0[:, 0].sum())
# measure the drawn word's height at width 1
V, W, T, looks = rb.placed('kazehara', 1995, 'word', np.zeros(3), np.array([face, 0, 0.]), np.array([0, 1, 0.]), 1.0, text=text)
ratio = np.ptp(V[:, 1])
width = h0 / ratio
back = lo[0] if face > 0 else hi[0]
centre = np.array([back, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2])
V, W, T, looks = rb.placed('kazehara', 1995, 'word', centre, np.array([face, 0, 0.]), np.array([0, 1, 0.]), width, text=text)
V = np.asarray(V, np.float32); W = np.asarray(W, np.float32); T = np.asarray(T, np.uint32).reshape(-1)
# Follow the trunk lid's curve like the old lettering did: its back sits on the panel (x = 0.0029 at the
# middle, curving out as 0.08 z^2), not on the old word's outermost end.
sel = np.abs(P0[:, 2] - centre[2]) < 0.012
mid_back = P0[sel, 0].max() if face < 0 else P0[sel, 0].min()
V[:, 0] += (mid_back - back) + np.sign(-face) * 0.08 * (V[:, 2] - centre[2]) ** 2
if flip < 0:  # mirror across the word's middle if it reads backwards from behind the car
    V[:, 2] = 2 * centre[2] - V[:, 2]; W[:, 2] *= -1; T = T.reshape(-1, 3)[:, ::-1].reshape(-1).copy()
print('old', lo, hi, 'new', V.min(0), V.max(0), 'tris', len(T) // 3, 'looks', set(looks) if not isinstance(looks, str) else looks)
UV = np.zeros((len(V), 2), np.float32)
def add(arr, typ, comp, target=None, mm=False):
    while len(BIN) % 4: BIN.append(0)
    off = len(BIN); BIN.extend(arr.tobytes())
    j['bufferViews'].append(dict(buffer=0, byteOffset=off, byteLength=arr.nbytes, **({'target': target} if target else {})))
    a = dict(bufferView=len(j['bufferViews']) - 1, componentType=comp, count=len(arr), type=typ)
    if mm: a['min'] = arr.min(0).tolist(); a['max'] = arr.max(0).tolist()
    j['accessors'].append(a); return len(j['accessors']) - 1
pr['attributes'] = dict(POSITION=add(V, 'VEC3', 5126, 34962, True), NORMAL=add(W, 'VEC3', 5126, 34962), TEXCOORD_0=add(UV, 'VEC2', 5126, 34962))
pr['indices'] = add(T, 'SCALAR', 5125, 34963)
while len(BIN) % 4: BIN.append(0)
j['buffers'][0]['byteLength'] = len(BIN)
js = json.dumps(j, separators=(',', ':')).encode()
while len(js) % 4: js += b' '
out = b'glTF' + struct.pack('<II', 2, 12 + 8 + len(js) + 8 + len(BIN)) + struct.pack('<I', len(js)) + b'JSON' + js + struct.pack('<I', len(BIN)) + b'BIN\0' + bytes(BIN)
open(dst, 'wb').write(out)
