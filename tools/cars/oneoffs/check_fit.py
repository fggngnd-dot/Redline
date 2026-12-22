"""Runs the cars' own wheel check (tools/cars/check_wheels.py) on the one-offs' packs.

    python check_fit.py [ids...]

Each tyre is swept through full lock, full bump and full droop (wheelfit.json gives each car its
steering lock and suspension travel) and must not pass through the body. The packs are RLCARPK3,
so they are read here (pack.read) rather than by check_pack.py. Needs numpy only.
"""
import json, math, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "../../..")
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, ".."))
import pack
import check_wheels as cw


# Cars whose wings stand clear of the wheels on their own stays (1931): the tyre top sits well under a
# fender that rides higher than the check's 12 cm band, so only the clip test applies to them.
OPEN_WINGS = {"blew-island"}


def design(F, inc, fit):
    slug = F["slug"]; m = re.search(r'"%s".*?frontSpringHz = ([\d.]+)f; d.physics.rearSpringHz = ([\d.]+)f' % re.escape(slug), inc, re.S)
    zf = F["length"] / 2 - F["frontOverhang"]
    d = dict(slug=slug, frontAxleZ=zf, rearAxleZ=zf - F["wheelbase"], wheelRadius=F["wheelRadius"], tyreWidth=F["tyreWidth"], frontTrack=F["frontTrack"], rearTrack=F["rearTrack"],
             rearWheelRadius=F["rearWheelRadius"], rearTyreWidth=F["rearTyreWidth"], frontSpringHz=float(m.group(1)), rearSpringHz=float(m.group(2)))
    d.update(fit); return d


def main(ids):
    inc = open(os.path.join(ROOT, "game/src/OneOffCars.inc")).read(); fit = json.load(open(os.path.join(HERE, "wheelfit.json"))); bad = 0
    import glob
    built = {}
    for j in glob.glob(os.path.join(ROOT, "assets/cars/*/*.json")):
        F = json.load(open(j))
        if "id" in F and "frontTrack" in F: built[F["id"]] = (F, j[:-5])
    for i in ids or sorted(fit):
        F, base = built[i]; slug = F["slug"]; P = pack.read(base + ".carpack")["body"][0]
        ok, clip, proud, notes = cw.check(design(F, inc, fit[i]), P)
        if i in OPEN_WINGS: ok = clip <= cw.CLIP_MM; notes = [n for n in notes if "proud" not in n]
        bad += not ok
        print("%-44s %s  deepest clip %3.0f mm, tyre past fender %4.0f mm  (lock %g deg, bump %.0f mm)" % (slug, "ok  " if ok else "FAIL", clip, proud, fit[i]["maxSteerDegrees"], 1000 * cw.travel_of(design(F, inc, fit[i]), True)[0]))
        for n in notes[-3:] if not ok else []: print("    " + n)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
