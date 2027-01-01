"""The people of the city's services: patrol officers, paramedics, firefighters, a tactical team and two detectives.

Everyone is made the way the street's people are (people.py): one of the two base sculpts, their own face, build, skin and
hair. What they wear is sewn in duty.py and modelled in gear.py. An outfit is a pack of its own; a second outfit of the same
person (LOOKS) has the same body and points at the first one's face maps.

Every name, badge and patch here is made up for Redline.
"""
NAVY, DEEP, MIDNIGHT = (0.030, 0.042, 0.090), (0.022, 0.027, 0.046), (0.019, 0.024, 0.046)
BLACK_, TAN_, GREY_, IVORY = (0.022, 0.022, 0.025), (0.43, 0.31, 0.165), (0.21, 0.215, 0.23), (0.72, 0.69, 0.62)

# who: base, ancestry, age, height m, kg, skin depth, warmth, hair, beard, face, eyes
def folk(P):
    crop_, coil, tied, STUB, long_ = (P[k] for k in ("crop_", "coil", "tied", "STUB", "long_")); BROWN, BLACK, DARK, CHESTNUT, GINGER, FAIR = (P[k] for k in ("BROWN", "BLACK", "DARK", "CHESTNUT", "GINGER", "FAIR"))
    return dict(
        officer_m1=("teo", "european", 34, 1.83, 88, .20, .2, crop_(BROWN, 8), None, dict(nose_wide=-.2, face_long=.2), "blue"),
        officer_f1=("mara", "african", 33, 1.68, 68, .80, .3, tied(BLACK), None, dict(nose_wide=-.3), "brown"),
        officer_m2=("teo", "african", 45, 1.77, 92, .84, .2, coil(3.5, fade=.7), STUB(BLACK, .15), dict(nose_wide=-.2), "dark"),
        medic_m1=("teo", "eastern", 33, 1.75, 76, .26, .5, crop_(BLACK, 11), None, None, "brown"),
        medic_f1=("mara", "european", 31, 1.67, 64, .20, .2, tied(CHESTNUT, 170), None, None, "green"),
        fire_m1=("teo", "european", 37, 1.82, 90, .24, .3, crop_(GINGER, 8), STUB(GINGER), None, "hazel"),
        fire_m2=("teo", "african", 26, 1.79, 84, .74, .3, coil(5, fade=1.0), None, dict(nose_wide=-.2), "dark"),
        swat_m1=("teo", "european", 35, 1.85, 92, .22, .3, crop_(BROWN, 5), dict(kind="none"), None, "blue"),
        swat_m2=("teo", "latin", 31, 1.78, 84, .44, .5, crop_(BLACK, 5), dict(kind="none"), None, "brown"),
        detective_m1=("teo", "southern", 54, 1.78, 86, .36, .4, crop_(DARK, 10, recede=.5, grey=.5), STUB(DARK, .5), None, "brown"),
        detective_f1=("mara", "latin", 44, 1.66, 63, .34, .4, long_(DARK, -78, .35, tuck=.8), None, None, "brown"))


SURNAME = dict(officer_m1="HOLLOWAY", officer_f1="BAPTISTE", officer_m2="TREMBLE", medic_m1="NAKADA", medic_f1="FENWICK", fire_m1="GALLOWAY", fire_m2="OKONJO", swat_m1="S-11", swat_m2="S-14")
duty = lambda colour: ("duty", colour)                                                                         # noqa: E731
OUTFITS = dict(
    officer_m1=dict(top=[("uniform", NAVY)], legs=("chinos", MIDNIGHT), shoes=duty(BLACK_), gear="patrol"),
    officer_f1=dict(top=[("uniform", NAVY)], legs=("chinos", MIDNIGHT), shoes=duty(BLACK_), gear="patrol"),
    officer_m2=dict(top=[("uniform_s", NAVY)], legs=("chinos", MIDNIGHT), shoes=duty(BLACK_), gear="sergeant"),
    medic_m1=dict(top=[("uniform", MIDNIGHT)], legs=("chinos", DEEP), shoes=duty(BLACK_), gear="medic"),
    medic_f1=dict(top=[("uniform", MIDNIGHT)], legs=("chinos", DEEP), shoes=duty(BLACK_), gear="medic"),
    fire_m1=dict(top=[("turnout", TAN_)], legs=("bunker", TAN_), shoes=duty(BLACK_), gear="turnout_lt"),
    fire_m2=dict(top=[("turnout", TAN_)], legs=("bunker", TAN_), shoes=duty(BLACK_), gear="turnout"),
    swat_m1=dict(top=[("uniform", DEEP)], legs=("chinos", DEEP), shoes=duty(BLACK_), gear="tactical"),
    swat_m2=dict(top=[("uniform", DEEP)], legs=("chinos", DEEP), shoes=duty(BLACK_), gear="tactical"),
    detective_m1=dict(top=[("dress", (0.55, 0.62, 0.72)), ("blazer", GREY_)], legs=("chinos", (0.050, 0.052, 0.060)), shoes=("derby", (0.05, 0.028, 0.018)), gear="detective_tie"),
    detective_f1=dict(top=[("dress", IVORY), ("blazer", (0.034, 0.036, 0.044))], legs=("chinos", (0.034, 0.036, 0.044)), shoes=("loafer", (0.022, 0.02, 0.02)), gear="detective"))
