"""Give a car the engine bay of another car on the same chassis (its own came out of the converter in shards):
the small pieces inside the bay box go, the donor's small pieces inside the same box come in (moved by dz to the
car's own engine point). Body panels (anything over .65 m), lamps and the grille stay the car's own.

  python -I transplant.py CAR.near.carpack DONOR.near.carpack DZ OUT.near.carpack [x y0 y1 z0 z1]"""
import sys, os, numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'oneoffs')); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pack
from fit import welded
from kit import Part

def islands(P, T):
    tl = welded(P, T); n = tl.max() + 1
    lo = np.full((n, 3), 9.); hi = np.full((n, 3), -9.); np.minimum.at(lo, tl, P[T].min(1)); np.maximum.at(hi, tl, P[T].max(1))
    return tl, (lo + hi) / 2, hi - lo, lo, hi

def main(car, donor, dz, out, box=(.62, .30, 1.15, 2.22, 3.12)):
    X, Y0, Y1, Z0, Z1 = box
    A = pack.read(car); B = pack.read(donor)
    Pa, Na, Ca, Ma, Ua, Ta = A["body"]; Pb, Nb, Cb, Mb, Ub, Tb = B["body"]
    def pick(P, T, shift):
        tl, c, s, lo, hi = islands(P, T); c = c + (0, 0, shift); lo = lo + (0, 0, shift); hi = hi + (0, 0, shift)
        ok = (np.abs(c[:, 0]) < X) & (c[:, 1] > Y0) & (c[:, 1] < Y1) & (c[:, 2] > Z0) & (c[:, 2] < Z1) & (s.max(1) < .65) & (lo[:, 1] > Y0 - .1)
        return np.isin(tl, np.nonzero(ok)[0])
    gone = pick(Pa, Ta, 0); take = pick(Pb, Tb, dz)
    vb = np.unique(Tb[take].ravel()); remap = -np.ones(len(Pb), int); remap[vb] = np.arange(len(vb))
    Pn = Pb[vb] + (0, 0, dz); Tn = remap[Tb[take]]
    body = Part("body")
    body.ch.append((Pa, Na, Ca, Ma.astype(np.int32), Ua, Ta[~gone]))
    body.ch.append((Pn, Nb[vb], Cb[vb], Mb[vb].astype(np.int32), Ub[vb], Tn))
    o = {}
    for name, (p, n, c, m, u, t) in A.items():
        if name == "body": o[name] = body; continue
        q = Part(name); q.ch.append((p, n, c, m.astype(np.int32), u, t)); o[name] = q
    pack.write(out, o)
    print("took out", int(gone.sum()), "tris; brought in", int(take.sum()), "tris")

if __name__ == "__main__":
    a = sys.argv[1:]
    main(a[0], a[1], float(a[2]), a[3], tuple(map(float, a[4:9])) if len(a) >= 9 else (.62, .30, 1.15, 2.22, 3.12))
