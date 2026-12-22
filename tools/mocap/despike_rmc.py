"""Mends capture glitches in .rmc clips already in assets/motion.

    python tools/mocap/despike_rmc.py assets/motion/*.rmc

A bone that flips more than 0.8 rad in one frame and comes back is slerped
across the gap (retarget.despike, which retarget.py now runs on every clip
it writes). These one-to-few-frame flips are marker swaps in the CMU takes;
in the game they showed as an arm or leg snapping out and back (vvslov's
12-19 playtest: "arms sticking out"). Before that, retarget.untwist takes
out limbs rolling round their own length in one frame (an elbow or knee
flipped sideways on the skinned body). Only the rotations change.
"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from retarget import despike, qangle, untwist  # noqa: E402


def fix(path):
    data = bytearray(open(path, 'rb').read())
    bones, _flags = struct.unpack_from('<HH', data, 4)
    n, = struct.unpack_from('<I', data, 12)
    frame_bytes = 12 + 6 + bones * 8
    q = np.zeros((n, bones, 4))
    for i in range(n):
        o = 24 + i * frame_bytes + 18
        q[i] = np.array(struct.unpack_from('<%dh' % (bones * 4), data, o)).reshape(bones, 4) / 32767.0
    q /= np.linalg.norm(q, axis=2, keepdims=True)
    mended = untwist(q, loop=bool(_flags & 1)) + despike(q)
    if not mended:
        return 0, 0.0
    for i in range(n):
        o = 24 + i * frame_bytes + 18
        vals = np.clip(np.round(q[i].reshape(-1) * 32767), -32767, 32767).astype(int)
        struct.pack_into('<%dh' % (bones * 4), data, o, *vals)
    open(path, 'wb').write(bytes(data))
    worst = max(qangle(q[k, b], q[k - 1, b]) for k in range(1, n) for b in range(bones))
    return mended, worst


if __name__ == '__main__':
    for p in sys.argv[1:]:
        m, worst = fix(p)
        if m:
            print('%-28s mended %3d bone-frames (largest step now %.2f rad)' % (os.path.basename(p), m, worst))
