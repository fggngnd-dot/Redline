"""3D preview of built badge packs: every make's badges, caps and some lettering, lit and tilted,
drawn by headless Chromium with three.js (npm install three in THREE_DIR).

  python3 tools/badges/preview3d.py OUT.png [--only slug,slug] [--three /path/node_modules/three] [--cols 6]
"""
import argparse
import base64
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import badges  # noqa: E402
import makes as MK  # noqa: E402

PAGE = r"""<!doctype html><html><body style="margin:0;background:#15171a">
<script type="importmap">{"imports":{"three":"%(three)s/build/three.module.js","three/addons/":"%(three)s/examples/jsm/"}}</script>
<script type="module">
import * as THREE from 'three';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
const DATA = %(data)s;
const W = %(w)d, H = %(h)d;
const r = new THREE.WebGLRenderer({antialias: true, preserveDrawingBuffer: true});
r.setSize(W, H); r.toneMapping = THREE.ACESFilmicToneMapping; r.outputColorSpace = THREE.SRGBColorSpace;
document.body.appendChild(r.domElement);
const scene = new THREE.Scene(); scene.background = new THREE.Color(0x15171a);
const pm = new THREE.PMREMGenerator(r); scene.environment = pm.fromScene(new RoomEnvironment(), 0.04).texture;
const sun = new THREE.DirectionalLight(0xffffff, 1.6); sun.position.set(-2, 3, 4); scene.add(sun);
const cam = new THREE.OrthographicCamera(0, %(cols)d, 0, -%(rows)d, -10, 10); cam.position.set(0, 0, 5);
function f32(b){const s=atob(b);const a=new Uint8Array(s.length);for(let i=0;i<s.length;i++)a[i]=s.charCodeAt(i);return new Float32Array(a.buffer);}
function u32(b){const s=atob(b);const a=new Uint8Array(s.length);for(let i=0;i<s.length;i++)a[i]=s.charCodeAt(i);return new Uint32Array(a.buffer);}
for (const m of DATA) {
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(f32(m.p), 3));
  g.setAttribute('normal', new THREE.BufferAttribute(f32(m.n), 3));
  const col = f32(m.c); const lin = new Float32Array(col.length);
  for (let i=0;i<col.length;i++){const c=col[i]; lin[i]= c<=0.04045? c/12.92 : Math.pow((c+0.055)/1.055,2.4);}
  g.setAttribute('color', new THREE.BufferAttribute(lin, 3));
  g.setIndex(new THREE.BufferAttribute(u32(m.t), 1));
  const groups = JSON.parse(m.g);
  const mats = groups.map(k => k===12 ? new THREE.MeshStandardMaterial({vertexColors:true, metalness:1.0, roughness:0.12})
                         : k===6 ? new THREE.MeshBasicMaterial({vertexColors:true})
                         : new THREE.MeshStandardMaterial({vertexColors:true, metalness:0.0, roughness:0.25}));
  const ranges = JSON.parse(m.r);
  ranges.forEach((rg,i)=>g.addGroup(rg[0], rg[1], i));
  const mesh = new THREE.Mesh(g, mats);
  const s = m.s; mesh.scale.set(s, s, s);
  mesh.rotation.set(-0.32, 0.38, 0);
  mesh.position.set(m.x + 0.5, -m.y - 0.5, 0);
  scene.add(mesh);
}
r.render(scene, cam);
window.DONE = true;
</script></body></html>"""


def entry(P, N, C, M, UV, T, x, y, size):
    # Sort triangles by material so each gets its own three.js material group.
    tm = M[T[:, 0]]
    order = np.argsort(tm, kind='stable')
    T = T[order]
    tm = tm[order]
    groups, ranges = [], []
    for k in np.unique(tm):
        idx = np.nonzero(tm == k)[0]
        groups.append(int(k))
        ranges.append([int(idx[0] * 3), int(len(idx) * 3)])
    Pc = P - (P.min(0) + P.max(0)) / 2
    ext = max(np.ptp(Pc[:, 0]), np.ptp(Pc[:, 1]))
    b64 = lambda a: base64.b64encode(np.ascontiguousarray(a).tobytes()).decode()
    return dict(p=b64(Pc.astype('<f4')), n=b64(N.astype('<f4')), c=b64(C.astype('<f4')), t=b64(T.astype('<u4')),
                g=json.dumps(groups), r=json.dumps(ranges), x=x, y=y, s=size / ext)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--only', default='')
    ap.add_argument('--three', default='/tmp/bv/node_modules/three')
    ap.add_argument('--cols', type=int, default=7)
    ap.add_argument('--cell', type=int, default=150)
    ap.add_argument('--words', type=int, default=1)
    a = ap.parse_args()
    only = [s for s in a.only.split(',') if s]
    data, y, cols = [], 0, a.cols
    for slug in MK.MAKES:
        if only and slug not in only:
            continue
        pack = badges.load(slug)
        if not pack:
            continue
        row = [n for n in pack if n.startswith('badge-')] + [n for n in pack if n.startswith('cap-')][-1:] + \
            [n for n in pack if n.startswith('word-')][:a.words]
        x = 0
        for name in row:
            if x == cols:
                x, y = 0, y + 1
            P, N, C, M, UV, T = pack[name]
            data.append(entry(P, N, C, M, UV, T, x, y, 0.82 if not name.startswith('word') else 0.95))
            x += 1
        y += 1
    rows = y
    html = PAGE % dict(three=a.three, data=json.dumps(data), w=cols * a.cell, h=rows * a.cell, cols=cols, rows=rows)
    p = a.out.rsplit('.', 1)[0] + '.html'
    open(p, 'w').write(html)
    js = os.path.join(HERE, 'shoot.js')
    subprocess.check_call(['node', js, p, a.out, str(cols * a.cell), '1'])


if __name__ == '__main__':
    main()
