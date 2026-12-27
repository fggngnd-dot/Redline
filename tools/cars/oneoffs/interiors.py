"""Round 6: cabin colours and materials by period, laid over the specs' own cabin numbers.

The 1964-1990 cars mostly came out black on black: seats, dash, carpet and wheel all the same dark plastic. Real
cars of those years were trimmed to a colour: the seats, door cards, carpet, the top of the dash and often the
steering wheel and column all in one family ("colour-keyed"), in vinyl with a slight sheen, leather, or (from the
late 1970s) a matte velour or tweed cloth. Each car here gets the colour family its maker, year and use would have
sold it with. sheen: gloss of the seat covering (0 cloth/velour, ~.3 leather, ~.45 vinyl); dsheen: the dash top.
"""

VINYL, LEATHER, CLOTH = .45, .30, 0.

CABS = {
    # 1964 Holloway coupe: navy leather, navy carpet, a navy padded dash top
    "marcade-flyer": dict(cab=dict(lea=(.07, .10, .22), sheen=LEATHER, carpet=(.06, .08, .17), dtop=(.06, .085, .17), dsheen=.25)),
    # 1966 luxury convertible: parchment leather with a dark blue dash, carpet and wheel
    "lincoln-ghost": dict(cab=dict(lea=(.78, .72, .58), sheen=LEATHER, carpet=(.08, .10, .20), dtop=(.10, .13, .24), dsheen=.3),
                          steer=dict(rim=("gloss", (.10, .13, .24)))),
    # 1968 big Halden: oxblood leather, oxblood carpet and dash top
    "night-mayor": dict(cab=dict(lea=(.30, .055, .045), two=(.36, .075, .06), sheen=LEATHER, carpet=(.19, .035, .03), dtop=(.20, .04, .035), dsheen=.3),
                        steer=dict(rim=("gloss", (.22, .045, .04)))),
    # 1970 muscle car: white vinyl buckets, black dash and carpet (the common order on an orange car)
    "fireball": dict(cab=dict(lea=(.80, .78, .72), sheen=VINYL, carpet=(.035, .035, .038))),
    # 1971 land yacht: red already; the dash top joins it
    "calloway-yacht": dict(cab=dict(sheen=VINYL, dtop=(.30, .065, .08), dsheen=.35)),
    # 1972 hearse: charcoal cloth, grey dash top
    "packwood-ashgrove": dict(cab=dict(lea=(.30, .30, .32), sheen=CLOTH, dtop=(.20, .20, .22), carpet=(.12, .12, .13))),
    # 1972 pickup: saddle vinyl bench, painted dash with a saddle top, rubber floor mat
    "stockyard-bull": dict(cab=dict(lea=(.44, .27, .13), sheen=VINYL, dtop=(.34, .21, .11), dsheen=.3, carpet=(.06, .06, .06)),
                           steer=dict(rim=("gloss", (.34, .21, .11)))),
    # 1973 camper pickup: teal vinyl, teal top and carpet
    "kessick-wayfarer": dict(cab=dict(sheen=VINYL, dtop=(.07, .25, .25), dsheen=.3, carpet=(.07, .18, .18))),
    # 1974 cab: hard-wearing grey vinyl, grey top, black rubber floor
    "tangle-taxi": dict(cab=dict(lea=(.32, .30, .27), sheen=VINYL, dtop=(.17, .165, .155), carpet=(.06, .06, .06))),
    # 1976 drag car: black vinyl with its gold stripes, as built; only the sheen
    "hustle-street": dict(cab=dict(sheen=VINYL)),
    # 1977 V12 wedge: tan leather, tan carpet; dash top stays black against glare
    "holloway-spectre": dict(cab=dict(sheen=LEATHER, carpet=(.26, .16, .09))),
    # 1977 first hatch: brown tweed, brown top
    "sorano-komachi": dict(cab=dict(sheen=CLOTH, dtop=(.20, .14, .09))),
    # 1979 4x4: blue vinyl, blue top and carpet
    "snowbird": dict(cab=dict(lea=(.16, .20, .30), sheen=VINYL, dtop=(.12, .16, .26), dsheen=.3, carpet=(.09, .12, .21))),
    # 1981 government truck: grey vinyl and a grey top, black rubber floor
    "ironside": dict(cab=dict(lea=(.27, .27, .28), sheen=VINYL, dtop=(.15, .15, .16), carpet=(.05, .05, .05))),
    # 1984 sleeper: blue-grey velour, the 1980s colour
    "south-shoar": dict(cab=dict(lea=(.28, .31, .38), two=(.21, .24, .31), sheen=CLOTH, dtop=(.15, .17, .22), carpet=(.13, .15, .20))),
    # 1987 fastback: grey cloth with red inserts, grey carpet and top
    "halden-brawler-87": dict(cab=dict(lea=(.24, .24, .26), sheen=CLOTH, dtop=(.11, .11, .12), carpet=(.12, .12, .13))),
    # 1989 limousine: champagne leather, a matching dash top
    "calloway-limo": dict(cab=dict(sheen=LEATHER, dtop=(.34, .29, .23), dsheen=.25)),
    # 1990 kei truck: light grey cloth, grey top
    "sorano-tenbin": dict(cab=dict(lea=(.33, .35, .39), sheen=CLOTH, dtop=(.20, .21, .23))),
}


def apply(S):
    o = CABS.get(S.get("id"))
    if not o: return S
    S["cab"] = {**S["cab"], **o.get("cab", {})}
    if "steer" in o:
        st = dict(o["steer"])
        if isinstance(st.get("rim"), tuple) and st["rim"][0] == "gloss":
            from car import GLOSS
            st["rim"] = GLOSS(st["rim"][1])
        S["steer"] = {**S.get("steer", {}), **st}
    return S