# the same people again in something else: name -> (who, outfit)
LOOKS = {q + "_winter": (q, dict(top=[("jacket", NAVY)], legs=("chinos", MIDNIGHT), shoes=duty(BLACK_), gear="winter" + ("_sgt" if q == "officer_m2" else ""))) for q in ("officer_m1", "officer_f1", "officer_m2")}
LOOKS.update({q + "_station": (q, dict(top=[("crew", DEEP)], legs=("chinos", DEEP), shoes=duty(BLACK_), gear="station")) for q in ("fire_m1", "fire_m2")})

MOUTH = dict(officer_m1=(0.0, 0.0), officer_f1=(1.45, 0.0), officer_m2=(0.55, 0.71), medic_m1=(0.0, 0.0), medic_f1=(1.07, 0.0), fire_m1=(1.33, 0.06), fire_m2=(0.93, 1.2), swat_m1=(0.0, 0.76), swat_m2=(0.0, 0.0), detective_m1=(0.0, 0.98), detective_f1=(1.57, 2.2))
AREA = dict(officer_m1=(0.5, 0.43, 3.13), officer_f1=(1.03, 0.0, 4.6), officer_m2=(0.79, 0.26, 2.94), medic_m1=(0.39, 0.59, 3.13), medic_f1=(0.91, 0.0, 3.06), fire_m1=(0.5, 0.0, 1.59), fire_m2=(0.57, 0.17, 1.92), swat_m1=(0.57, 1.03, 2.94), swat_m2=(0.33, 1.32, 3.0), detective_m1=(0.6, 1.05, 2.98), detective_f1=(1.01, 0.0, 4.13))
CHIN = dict(officer_m1=(1.58, 0.1, -0.99, 0.85, 0.34), officer_f1=(2.18, 0.1, -1.9, 0.85, 0.25), officer_m2=(1.83, 0.1, -1.1, 0.85, 0.25), medic_m1=(1.65, 0.1, -1.07, 0.85, 0.25), medic_f1=(2.22, 0.1, -1.9, 0.85, 0.49), fire_m1=(2.42, 0.1, -1.79, 0.85, 0.25), fire_m2=(1.86, 0.1, -1.44, 0.85, 0.85), swat_m1=(1.51, 0.1, -0.76, 0.85, 0.25), swat_m2=(1.5, 0.1, -0.82, 0.85, 0.52), detective_m1=(1.1, 0.1, -0.5, 0.85, 1.87), detective_f1=(2.25, 0.1, -1.46, 0.85, 0.25))


def join(P):
    """Adds everyone to people.py's PEOPLE (P: its names)."""
    import copy
    import numpy as np
    for n, (base, look, age, height, kg, depth, warm, hair, beard, face, eyes) in folk(P).items():
        w = P["street"](n, base, look, age, height, kg, depth, warm, hair, dict(OUTFITS[n], buttons=(0.03, 0.03, 0.04)), beard, face, eyes); w["extras"] = dict(gear=OUTFITS[n]["gear"], who=n); w["look"] = look
        if n == "medic_f1": w["scalp"] = None      # her own: a borrowed one shows darker roots
        b = w["body"]; tall = height * 1000; real = 218 + 0.06 * (tall - 1629) if base == "mara" else 232 + 0.06 * (tall - 1756); b.setdefault("head", float(np.clip(real / (231 / 1800 * tall) - 1, 0, 0.055) + 0.022))      # as people.py does for the street
        if base == "mara": b["shoulders"] = b.get("shoulders", 0.0) - 0.75; b["arms"] = b.get("arms", 0.0) - 0.8
        else: b["shoulders"] = b.get("shoulders", 0.0) - 0.20; b["muscle"] = 0.25; b["belly"] = min(b.get("belly", 0), 0.35 if age > 40 else 0.15)      # fit for the work
        f = w["face"]; a = AREA.get(n, (0, 0, 0)); m = MOUTH.get(n, (0, 0)); c = CHIN.get(n, (0, 0, 0, 0, 0)); f.update(mouth_back=m[0], mouth_back_low=m[1] + a[1], mouth_area=a[0], chin_back=a[2] + c[0], chin_slim=c[1], chin_soft=c[2], chin_round=c[3], chin_up=c[4])
        w["brow"] = (-1.3, 0.7, 0.95) if base == "mara" else (-1.9, 0.3, 1.0); f["corners"] = f.get("corners", 0) + 1.0      # at ease, not worried
        f["cheek_bone"] = min(f.get("cheek_bone", 0), 0.0); f["nose_wide"] = float(np.clip(f["nose_wide"], -0.8, 0.9)); f["nose_tip"] = float(np.clip(f["nose_tip"], -0.9, 0.3)); f["jaw_square"] = float(np.clip(f["jaw_square"], -1, 0.5))
        P["PEOPLE"][n] = w
    for n, (who, wear) in LOOKS.items():
        w = copy.deepcopy(P["PEOPLE"][who]); w["wear"] = dict(wear); w["extras"] = dict(gear=wear["gear"], who=who); w["face_of"] = who; w["scalp"] = w.get("scalp") or who; w["eye"] = w.get("eye") or who
        if "winter" in wear["gear"]: w["extras"]["hat"] = ("watch", (0.019, 0.025, 0.048))
        P["PEOPLE"][n] = w
