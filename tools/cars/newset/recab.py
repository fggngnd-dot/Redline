"""Raises a handed-over car's own cabin to the detail raise's level (batch 1: the traffic cars), keeping what makes it
that car: its seats, dash, console, wheel and door cards keep their shapes and their colours; what changes is what
they're made of and the finish on them.

  recab.py SLUG NEAR_IN NEAR_OUT [--parts PARTS]

  * Every plain surface inside the cabin gets a trim code (the pack's PLAIN vertex with uv.y -1 and uv.x = code, as
    the era cabin kit's parts carry it; the lit shaders lay the material on in the car's own frame, see
    game/src/Surfaces.h CarTrim): the seats the car's cloth or leather scan (bolsters one, the inserts the other,
    told apart by the model's own two tones), the floor carpet, the dash top soft-touch, the dash face, console and
    pillars moulded plastic, the headliner cloth, the wheel's rim leather worn by hands at ten to two, the door
    cards soft-touch over a cloth or leather insert over moulded plastic.
  * Its colours are brought into the range the cabins' exposure expects (pack colours are sRGB: a near-white seat
    insert read as a lamp once the cabin exposure opened up), keeping each tone's hue.
  * The seats' own seams get twin-needle stitching (oneoffs/trim.py seam_stitch), the car's thread colour.
  * A vertex shared by two surfaces of different trim is split, so no trim code is ever blended across a face.

Nothing of the car's shape is taken away and nothing outside the cabin changes. Each car's choices are in SPECS below
(make and era: what its seats are covered in, its thread, how dark its plastics run).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "oneoffs"))
import numpy as np  # noqa: E402
import pack  # noqa: E402
import trim as TR  # noqa: E402
from kit import Part  # noqa: E402

PLAIN = 0
KEEP = 32   # added to a code: the trim goes on, the model's own colour stays (coloured inserts)
# trim codes (game/src/Surfaces.h CarTrim; the shader draws 7-11 itself)
LEATHER, WORN, SUEDE, CARPET, VINYL, CLOTH, MOULDED, SOFT, BRUSHED, MESH, CARBON = range(1, 12)
SATIN = 14      # a mirror-chrome console made satin (brushed) metal in its own colour
HEAD_OWN = 15   # the headliner in its own (plain) colour: cloth, or the finer suede nap on a light roof
HEADLINER = 13  # the roof's inside drawn in the body's paint (it took each car's colour): made the headliner's cloth
GLOSS = 12  # not a trim: the part in a full clear coat (uv (0, -2)), a painted trim panel's gloss

# Per car: seat covers (bolster, insert), thread, the darkest and lightest a cabin tone may be (sRGB), carpet tone.
SPECS = {
    # Hoshida Serene: the plain family sedan, 2016. Grey herringbone cloth seats, cloth insert, soft dash.
    "toyoyo-calmly": dict(seat=(CLOTH, SUEDE), band=LEATHER, crease=44.0, stitch_min=.012, thread=(.66, .63, .56), lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                          name="Serene", make="Hoshida", year=2016, price="mid", cluster=(.75, .90, 1.0),
                          cabx=dict(screen="none", vents="band", dials="flat", climate="buttons"),
                          steer=dict(style="airbag", r=.185, rim=(0, (.10, .10, .105), 1.0012, -1.), mark="H")),
    # Sorano Pace: the compact, 2019. Black cloth with suede-like inserts, red stitching.
    "hondont-civic-duty": dict(seat=(CLOTH, SUEDE), band=GLOSS, thread=(.62, .12, .10), lo=.05, hi=.62, carpet=.11, wheel=LEATHER,
                               name="Pace", make="Sorano", year=2019, price="mid", wheel_shape="flatbottom", cluster=(1.0, .30, .22), shifter="manual", gears="123456",
                               cabx=dict(screen="none", vents="rect", dials="digital", climate="knobs", glow=(.85, .20, .10), dtop=(.10, .10, .105), dlow=(.11, .11, .115), gsur=(.12, .12, .125)),
                               steer=dict(style="airbag", r=.178, rim=(0, (.08, .08, .085), 1.0012, -1.), seam=(.62, .12, .10), mark="S")),
    # Halden Brawler (traffic): leather, worn on the driver's entry side.
    "dodgy-chargeback": dict(seat=(LEATHER, LEATHER), band=GLOSS, crease=50.0, cluster=(1.0, .70, .35), thread=(.85, .36, .12), lo=.05, hi=.62, carpet=.11, wheel=LEATHER),
    # Garland Trailmaster: the big SUV. Leather, contrast stitching.
    "fraud-exploiter": dict(seat=(LEATHER, LEATHER), band=LEATHER, wheel_scale=1.06, cluster=(.85, 1.0, .85), thread=(.55, .50, .42), lo=.05, hi=.62, carpet=.12, wheel=LEATHER),
    # Garland G-1500: the work truck. Vinyl-backed cloth, hard plastics.
    "fraud-f-1500": dict(seat=(VINYL, CLOTH), band=SOFT, wheel_scale=1.08, cluster=(.60, 1.0, .55), thread=(.28, .28, .29), lo=.05, hi=.62, carpet=.11, wheel=VINYL),
    # Albrecht 920 Kestrel: the sports coupe. Leather bolsters, suede inserts.
    "porch-912-carrion": dict(seat=(LEATHER, SUEDE), band=LEATHER, wheel_shape="flatbottom", cluster=(1.0, .85, .55), thread=(.62, .60, .56), lo=.05, hi=.62, carpet=.10, wheel=LEATHER),
    # Rhenwald R5: the executive saloon. Leather throughout.
    "bmv-5-serious": dict(seat=(LEATHER, LEATHER), band=LEATHER, headliner=(.62, .58, .50), cluster=(1.0, .55, .25), thread=(.48, .46, .42), lo=.05, hi=.62, carpet=.11, wheel=LEATHER),
    # Voltaic Lumen: the EV. Synthetic leather (vinyl), light.
    "tezla-model-ex": dict(seat=(LEATHER, LEATHER), band=SOFT, headliner=(.70, .70, .68), wheel_shape="squircle", cluster=(.55, .80, 1.0), thread=(.50, .50, .50), lo=.05, hi=.62, carpet=.12, wheel=LEATHER),
    # --- batch 2 ---
    # Checkered Metro Cab: the 1978 taxi. Pleated vinyl bench left as vvslov made it (glossy: every trim scan is matte
    # and turned the dark navy bench pale grey in the sun), hard rim on chrome spokes, warm-lit round dials;
    # no stitching (its pleats are heat-welded).
    "checkered-metro-cab": dict(seat=(0, 0), stitches=False, front_bench=True, band=VINYL, keep_shelf=True, tint=(.60, .64, .78), thread=(.10, .10, .11), lo=.05, hi=.62, carpet=.10, wheel=VINYL,
                                cluster=(1.0, .86, .60), valley_run=.60),
    # Redfield Marshal: the 2008 police sedan. Hard-wearing dark cloth up front, a moulded plastic prisoner bench in
    # the back, hard plastics, a thin hard rim; its own police laptop and switch console stay as vvslov made them.
    "redfield-marshal": dict(seat=(CLOTH, CLOTH), rear_seat=MOULDED, band=SOFT, thread=(.20, .20, .21), lo=.05, hi=.62, carpet=.10,
                             wheel=SOFT, tint=(.62, .68, .80), cluster=(1.0, .55, .30)),
    # Hoshida Serene Hybrid Cab: the Serene's cabin with a fare tablet and meter (kept as vvslov made them); the
    # Serene's trim, seats wiped down more often: no wear.
    "hoshida-serene-hybrid-cab": dict(seat=(CLOTH, SUEDE), band=LEATHER, crease=44.0, stitch_min=.012, thread=(.66, .63, .56), lo=.05, hi=.62,
                                      carpet=.12, wheel=LEATHER, cluster=(.75, .90, 1.0)),
    # Hoshida Haven Access Cab: the wheelchair-access van cab. Wipe-clean hide seats, soft-touch dash, the van's
    # bigger wheel; its fare tablet and meter as vvslov made them.
    "hoshida-haven-access-cab": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.40, .40, .41), lo=.05, hi=.62, carpet=.26,
                                     wheel=LEATHER, wheel_scale=1.06, cluster=(.80, .92, 1.0), floor=.21,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True),
    # Halden Brawler Pursuit: the Brawler on patrol. Hard-wearing black cloth up front, a moulded prisoner bench,
    # the satin console; its laptop and radio stack as vvslov made them.
    "dodgy-chargeback-pursuit": dict(seat=(CLOTH, CLOTH), rear_seat=MOULDED, band=SOFT, thread=(.22, .22, .23), lo=.05, hi=.62, carpet=.10,
                                     wheel=LEATHER, cluster=(1.0, .70, .35)),
    # Garland Trailmaster Pursuit: the SUV on patrol. Same duty kit as the Brawler, but its own cream roof lining
    # and grey cloth; the plain dials keep a cool white light.
    "garland-trailmaster-pursuit": dict(seat=(CLOTH, CLOTH), rear_seat=MOULDED, band=SOFT, thread=(.26, .26, .27), lo=.05, hi=.62, carpet=.11,
                                        wheel=LEATHER, cluster=(.85, .95, 1.0), headliner=(.66, .63, .56)),
    # Econo-Lie ambulance (the Haulmate's cab): wipe-clean vinyl seats, the crew's radio head and mic under the dash,
    # the run sheets on a clipboard on the passenger's side of the dash.
    "fraud-econo-lie-ambulance": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.70, .72, .76), lo=.05, hi=.62, carpet=.26,
                                      wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Garrity 3500 parcel van (the same heavy cab): grey cloth seats worn on the driver's entry side, a handheld
    # scanner docked on the dash, the day's manifests on a clipboard.
    "garrity-3500-parcel": dict(seat=(CLOTH, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
                                wheel=SOFT, cluster=(1.0, .80, .45), gear=("scanner", "clipboard"), floor=.50, dash_fill=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Garland Haulmate work van (the heavy cab as a tradesman's van): hard-wearing grey cloth, the job sheets on the
    # dash, a two-way radio for the yard.
    "garland-haulmate-work-van": dict(seat=(CLOTH, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
                                      wheel=SOFT, cluster=(.85, .95, 1.0), gear=("clipboard",), clip_at=(-.10, .07, -.30), clip_paper=(.64, .62, .55), floor=.50, dash_fill=True, dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Garrity 3500 prisoner transport (same cab): wipe-clean vinyl up front, the radio head and the escort's
    # paperwork; the cell behind stays as vvslov made it.
    "garrity-3500-prisoner-transport": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.26, .26, .27), lo=.05, hi=.62, carpet=.26,
                                            wheel=SOFT, cluster=(1.0, .80, .45), gear=(), floor=.50, dash_fill=True, dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Chevrolay Excess 3500 removal van (same cab): worn cloth, the inventory sheets on a clipboard.
    "chevrolay-excess-3500-removal-van": dict(seat=(CLOTH, WORN), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
                                              wheel=SOFT, cluster=(.85, .95, 1.0), gear=("clipboard",), clip_at=(.12, -.06, .40), clip_paper=(.70, .69, .65), floor=.50, dash_fill=True, dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Freightlurker Roadhog 590: the long-haul cab-over. Its tan tuck-and-roll vinyl, cream roof, wood-rim wheel and
    # brown trim all kept; the CB radio head under the dash.
    "freightlurker-roadhog-590": dict(seat=(VINYL, LEATHER), band=SOFT, thread=(.62, .55, .44), lo=.05, hi=.66, carpet=.22,
                                      wheel=LEATHER, cluster=(1.0, .80, .45), headliner=(.70, .67, .60), gear=(), floor=1.13, roof=4.0),
    # Elgone Pelicant street sweeper: the two-wheel (right-hand sweep side) cab in its own yellow; heavy.py's dials
    # opened, wipe-clean vinyl seats, the brush controls left as vvslov made them.
    "elgone-pelicant-sweeper": dict(z1=1.90, seat=(VINYL, VINYL), band=SOFT, thread=(.26, .26, .27), lo=.05, hi=.62, carpet=.22,
                                    wheel=SOFT, cluster=(.85, .95, 1.0), dials=True, gear=(), keep_floor=True, floor=1.21,
                                    mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Pierced Arrogant XT pumper: the fire engine's cab. Black vinyl crew seats, the red stitch kept; the fire radio
    # head under the dash and the run sheet on the officer's side.
    "pierced-arrogant-xt-pumper": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.60, .10, .08), lo=.05, hi=.62, carpet=.22,
                                       wheel=SOFT, cluster=(1.0, .80, .45), gear=(), body_part="cab", floor=1.06, dash_top_even=True, roof=4.0, headliner_code=False,
                                       mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Mister Melty soft-serve step van: the ice-cream van's turquoise and cream cabin kept as it is; wipe-clean vinyl,
    # the order pad on a clipboard.
    "mister-melty-soft-serve-step-van": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.80, .78, .72), lo=.05, hi=.66, carpet=.22,
                                             wheel=SOFT, cluster=(.85, .95, 1.0), gear=(), keep_floor=True, keep_gain=.85, wheel_gain=.85, floor=.77, roof=4.0, headliner_code=False, footwell_wall=False,
                                             mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Lenco-Motive Barecat armoured car: the crew cab of a cash-in-transit truck. Black ballistic-nylon cloth up
    # front, moulded troop benches in the back, the crew radio under the dash; its switch panels as vvslov made them.
    "lenco-motive-barecat-armoured-car": dict(seat=(CLOTH, CLOTH), rear_seat=MOULDED, band=SOFT, thread=(.20, .20, .21), lo=.05, hi=.62,
                                              carpet=.20, wheel=SOFT, cluster=(1.0, .80, .45), gear=(), stitches=False,
                                              mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Garland Haulmate Passenger (the shuttle van, same cab): blue-grey cloth, a pale roof lining, the dispatch radio
    # and the day's pick-up sheet.
    "garland-haulmate-passenger": dict(seat=(CLOTH, CLOTH), band=SOFT, thread=(.30, .31, .34), lo=.05, hi=.62, carpet=.26,
                                       wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True,
                                       headliner=(.68, .68, .66),
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # Prairie Coach Metroline 40, the city bus: the blue moquette seat covers go by their colour (the saloon's seats
    # aren't in the .parts), grey shells moulded, the saloon's glossy floor kept; the driver's radio and the farebox.
    "prairie-coach-metroline-40": dict(seat=(CLOTH, CLOTH), band=SOFT, thread=(.25, .25, .26), lo=.05, hi=.62, carpet=.20,
                                       wheel=SOFT, cluster=(.85, .95, 1.0), z0=-6.0, floor=.49, seat_rgb=(.15, .31, .50),
                                       seat_rgb_tol=.09, keep_floor=True, gear=("radio", "farebox"), stitches=False,
                                       dials=True, floor_lift=.16, headliner_code=False),
    # Prairie Coach Scholar (Vision) school bus: the green bench seats wipe-clean vinyl in their own colour, the
    # ribbed aisle kept; the driver's radio and the route sheet on a clipboard.
    "blue-bored-vision-school-bus": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.20, .30, .26), lo=.05, hi=.62, carpet=.20,
                                         wheel=SOFT, cluster=(.85, .95, 1.0), z0=-5.6, floor=.77, seat_rgb=(.11, .25, .20),
                                         seat_rgb_tol=.07, keep_floor=True, gear=("radio", "clipboard"), dials=True, floor_lift=.14, headliner_code=False,
                                         keep_gain=.72, roof=3.4, wheel_gain=.70),
    # Fraud G-1500 Ridgeback: the dressed-up pickup. Saddle-tan hide inserts in black bolsters with amber thread,
    # the wood console and the tan-and-black wheel as vvslov made them.
    "fraud-f-1500-ridgeback": dict(seat=(LEATHER, LEATHER), band=LEATHER, thread=(.80, .48, .16), crease=44, lo=.05, hi=.62,
                                   carpet=.11, wheel=LEATHER, cluster=(.85, .95, 1.0), headliner=(.66, .63, .56)),
    # batch 5: the city's work trucks. The medium-duty conventional cab (rear packer, patcher, plow, rollback, bucket
    # truck) is one shared cabin: hard-wearing grey cloth inserts in vinyl bolsters, rubber mats over the carpet, and
    # each truck's own working kit on the dash.
    # Autoscar Xpeditious rear packer (the garbage truck): the route sheet on a clipboard, the crew radio.
    "autoscar-xpeditious-packer": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, gear=("radio", "clipboard")),
    # Internationale Workstir patcher (the pothole truck): the job sheet and the radio.
    "internationale-workstir-patcher": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, gear=("radio", "clipboard")),
    # Internationale Snowstir 7400 plow: the salt route sheet and the yard radio.
    "internationale-snowstir-7400-plow": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, gear=("radio", "clipboard")),
    # Garland G-650 rollback (the tow truck): the tow sheet on a clipboard, the dispatch radio.
    "fraud-f-650-rollback": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, gear=("radio", "clipboard")),
    # Garland G-750 bucket truck (the line crew's): the work order and the crew radio.
    "fraud-f-750-halt-tek-bucket": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, gear=("radio", "clipboard")),
    # Hollis Overhand 28 front loader and Sidewinder 28 recycling truck: the low-entry refuse cab-over, wipe-clean
    # vinyl for a crew in and out all day, the route tablet's radio.
    "hollis-overhand-28": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.26, .26, .27), lo=.05, hi=.62, carpet=.22, wheel=SOFT,
                               cluster=(.85, .95, 1.0), body_part="cab", floor=1.04, roof=4.0, gear=("radio",), dash_top_even=True, dash_top_dy=.15,
                               mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    "hollis-sidewinder-28": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.26, .26, .27), lo=.05, hi=.62, carpet=.22, wheel=SOFT,
                                 cluster=(.85, .95, 1.0), body_part="cab", floor=1.04, roof=4.0, gear=("radio",), dash_top_even=True, dash_top_dy=.15,
                                 mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Halberd Skyline 107 ladder truck: the pumper's fire cab (its tilt cab its own piece), black vinyl crew seats
    # with the red stitch, the fire radio.
    "halberd-skyline-107": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.60, .10, .08), lo=.05, hi=.62, carpet=.22,
                                wheel=SOFT, cluster=(1.0, .80, .45), gear=(), body_part="cab", floor=1.06, dash_top_even=True, dash_top_dy=.15, dash_low=SOFT, roof=4.0, headliner_code=False,
                                mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Fraud Econo-Lie kennel van (animal control, the ambulance's van): wipe-clean vinyl, the call sheet and radio.
    "fraud-econo-lie-kennel-van": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
                                       wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    # batch 7: the trucks met around town. The four TV news trucks sit on the kennel van's box-van chassis (the same
    # cab), so they take its finish; the quarry dump, the mixer and the boom truck share one tall heavy conventional cab
    # (hip 1.745, floor ~1.12): the medium cab's work finish on its own floor. The cabin stops at the dash, .73 ahead of
    # the hip (each truck sits its cab at its own place along the chassis).
    "chevrolay-excess-3500-live-truck-wgn-ope-9": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
        wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True, floor_pan=(.735, .85, 1.10, 2.30, .87, .16), mark_rest=True, game_marks=True,
        dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    "chevrolay-excess-3500-live-truck-eyewitless-7": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
        wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True, floor_pan=(.735, .85, 1.10, 2.30, .87, .16), mark_rest=True, game_marks=True,
        dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    "chevrolay-excess-3500-live-truck-nbsee-5": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
        wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True, floor_pan=(.735, .85, 1.10, 2.30, .87, .16), mark_rest=True, game_marks=True,
        dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    "chevrolay-excess-3500-sng-truck-faux-32": dict(seat=(VINYL, VINYL), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.26,
        wheel=SOFT, cluster=(.85, .95, 1.0), gear=("radio", "clipboard"), floor=.50, dash_fill=True, floor_pan=(.735, .85, 1.10, 2.30, .87, .16), mark_rest=True, game_marks=True,
        dash_top_dy=.08, dash_top_even=True,
        mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT, keep_floor=True, step_well=True, column_cover=True),
    "mack-n-cheese-granite-dump": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62,
        carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=1.08, roof=4.0, mat=(.20, .20, .205), mat_edge=(.40, .40, .405),
        mat_code=SOFT, gear=(), keep_sat=.30, leave_bright=.45, z1=2.70, mark_rest=True, game_marks=True),
    "mcneilus-bueller-bridgemaster-mixer": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62,
        carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=1.08, roof=4.0, mat=(.20, .20, .205), mat_edge=(.40, .40, .405),
        mat_code=SOFT, gear=(), keep_sat=.30, leave_bright=.45, z1=3.00, mark_rest=True, game_marks=True),
    "mani-tex-mex-40124-boom-truck": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62,
        carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=1.08, roof=4.0, mat=(.20, .20, .205), mat_edge=(.40, .40, .405),
        mat_code=SOFT, gear=(), keep_sat=.30, leave_bright=.45, z1=3.80, mark_rest=True, game_marks=True),
    # batch 6: the vans seen in everyday traffic (the mover, the box truck) and the supercars parked at the kerb in
    # the wealthy districts that weren't in batch 4.
    # Garland G-650 Mover 26: the packer's medium cab, a removal crew's; the day's inventory sheet on the dash.
    "garland-g-650-mover-26": dict(card_insert=False, keep_floor=True, seat=(VINYL, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62,
                                   carpet=.22, wheel=SOFT, cluster=(1.0, .80, .45), floor=.93, gear=("radio", "clipboard"),
                                   mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Kazehara Hikari 16 box truck: the tilt cab-over, grey cloth, the delivery sheets on a clipboard.
    "kazehara-hikari-16": dict(seat=(CLOTH, CLOTH), band=SOFT, thread=(.30, .30, .31), lo=.05, hi=.62, carpet=.22, wheel=SOFT,
                               cluster=(.85, .95, 1.0), body_part="cab", floor=.91, roof=4.0, gear=("clipboard",),
                               dash_top_even=True, dash_top_dy=.15, mat=(.20, .20, .205), mat_edge=(.40, .40, .405), mat_code=SOFT),
    # Ashcombe Vesper GT8: the British grand tourer. Hide throughout, cream thread, leather across the dash.
    "ashcombe-vesper-gt8": dict(seat=(LEATHER, LEATHER), band=LEATHER, thread=(.62, .10, .08), wheel=LEATHER, cluster=(1.0, .85, .55),
                                mat_edge=(.34, .04, .04), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # Valdoro Kestrel V10: leather bolsters, suede inserts and wheel, carbon trim.
    "valdoro-kestrel-v10": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), wheel=SUEDE, cluster=(1.0, .85, .55),
                                mat_edge=(.14, .14, .145), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # Voltra E-One: the electric hypercar. Leather and suede, gloss panels, a cold white glow on the gauges.
    "voltra-e-one": dict(card_insert=False, seat=(LEATHER, SUEDE), band=GLOSS, thread=(.66, .68, .72), wheel=LEATHER, cluster=(.75, .90, 1.0),
                         mat_edge=(.14, .14, .145), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # Serafino V12: the front-engined grand tourer. Leather, carbon, the maker's gold thread.
    "serafino-v12": dict(seat=(LEATHER, LEATHER), band=CARBON, thread=(.80, .62, .10), wheel=LEATHER, cluster=(1.0, .80, .45),
                         mat_edge=(.14, .14, .145), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # Valdoro Cuneo 512 (1985): the wedge. Hide seats with deep pleats, leather wheel, amber gauges.
    "valdoro-cuneo-512": dict(seat=(LEATHER, LEATHER), band=LEATHER, thread=(.62, .60, .56), wheel=LEATHER, cluster=(1.0, .80, .45),
                              mat_edge=(.14, .14, .145), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # Ashcombe Apex GT3-R: the race car. Suede shells and wheel, carbon everywhere.
    "ashcombe-apex-gt3-r": dict(seat=(SUEDE, SUEDE), band=CARBON, thread=(.20, .20, .21), wheel=SUEDE, cluster=(1.0, .85, .55),
                                stitches=False, crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.22, .22, .225), mat_edge=(.12, .12, .125), mat_code=SOFT, keep_floor=True, footwell_wall=False, dash_low=SOFT),
    # Redfield Stormhawk 66: the 1966 muscle coupe. Vinyl buckets, a thin plastic wheel, amber gauges.
    "redfield-stormhawk-66": dict(seat=(VINYL, VINYL), band=GLOSS, thread=(.30, .30, .31), wheel=SOFT, cluster=(1.0, .80, .45),
                                  mat_edge=(.14, .14, .145), crease=44, lo=.05, hi=.62, carpet=.12, gear=(), mat=(.06, .06, .065), dash_low=SOFT, toe_board=True),
    # batch 4: supercars (vvslov's own cabins kept; the bay's shared stand-in engine is replaced by rebay.py)
    "falke-one": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.10, .62, .60), crease=44, lo=.05, hi=.62, carpet=.10, wheel=SUEDE,
                      gear=(), mat=(.045, .045, .048), mat_edge=(.03, .26, .26)),
    "falke-c86": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.70, .66, .58), crease=44, lo=.05, hi=.62, carpet=.32, wheel=LEATHER,
                      gear=(), mat=(.11, .11, .125), mat_edge=(.24, .24, .25), footwell_wall=False, dash_low=SOFT, toe_board=True),
    "falke-h8-spyder": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                            gear=(), mat=(.06, .06, .065), mat_edge=(.30, .40, .03), dash_low=SOFT, toe_board=True),
    "lancet-r": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=SUEDE,
                     gear=(), mat=(.06, .06, .065), mat_edge=(.36, .38, .03), dash_low=SOFT, toe_board=True),
    "vargr-v8": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.85, .45, .10), crease=44, lo=.05, hi=.62, carpet=.12, wheel=SUEDE,
                     gear=(), mat=(.06, .06, .065), mat_edge=(.40, .18, .02), dash_low=SOFT, toe_board=True),
    "serafino-lama": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.80, .62, .10), crease=44, lo=.05, hi=.62, carpet=.12, wheel=SUEDE,
                          gear=(), mat=(.06, .06, .065), mat_edge=(.14, .14, .145), dash_low=SOFT, toe_board=True, console_metal=True, console_even=True),
    "valdoro-umbra-v12": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.45, .68, .12), crease=44, lo=.05, hi=.62, carpet=.12, wheel=SUEDE,
                              gear=(), mat=(.06, .06, .065), mat_edge=(.14, .14, .145), dash_low=SOFT, toe_board=True, console_even=True),
    "redfield-stormhawk-gtx": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                                   gear=(), mat=(.06, .06, .065), mat_edge=(.14, .14, .145), dash_low=SOFT, toe_board=True, console_even=True, door_tops=SOFT),
    "redfield-stormhawk-05": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                                  gear=(), mat=(.06, .06, .065), mat_edge=(.14, .14, .145), dash_low=SOFT, toe_board=True, console_even=True, door_tops=SOFT),
    # group 4: vvslov's colours kept; neutral mats until each car's own accent is picked from its sheet
    "lancet-lt": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True),
    "valdoro-kestrel-terra": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True),
    "serafino-aperta": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True, console_metal=True),
    "vargr-longtail": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.55, .30, .75), dash_low=SOFT, toe_board=True),
    "serafino-67-p": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True, console_metal=True),
    "minato-hayate-n6": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.75, .10, .08), dash_low=SOFT, toe_board=True),
    "halcyon-grace": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.72, .40, .16), dash_low=SOFT, toe_board=True, console_metal=True),
    "sovrano-w16": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .10, .08), dash_low=SOFT, toe_board=True, console_metal=True),
    "lancet-s1": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.22, .66, .22), dash_low=SOFT, toe_board=True),
    "minato-hayate-r4": dict(seat=(LEATHER, LEATHER), band=SOFT, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                   gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True),
    "halcyon-turbine": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.62, .60, .56), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                            gear=(), mat=(.06, .06, .065), mat_edge=(.80, .42, .10), dash_low=SOFT, toe_board=True, console_metal=True),
    "falke-k12": dict(seat=(LEATHER, SUEDE), band=CARBON, thread=(.70, .66, .58), crease=44, lo=.05, hi=.62, carpet=.20, wheel=LEATHER,
                      gear=(), mat=(.09, .09, .10), mat_edge=(.24, .24, .25), dash_low=SOFT, toe_board=True),
    "halcyon-seraph": dict(seat=(LEATHER, LEATHER), band=CARBON, thread=(.70, .66, .58), crease=44, lo=.05, hi=.62, carpet=.12, wheel=LEATHER,
                           gear=(), mat=(.06, .06, .065), mat_edge=(.14, .14, .145), dash_low=SOFT, toe_board=True),
    # batch 8: the period traffic of the time travel game's Springfield (1941-55) and the modern limousine. Painted
    # steel dashes in a clear coat, chrome-ringed amber dials, thin hard-plastic rims, pleated vinyl benches (no stitching:
    # heat-welded pleats), rubber or loop carpet; the Laureate in leather over the car's own wood.
    "garland-crestway": dict(seat=(VINYL, VINYL), stitches=False, front_bench=True, band=GLOSS, thread=(.30, .30, .31), wheel=SOFT,
                             cluster=(1.0, .80, .45), crease=44, lo=.05, hi=.62, carpet=.30, gear=(), toe_board=True, keep_floor=True, keep_metal=True, mark_rest=True, game_marks=True),
    "regent-laureate": dict(seat=(LEATHER, LEATHER), band=LEATHER, thread=(.62, .58, .50), crease=50.0, cluster=(.75, .90, 1.0),
                            lo=.05, hi=.62, carpet=.30, wheel=LEATHER, keep_metal=True, keep_floor=True, mark_rest=True, game_marks=True),

}


def _unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def _comps(P, T):
    """Connected pieces of a mesh, welded by position (meshes are split by normals): a label per triangle."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    key = np.round(P / 1e-4).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.ravel()
    e = np.r_[T[:, [0, 1]], T[:, [1, 2]]]
    E = inv[e]
    n = inv.max() + 1
    k, lab = connected_components(coo_matrix((np.ones(len(E)), (E[:, 0], E[:, 1])), shape=(n, n)), directed=False)
    return lab[inv[T[:, 0]]], k


def read_parts(path):
    seats, size = [], None
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == "seat":
            seats.append(np.array([float(v) for v in w[2:5]]))
        elif w[0] == "size":
            size = [float(v) for v in w[1:4]]
    return seats, size


class Cabin:
    """Where the cabin is, from the car's seats (.parts) and its body."""

    def __init__(self, seats, size):
        S = np.array(seats)
        self.front = S[S[:, 2] > S[:, 2].max() - .3]
        self.front_bench = False
        self.rear = S[S[:, 2] < S[:, 2].max() - .3]
        self.hipy = float(S[:, 1].mean())
        self.zf = float(self.front[:, 2].mean())
        self.zr = float(self.rear[:, 2].mean()) if len(self.rear) else self.zf
        self.halfw = size[1] * .5 - .12
        self.floor = self.hipy - .32
        self.roof = self.hipy + .80
        self.z0 = self.zr - .65          # behind the rear bench's back
        self.z1 = self.zf + 1.25         # the dash's front edge at the windscreen
        self.dash = self.zf + .48        # the dash begins (knees)

    def inside(self, Q):
        return (np.abs(Q[:, 0]) < self.halfw) & (Q[:, 1] > self.floor - .12) & (Q[:, 1] < self.roof + .15) & (Q[:, 2] > self.z0) & (Q[:, 2] < self.z1)

    def seat_of(self, lo, hi):
        """Is a piece (box lo..hi) a seat's, or part of one? (In a seat's room, not reaching the floor's width.)"""
        for s in np.r_[self.front, self.rear] if len(self.rear) else self.front:
            r = np.array([.34, 0, .0])
            a = s + (-.34, -.34, -.60)
            b = s + (.34, .72, .52)
            if len(self.rear) and s[2] < self.zf - .3:
                a = s + (-.40, -.34, -.62)
                b = s + (.40, .72, .40)
            if np.all(lo >= a - 1e-3) and np.all(hi <= b + 1e-3):
                return True
            del r
        if len(self.rear):                                    # a bench: one cushion or back across the whole rear row
            a = np.array([self.rear[:, 0].min() - .40, self.hipy - .34, self.zr - .62])
            b = np.array([self.rear[:, 0].max() + .40, self.hipy + .72, self.zr + .50])
            if np.all(lo >= a - 1e-3) and np.all(hi <= b + 1e-3):
                return True
        # a front bench (an old taxi, a pickup: spec front_bench): one cushion or back across the whole front row
        if not self.front_bench:
            return False
        a = np.array([self.front[:, 0].min() - .40, self.hipy - .34, self.zf - .60])
        b = np.array([self.front[:, 0].max() + .40, self.hipy + .72, self.zf + .52])
        if np.all(lo >= a - 1e-3) and np.all(hi <= b + 1e-3):
            return True
        return False


def _lum(C):
    return C @ np.array([.2126, .7152, .0722])


def _tone(C, lo, hi, knee=None):
    """Keeps the model's own colours: only a near-white is eased down under hi (it read as a lamp once the cabin
    exposure opened up) and a pitch black lifted to lo, hue kept. (Round 3 squeezed every tone into lo..hi and the
    cabins came out grey: the coordinator, 12-26 22:10Z, wants vvslov's colours kept.)"""
    L = np.maximum(_lum(C), 1e-4)
    k = hi * .72 if knee is None else knee
    over = np.maximum(L - k, 0)
    Lt = np.where(L > k, k + (hi - k) * (1 - np.exp(-over / max(hi - k, 1e-3))), L)
    Lt = np.where(L < lo, lo * .6 + L * .4, Lt)
    return np.clip(C * (Lt / L)[:, None], 0, 1)


def classify_body(P, N, C, M, U, T, cab, spec):
    """A trim code per triangle of the body (0: leave it as it is)."""
    code = np.zeros(len(T), np.float64)
    cen = P[T].mean(1)
    plain = M[T[:, 0]] == PLAIN
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = _unit(np.cross(B - A, Cc - A))
    fn *= np.sign((fn * N[T].sum(1)).sum(1))[:, None]
    # a coloured trim (wood grain, a painted accent strip, the model's own coloured inserts) stays as the car has it
    Cf = C[T[:, 0]]
    tinted = (Cf.max(1) - Cf.min(1)) > .12
    ins = cab.inside(cen) & plain & ~tinted
    tinted_in = cab.inside(cen) & plain & tinted
    lab, k = _comps(P, T)
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    seat = np.zeros(len(T), bool)
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if not len(idx) or not (ins[idx].any() or tinted_in[idx].any()):
            continue
        Q = P[T[idx].ravel()]
        lo, hi = Q.min(0), Q.max(0)
        if cab.seat_of(lo, hi) and hi[1] > cab.hipy - .05:
            seat[idx] = True
        elif "seat_rgb" in spec and hi[1] - lo[1] < 1.2:
            # a bus's passenger seats aren't in the .parts (only the driver's are): their shells and covers go by
            # the colour vvslov gave them
            mc = np.median(C[T[idx, 0]][:, :3], axis=0)
            if np.abs(mc - np.asarray(spec["seat_rgb"], float)).max() < spec.get("seat_rgb_tol", .12):
                seat[idx] = True
    seat_tinted = seat & tinted_in   # a coloured seat insert: the insert's cover, in its own colour
    seat &= ins
    # seats: the model's lighter tone is the insert, its darker the bolster
    sl = _lum(C[T[:, 0]])
    if seat.any():
        mid = np.median(sl[seat])
        two = seat & (sl > mid + .08)
        code[seat] = spec["seat"][0]
        code[two] = spec["seat"][1]
        if "rear_seat" in spec:   # a police car's moulded plastic rear bench (hosed out, nothing to cut or hide in)
            code[seat & (cen[:, 2] < cab.zf - .30)] = spec["rear_seat"]
    code[seat_tinted] = spec["seat"][1] + KEEP
    rest = ins & ~seat
    # the floor: everything facing up below the seat cushions (a model's floor often sits higher than the seats'
    # nominal floor; coded as moulded plastic, it took the shader's dust and came out in pale clouds)
    floor = rest & (fn[:, 1] > .6) & (cen[:, 1] < cab.hipy - .12)
    if spec.get("toe_board"):
        # the toe board under the dash rises toward the pedals: carpeted with the floor (left moulded, the line where the
        # two met followed the model's coarse triangles in a jagged edge across the footwell)
        floor |= rest & (fn[:, 1] > .20) & (cen[:, 1] < cab.hipy + .08) & (cen[:, 2] > cab.dash - .10) & (cen[:, 2] < cab.z1)
    code[floor] = CARPET
    head = rest & (fn[:, 1] < -.5) & (cen[:, 1] > cab.roof - .15)
    code[head] = HEAD_OWN
    painted_roof = (M[T[:, 0]] == 11) & (fn[:, 1] < -.5) & (cen[:, 1] > cab.roof - .25) & \
        (np.abs(cen[:, 0]) < cab.halfw - .05) & (cen[:, 2] > cab.z0) & (cen[:, 2] < cab.z1)
    if spec.get("headliner_code", True):
        code[painted_roof] = HEADLINER
    chrome_console = (M[T[:, 0]] == 12) & (np.abs(cen[:, 0]) < .16) & (cen[:, 2] > cab.zr + .15) & \
        (cen[:, 2] < cab.z1) & (cen[:, 1] > cab.floor) & (cen[:, 1] < cab.hipy + .40)
    if not spec.get("console_metal"):     # (the Lama's console stays the bright metal vvslov made it)
        code[chrome_console] = SATIN
    if painted_roof.any() and "headliner" not in spec:
        hc = C[T[head, 0]].mean(0) if head.sum() > 20 else np.array([.16, .16, .155])
        spec["headliner"] = tuple(np.clip(hc, .10, .45))     # the model's own headliner tone, a little lifted from black
    other = rest & ~floor & ~head
    dash = other & (cen[:, 2] > cab.dash)
    code[other] = MOULDED
    # the dash top (a van's sits lower against its seats: dash_top_dy; left at .30 the front of it stayed moulded and took
    # the shader's dust, a pale patch with a stepped edge where the two codes met)
    code[dash & (fn[:, 1] > .45) & (cen[:, 1] > cab.hipy + spec.get("dash_top_dy", .30))] = SOFT
    if "dash_low" in spec:
        # the dash's lower half, down by the footwells: moulded takes the shader's kick scuffs below knee height, which
        # tore a supercar's dark under-dash and toe board into jagged pale patches
        code[dash & (cen[:, 1] < cab.hipy + .25)] = spec["dash_low"]
    if spec.get("dash_top_even"):
        # one colour across the dash top: the van's own has a darker patch in the middle with a stair-stepped edge
        # (vertex colours on coarse triangles) that read as a jagged seam once the hole beyond it was closed
        spec["_even"] = dash & (fn[:, 1] > .45) & (cen[:, 1] > cab.hipy + spec.get("dash_top_dy", .30))
    if spec.get("console_even"):
        # the console's sides one finish from the floor up: the toe-board carpet and the dash's lower code both reached
        # onto its sloped front, in big dark triangles and sawteeth along the model's coarse faces
        cs = ins & ~seat & ~floor & ~head & (np.abs(cen[:, 0]) < .17) & (cen[:, 2] > cab.zr) & (cen[:, 2] < cab.z1) & \
            (cen[:, 1] < cab.hipy + .30) & (fn[:, 1] < .6)
        # (and its sloped front where it rises off the floor: the toe board's carpet reached up it in big dark
        # triangles beside the GTX's stick)
        cs |= ins & ~seat & ~head & (np.abs(cen[:, 0]) < .16) & (cen[:, 2] > cab.zf) & (cen[:, 2] < cab.z1) & \
            (cen[:, 1] > cab.floor + .06) & (cen[:, 1] < cab.hipy + .30) & (fn[:, 1] < .9)
        code[cs] = MOULDED
    if spec.get("door_tops"):
        # the door tops and sills face up and took the shader's dust as moulded plastic: pale grey patches where the
        # model is dark; the make's soft-touch finish there instead
        code[other & (fn[:, 1] > .45) & (np.abs(cen[:, 0]) > cab.halfw - .22)] = spec["door_tops"]
    console = other & (np.abs(cen[:, 0]) < .14) & (cen[:, 2] > cab.zr) & (fn[:, 1] > .6) & (cen[:, 1] < cab.hipy + .30)
    code[console] = SOFT                                                          # the armrest, the console's top
    # the coloured bands (the Serene's wood, the Pace's red across the dash and down the console): the make's finish
    # on them (leather, satin, brushed), their own colour kept
    band = tinted_in & ~seat_tinted & ~seat & (cen[:, 2] > cab.zf + .15)
    if spec.get("band"):
        code[band] = spec["band"] + KEEP
    return code, seat


def classify_door(P, N, C, M, U, T, cab, spec, side):
    """A door's inside: its card (faces turned toward the middle of the car, inside the glass line)."""
    code = np.zeros(len(T), np.float64)
    cen = P[T].mean(1)
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = _unit(np.cross(B - A, Cc - A))
    fn *= np.sign((fn * N[T].sum(1)).sum(1))[:, None]
    Cf = C[T[:, 0]]
    tinted = (Cf.max(1) - Cf.min(1)) > .12
    plain = M[T[:, 0]] == PLAIN
    inward = fn[:, 0] * side < -.25
    xo = np.abs(cen[:, 0])
    card = plain & inward & (xo < np.abs(P[:, 0]).max() - .06) & (cen[:, 1] < cab.hipy + .55) & (cen[:, 1] > cab.floor - .05)
    belt = cab.hipy + .38
    sl = _lum(C[T[:, 0]])
    code[card] = MOULDED
    code[card & tinted] = spec["seat"][1] + KEEP   # its coloured insert keeps its colour
    code[card & ~tinted & (cen[:, 1] > belt - .10)] = SOFT
    if card.any():
        mid = np.median(sl[card])
        if not spec.get("card_insert", True):
            # (and one finish over the whole card: the soft top's line across that strip cut it in teeth too)
            code[card & ~tinted] = SOFT
        if spec.get("card_insert", True):
            # (not on the work cabs: their card's pale strip is one shaded piece, and picking its lighter triangles
            # as the cloth insert cut it in a sawtooth along the coarse faces)
            code[card & ~tinted & (cen[:, 1] > cab.hipy + .02) & (cen[:, 1] < belt - .10) & (sl > mid + .06)] = spec["seat"][1]
        code[card & (fn[:, 1] > .55) & (cen[:, 1] > cab.hipy) & (cen[:, 1] < belt - .05)] = SOFT   # the armrest
    if spec.get("door_tops"):
        # the door's top rail under the glass faces up, not in, so it wasn't part of the card: same finish as the card's top
        code[plain & ~tinted & (fn[:, 1] > .45) & (cen[:, 1] > cab.hipy + .15) & (cen[:, 1] < belt + .20) & (xo < np.abs(P[:, 0]).max() - .02)] = spec["door_tops"]
    return code


def apply(mesh, code, spec, wear=None):
    """Sets the trim codes (splitting vertices shared by two codes) and tones the cabin's colours."""
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    if spec.get("leave_bright"):
        # (the heavy trucks' dash: chrome knobs, vent rings and the glovebox's raised QUARRY letters went dark and smeared
        # under a trim) anything near-white or chrome-bright is left exactly as the model had it
        tl = C[T].mean(1).mean(1)
        left = (tl > spec["leave_bright"]) & (code > 0)
        code = np.where(left, 0, code)
        # (still marked as inside, uv.y -1: unmarked, the game took them for the outside and caked road grime on them,
        # which is what smeared the lettering)
        vi = np.unique(T[left].ravel())
        U[vi[U[vi, 1] > -1.5], 1] = -1.0
    if spec.get("keep_metal"):
        # (the 1950s cars' dash: the chrome strip under the radio, the switch panel's bright toggles and the radio bezel
        # are bare Metal, and toned as trim they went to dull dark grey) bare metal inside the cabin keeps the model's look
        metal = (np.abs(M[T].mean(1) - 12) < .5) & (code > 0)
        code = np.where(metal, 0, code)
        vi = np.unique(T[metal].ravel())
        U[vi[U[vi, 1] > -1.5], 1] = -1.0
    sel = code > 0
    if not sel.any():
        return (P, N, C, M, U, T)
    # every corner of a coded triangle: a vertex of its own code (one copy per (vertex, code))
    corners = T[sel].ravel()
    cc = np.repeat(code[sel], 3)
    key = corners.astype(np.int64) * 64 + cc.astype(np.int64)
    uk, inv = np.unique(key, return_inverse=True)
    src = (uk // 64).astype(np.int64)
    kc = (uk % 64).astype(np.float64)
    keep = kc >= KEEP
    kc[keep] -= KEEP
    if spec.get("keep_sat"):
        # (the heavy trucks' painted dash plates: toned, the orange glovebox plate went dull and its raised lettering
        # smeared into it) strongly coloured parts keep their own colour under the trim
        cs = C[src]
        keep |= (cs.max(1) - cs.min(1)) > spec["keep_sat"]
    base = len(P)
    P = np.r_[P, P[src]]
    N = np.r_[N, N[src]]
    C2 = _tone(C[src], spec["lo"], spec["hi"])
    if "tint" in spec:
        # a cabin whose look came from its shine: vvslov's glossy plain plastics picked up the sky and read dark navy;
        # matte trim shows their true light grey, so the colour that shine gave them (gain and hue), on everything but
        # the lit and kept parts
        # (not the headliner and its visors: the roof stays its own cream)
        low = P[src][:, 1] < spec.get("tint_below", 1.05)
        C2[low] = np.clip(C2[low] * np.asarray(spec["tint"], float), 0, 1)
    carpet = kc == CARPET
    if carpet.any():
        C2[carpet] = _tone(C[src][carpet], spec["carpet"] * .7, spec["carpet"])
    # (a glossy model colour turned matte reads lighter: the school bus's dark teal benches came out mint. keep_gain
    # takes the kept colour back down to how the original read)
    C2[keep] = np.clip(C[src][keep] * spec.get("keep_gain", 1.0), 0, 1)
    ev = spec.pop("_even", None)
    if ev is not None and len(ev) == len(T):
        fl = np.zeros(len(uk), bool)
        np.logical_or.at(fl, inv, np.repeat(ev[sel], 3))
        fl &= ~keep
        if fl.sum() > 10:
            C2[fl] = np.percentile(C2[fl], 80, axis=0)    # (the dash proper, not the dark patch)
    C = np.r_[C, C2]
    M = np.r_[M, M[src]]
    if carpet.any():
        # the floor's own normals were authored lumpy: lit, they made pale clouds on the carpet. Its normals again from
        # its triangles (area-weighted), so the floor lights evenly.
        Tn = (base + inv).reshape(-1, 3)
        cf = carpet[inv.reshape(-1, 3)[:, 0]]
        tc = Tn[cf]
        fa = np.cross(P[tc[:, 1]] - P[tc[:, 0]], P[tc[:, 2]] - P[tc[:, 0]])
        acc = np.zeros((len(P), 3))
        for j in range(3):
            np.add.at(acc, tc[:, j], fa)
        lens = np.linalg.norm(acc, axis=1)
        okn = lens > 1e-12
        flip = (acc * N).sum(1) < 0
        acc[flip] *= -1
        N = N.copy()
        N[okn] = acc[okn] / lens[okn, None]
    U2 = np.c_[kc, np.full(len(src), -1.0)]
    if wear is not None:
        # hand wear darkens: on a white or cream rim that read as grime, so light colours take a sixth of it
        U2[:, 0] += wear(P[base:], kc) * np.where(_lum(C[src]) > .40, .15, 1.0)
    U2[kc == GLOSS] = (0.0, -2.0)
    sat = kc == SATIN
    if sat.any():
        U2[sat, 0] = BRUSHED
        M = M.copy(); M[base:][sat] = PLAIN
        # its own colour, a little darker and warmer: brushed metal at roughness .3 picks up the sky, and the chrome's
        # pale grey went sky blue
        C = C.copy(); C[base:][sat] = np.clip(C[src][sat] * .62 * np.array([1.0, .97, .91]), 0, 1)
    # light trim (white, cream): the moulded plastic's scuffs and dust read as dirt on it; the soft-touch grain instead
    light = (kc == MOULDED) & (_lum(C[base:]) > .40)
    U2[light, 0] = SOFT
    # and worn hide on white or cream (door tops, console sides, seat edges) shows its scuffs as grey speckle: the
    # unworn hide there
    U2[(kc == WORN) & (_lum(C[base:]) > .40), 0] = LEATHER
    # white and near-white hide: the scan's grain itself reads as grey speckle (it did in vvslov's original too), so
    # the shader's own fine pebble grain there
    U2[np.isin(kc, (LEATHER, WORN, VINYL)) & (_lum(C[base:]) > .55), 0] = SOFT
    hl = kc == HEADLINER
    if hl.any():
        M = M.copy(); M[base:][hl] = PLAIN
        C = C.copy(); C[base:][hl] = spec.get("headliner", (.16, .16, .155))
    # the roof lining: the herringbone scan (27 cm tile) read as grainy noise on a light roof from the driver's seat
    # (coordinator, 12-27), so a light one takes the suede scan's fine, soft nap; a dark one stays cloth
    roof = hl | (kc == HEAD_OWN)
    U2[roof, 0] = np.where(_lum(C[base:][roof]) > .35, SUEDE, CLOTH)
    U = np.r_[U, U2]
    T = T.copy()
    T[sel] = (base + inv).reshape(-1, 3)
    # vertices nothing uses any more stay (harmless); the writer keeps them
    return (P, N, C, M, U, T)


# --- dressing: what the cabin was missing, on the model's own cabin ---

def _floor_y(P, T, code, x, z, r=None, ytop=None):
    """The carpet's height at (x, z): where a line straight down there meets the highest carpet (or moulded floor)
    triangle under the seat cushion's height (or None)."""
    sel = np.where(code == CARPET)[0]
    A, B, C = P[T[sel, 0]], P[T[sel, 1]], P[T[sel, 2]]
    # 2D barycentrics in the x-z plane
    v0, v1 = (B - A)[:, [0, 2]], (C - A)[:, [0, 2]]
    v2 = np.array([x, z]) - A[:, [0, 2]]
    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
    ok = np.abs(den) > 1e-12
    u = np.where(ok, (v2[:, 0] * v1[:, 1] - v1[:, 0] * v2[:, 1]) / np.where(ok, den, 1), -1)
    v = np.where(ok, (v0[:, 0] * v2[:, 1] - v2[:, 0] * v0[:, 1]) / np.where(ok, den, 1), -1)
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1)
    if not hit.any():
        return None
    y = A[hit, 1] + u[hit] * (B - A)[hit, 1] + v[hit] * (C - A)[hit, 1]
    if ytop is not None:
        y = y[y < ytop]
    if r == "all":
        return y
    return float(y.max()) if len(y) else None


def _floor_level(P, T, code, x, zc, hw, hz, ytop):
    """The floor's height under a mat: the height most of a grid of points over it come down onto (seat rails and
    the tunnel's edge catch a few; the floor most), or None when under half of them find it there."""
    ys = []
    for gx in np.linspace(-hw * .8, hw * .8, 5):
        for gz in np.linspace(-hz * .8, hz * .8, 5):
            h = _floor_y(P, T, code, x + gx, zc + gz, r="all", ytop=ytop)
            if h is not None:
                ys += list(np.round(np.asarray(h) / .01).astype(int))
    if not ys:
        return None
    v, n = np.unique(ys, return_counts=True)
    if n.max() < 12:
        return None
    sel = np.abs(np.array(ys) - v[np.argmax(n)]) <= 1
    return float(np.mean(np.array(ys)[sel]) * .01)



def _ray(P, T, o, d, tmax=2.0):
    """The nearest body surface along a ray: (distance, the surface's normal facing the ray) or (None, None)."""
    o = np.asarray(o, float); d = np.asarray(d, float); d = d / np.linalg.norm(d)
    lo = np.minimum(o, o + d * tmax) - .02; hi = np.maximum(o, o + d * tmax) + .02
    V = P[T]
    keep = np.all((V.max(1) >= lo) & (V.min(1) <= hi), axis=1)
    V = V[keep]
    if not len(V):
        return None, None
    e1 = V[:, 1] - V[:, 0]; e2 = V[:, 2] - V[:, 0]
    h = np.cross(d, e2); a = (e1 * h).sum(1)
    ok = np.abs(a) > 1e-12
    f = np.where(ok, 1.0 / np.where(ok, a, 1), 0)
    s = o - V[:, 0]; u = f * (s * h).sum(1)
    q = np.cross(s, e1); v = f * (q * d).sum(1); t = f * (e2 * q).sum(1)
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-4) & (t < tmax)
    if not hit.any():
        return None, None
    i = np.where(hit)[0][np.argmin(t[hit])]
    n = np.cross(e1[i], e2[i]); n /= np.linalg.norm(n) + 1e-12
    if n @ d > 0:
        n = -n
    return float(t[i]), n


def step_well(out, P, T, m, cab):
    """A heavy van's entry steps: the model has the step's tread at the sill but nothing between it and the cab floor,
    so with a door open the road showed under the floor's edge. Each front door gets its closed well: a riser from the
    tread up to the floor, end walls at the opening's two ends, and a ribbed aluminium tread plate."""
    from kit import look, box
    from eracab import trim_look
    riser = trim_look((.075, .075, .078), MOULDED)
    alu = look(12, (.58, .58, .60))
    rib = look(12, (.70, .70, .72))
    made = 0
    for side in (1, -1):
        doors = [k for k in m if k.startswith("door_front") and np.sign(np.asarray(m[k][0])[:, 0].mean()) == side]
        if not doors:
            continue
        Pd = np.asarray(m[doors[0]][0])
        z0, z1 = float(Pd[:, 2].min()) + .06, float(Pd[:, 2].max()) - .06
        zm = (z0 + z1) / 2
        top = cab.floor + .45            # under the seats and the dash: the floor's and sill's own height
        xs = np.arange(.70, 1.25, .01)
        hy = []
        for x in xs:
            t, _ = _ray(P, T, (side * x, top, zm), (0, -1, 0), 1.0)
            hy.append(None if t is None else top - t)
        if hy[0] is None:
            continue
        gap = next((i for i in range(1, len(xs)) if hy[i] is None or hy[i] < hy[i - 1] - .12), None)
        if gap is None:
            continue
        yf = max(h_ for h_ in hy[:gap] if h_ is not None)          # the sill's top
        low = [i for i in range(gap, len(xs)) if hy[i] is not None and hy[i] < yf - .12]
        ys = hy[low[0]] if low else yf - .30                         # the model's step, else a step's height
        xi = xs[gap] - .005
        xo = xs[low[-1]] + .01 if low else xi + .12
        xo = max(xo, xi + .10)
        zh = (z1 - z0) / 2
        h = (yf - ys) / 2
        box(out, (side * xi, ys + h, zm), (.010, h + .012, zh), riser, None, .003)                       # the riser
        for ze in (z0, z1):
            box(out, (side * (xi + xo) / 2, ys + h, ze), ((xo - xi) / 2, h + .012, .010), riser, None, .003)
        box(out, (side * (xi + xo) / 2, ys + .004, zm), ((xo - xi) / 2 - .004, .004, zh - .006), alu, None, .002)
        # the threshold: a ribbed aluminium plate along the cab floor's edge at the top of the riser, where the foot
        # comes in (the step's own tread lies under the sill's lip, out of sight)
        tw = .09
        t, _ = _ray(P, T, (side * (xi - tw / 2), top, zm), (0, -1, 0), 1.0)
        yt = top - t if t is not None else yf
        box(out, (side * (xi - tw / 2 + .004), yt + .003, zm), (tw / 2, .003, zh - .006), alu, None, .002)
        for j in range(int((2 * zh - .04) / .022)):
            box(out, (side * (xi - tw / 2 + .004), yt + .0068, z0 + .03 + j * .022), (tw / 2 - .012, .0012, .0035), rib, None, .0008)
        n = int((xo - xi - .03) / .028)
        for i in range(n):      # the tread's raised ribs, front to back, short and staggered (a non-slip pattern)
            x = side * (xi + .018 + i * .028)
            for j in range(int((2 * zh - .04) / .06)):
                z = z0 + .03 + j * .06 + (.03 if i % 2 else 0)
                if z > z1 - .03:
                    continue
                box(out, (x, ys + .0095, z), (.0035, .0015, .018), rib, None, .001)
        made += 1
    print("step wells:", made)


def column_cover(out, piv, cab, body):   # piv: the steering wheel's mesh; body: (P, T)
    """The steering column's shroud: a clean two-piece moulded cover, upper and lower halves with the parting line
    between them, from behind the wheel's hub to the dash (the model's own shroud ended in torn, curled edges)."""
    from kit import look, box
    from eracab import trim_look
    from kit import fillet, prism
    up_c = trim_look((.06, .06, .063), MOULDED)
    lo_c = trim_look((.05, .05, .053), MOULDED)
    line = look(0, (.012, .012, .013))
    if piv is None:
        return
    W = np.asarray(piv[0], float)          # the wheel's own mesh: its rim's plane gives the column's line
    ring = W[np.linalg.norm(W - W.mean(0), axis=1) > np.percentile(np.linalg.norm(W - W.mean(0), axis=1), 70)]
    c = ring.mean(0)
    ax = np.linalg.eigh(np.cov((ring - c).T))[1][:, 0]
    if ax[2] < 0:               # toward the dash
        ax = -ax
    u = np.array([0, 1., 0]) - ax * ax[1]
    u /= np.linalg.norm(u)
    r = np.cross(u, ax)
    B = np.stack([r, u, ax], 1)
    # its length: from behind the hub to the dash face, found by rays along the column beside it
    hits = [_ray(body[0], body[1], c + r * s + ax * .03, ax, 1.0)[0] for s in (-.06, .06)]
    hits = [h for h in hits if h is not None]
    if not hits:
        return
    a0, a1 = .045, min(min(hits) + .03 - .01, .45)
    hl = (a1 - a0) / 2
    mid = c + ax * (a0 + hl)
    # each half a rounded D in section (a moulded shroud has no corners), pushed along the column
    base = c + ax * a0
    up_poly = fillet([(-.056, 0), (.056, 0), (.056, .048), (-.056, .048)], .022, 8)
    lo_poly = fillet([(-.060, -.056), (.060, -.056), (.060, 0), (-.060, 0)], .026, 8)
    prism(out, up_poly, base, r, u, a1 - a0, up_c, .003)              # the upper half
    prism(out, lo_poly, base - u * .001, r, u, a1 - a0, lo_c, .003)   # the lower half, a touch wider (it laps the top)
    box(out, mid - u * .0010, (.0605, .0012, hl - .002), line, B, 0)  # the parting line
    print("column cover: made")


def open_cluster(P, T, C, M, cab):
    """heavy.py's buses built the cluster's black backing panel and smoked lens a few millimetres IN FRONT of the dial
    faces, so the dials' own markings and needles were hidden and the gauges read as blank discs. Every dark flat
    piece the driver's eye meets just before a chrome-ringed dial face is moved back behind the faces (it stays the
    backdrop between the dials). Returns the moved positions."""
    lab, k = _comps(P, T)
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    dx = float(np.array(cab.front)[:, 0].max())
    eye = np.array([dx, cab.hipy + .70, cab.zf - .34])
    dials = []
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if len(idx) < 200 or len(idx) > 3000 or M[T[idx[0], 0]] != 12:
            continue
        V = P[np.unique(T[idx].ravel())]
        c = V.mean(0)
        r = float(np.linalg.norm(V - c, axis=1).max())
        if abs(c[0] - dx) > .45 or not (cab.zf + .2 < c[2] < cab.z1) or not (.02 < r < .15):
            continue
        ev = np.linalg.eigvalsh(np.cov((V - c).T))
        if ev[0] < ev[2] * .08:
            dials.append(c)
    if not dials:
        return P, 0
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    e1, e2 = B - A, Cc - A
    move = {}
    for c in dials:
        for off in ((0, 0, 0), (0, .03, 0), (0, -.03, 0), (.03, 0, 0), (-.03, 0, 0)):
            tgt = c + np.array(off) * 1.0
            d = tgt - eye
            L = np.linalg.norm(d)
            d /= L
            p = np.cross(d, e2)
            det = (e1 * p).sum(1)
            ok = np.abs(det) > 1e-12
            inv = np.where(ok, 1 / np.where(ok, det, 1), 0)
            s0 = eye - A
            u = (s0 * p).sum(1) * inv
            q = np.cross(s0, e1)
            v = (q * d).sum(1) * inv
            t = (e2 * q).sum(1) * inv
            hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > L - .05) & (t < L - .0005)
            for j in np.where(hit)[0]:
                l = lab[j]
                if M[T[j, 0]] != 0 or _lum(C[T[j, 0]][None, :3])[0] > .10:
                    continue
                need = (L - t[j]) + .006
                if l in move:
                    if need > move[l][1]:
                        move[l] = (move[l][0], need)
                    continue
                idx = order[bounds[l]:bounds[l + 1]]
                V = P[np.unique(T[idx].ravel())]
                ext = V.max(0) - V.min(0)
                if ext[0] < .30:            # a dial face, a needle hub, a mark: not the panel across the cluster
                    continue
                move[l] = (d, need)
    if not move:
        return P, 0
    P = P.copy()
    for l, (dv, need) in move.items():
        idx = order[bounds[l]:bounds[l + 1]]
        P[np.unique(T[idx].ravel())] += dv * need
    return P, len(move)


def gear(out, P, T, cab, items, spec=None):
    """A working vehicle's own kit, where the crew would really keep it: a two-way radio head under the dash's middle
    with its hand mic on a clip, a clipboard of job sheets on the passenger's dash top, a parcel scanner in its cradle.
    Each is found against the cabin's own surfaces (a ray from the seats), so it sits on the van's dash, not in it."""
    from kit import look, box, cyl
    from eracab import trim_look, text
    LAMP = 14
    blk = trim_look((.035, .035, .037), MOULDED)
    gry = trim_look((.13, .13, .135), MOULDED)
    steel = look(12, (.62, .62, .64))
    made = []
    for it in items:
        if it == "radio":
            y = cab.hipy + .06
            t, n = _ray(P, T, (0, y, cab.zf + .15), (0, 0, 1), 1.4)
            if t is None:
                continue
            zf = cab.zf + .15 + t
            c = np.array([0, y, zf - .085])
            box(out, c, (.090, .027, .080), blk, None, .006)                               # the head
            box(out, c + (0, -.032, .010), (.11, .004, .07), steel, None, .002)           # its bracket
            fc = c - (0, 0, .081)
            box(out, fc + (-.025, .006, 0), (.040, .010, .0006), look(LAMP, (.02, .03, .02), 4.0), None)   # display
            text(out, "CH 12", .0085, fc + (.008, .002, -.0008), (-1, 0, 0), (0, 1, 0), look(LAMP, (.55, 1.0, .55), 4.0), 0)
            for k, kx in enumerate((.035, .062)):                                        # volume + channel knobs
                cyl(out, fc + (kx, .004, 0), fc + (kx, .004, -.014), .0085, gry, 16)
            for k in range(4):                                                             # preset keys
                box(out, fc + (-.055 + .022 * k, -.014, -.002), (.008, .004, .002), gry, None, .001)
            # the hand mic on its clip at the head's right, its curly cord hanging in loops to the head
            mc = c + (.125, -.01, -.06)
            box(out, mc + (0, 0, .02), (.010, .018, .004), steel, None, .001)            # the clip
            box(out, mc, (.026, .040, .014), blk, None, .010)                               # the mic
            box(out, mc + (0, .012, -.0145), (.016, .012, .0008), gry, None, .0005)       # its grille
            box(out, mc + (-.0265, .0, 0), (.0015, .012, .006), gry, None, .0005)         # press-to-talk key
            prev = mc + (0, -.040, 0)
            end = c + (.06, -.027, -.06)
            for k in range(1, 15):
                a = k / 14.0
                p_ = (mc + (0, -.040, 0)) * (1 - a) + end * a + (.010 * np.cos(a * 30), -.07 * np.sin(a * np.pi) + .008 * np.sin(a * 30), 0)
                cyl(out, prev, p_, .0028, blk, 6)
                prev = p_
            made.append("radio")
        elif it in ("clipboard", "scanner"):
            side = -1.0 if it == "clipboard" else 0.0
            px = side * float(np.abs(np.array(cab.front)[:, 0]).mean())
            zc = cab.zf + .80
            # (each vehicle's crew leaves it somewhere a little different: clip_at = sideways, forward, turn)
            cdx, cdz, cyaw = (spec or {}).get("clip_at", (0, 0, 0)) if it == "clipboard" else (0, 0, 0)
            px += cdx; zc += cdz
            t, n = _ray(P, T, (px, cab.hipy + .75, zc), (0, -1, 0), 1.0)
            if t is None:
                continue
            top = cab.hipy + .75 - t
            nn = n / np.linalg.norm(n)
            fw = np.cross((1, 0, 0), nn); fw /= np.linalg.norm(fw)
            if fw[2] < 0:
                fw = -fw
            B = np.c_[np.array((1., 0, 0)), nn, fw]
            if cyaw:
                B = B @ np.array([[np.cos(cyaw), 0, np.sin(cyaw)], [0, 1, 0], [-np.sin(cyaw), 0, np.cos(cyaw)]])
            c = np.array([px, top, zc])
            if it == "clipboard":
                box(out, c + nn * .003, (.115, .0025, .160), trim_look((.40, .28, .16), MOULDED), B, .004)   # hardboard
                pap = trim_look(tuple((spec or {}).get("clip_paper", (.86, .86, .83))), SOFT)   # (a handled sheet isn't paper-white)
                for k in range(3):                                                         # three job sheets, a bit skewed
                    a = (k - 1) * .04
                    Bk = B @ np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
                    box(out, c + nn * (.0058 + .0006 * k), (.104, .0003, .140), pap, Bk, 0)
                ink = look(0, (.10, .10, .14))
                for r in range(12):                                                        # the form's ruled lines
                    box(out, c + nn * .0080 + B @ np.array([0, 0, .105 - .018 * r]), (.090 if r % 3 else .05, .0001, .0012), ink, B, 0)
                box(out, c + nn * .009 + B @ np.array([0, 0, -.145]), (.040, .004, .012), steel, B, .002)   # the clip
                made.append("clipboard")
            else:
                box(out, c + nn * .010, (.05, .010, .04), blk, B, .004)                      # the cradle
                h = c + nn * .035 + B @ np.array([0, 0, -.01])
                box(out, h, (.035, .018, .075), trim_look((.85, .60, .08), MOULDED), B, .010)   # the scanner (safety yellow)
                box(out, h + nn * .0185 + B @ np.array([0, 0, .03]), (.026, .0006, .03), look(LAMP, (.02, .03, .04), 4.0), B)
                for r in range(3):
                    for q in range(3):
                        box(out, h + nn * .0185 + B @ np.array([-.016 + .016 * q, 0, -.01 - .014 * r]), (.006, .0010, .005), blk, B, .001)
                made.append("scanner")
        elif it == "farebox":
            # a bus's farebox on its post beside the driver, at the door: a lit fare display facing the passengers,
            # the coin slot and note feeder, a card reader's pad
            dx = float(np.array(cab.front)[:, 0].max())
            px, pz = dx - .62, cab.zf + .35
            t, _ = _ray(P, T, (px, cab.hipy + .4, pz), (0, -1, 0), 2.0)
            if t is None:
                continue
            fy = cab.hipy + .4 - t
            cyl(out, (px, fy, pz), (px, fy + .78, pz), .045, gry, 16)                     # the post
            cyl(out, (px, fy, pz), (px, fy + .012, pz), .11, blk, 20)                    # its foot
            h = np.array([px, fy + .93, pz])
            box(out, h, (.12, .16, .10), blk, None, .012)                                 # the box
            box(out, h + (0, .07, -.101), (.085, .035, .0008), look(LAMP, (.02, .04, .03), 4.0), None)   # display
            text(out, "FARE 2.25", .010, h + (.07, .062, -.103), (-1, 0, 0), (0, 1, 0), look(LAMP, (.55, 1.0, .65), 4.0), 0)
            box(out, h + (0, -.005, -.101), (.05, .004, .003), steel, None, .001)         # the coin slot
            box(out, h + (0, -.045, -.101), (.07, .006, .004), gry, None, .002)           # the note feeder
            box(out, h + (0, .165, -.03), (.07, .006, .06), gry, None, .004)              # the card pad on top
            box(out, h + (0, .1715, -.03), (.05, .0006, .04), look(LAMP, (.10, .35, .55), 4.0), None)
            made.append("farebox")
    print("gear:", " ".join(made) or "none")


def dash_fill(out, P, T, C, cab, glass=None):
    """The heavy vans' dash top stops short of the cowl: through the gap the driver saw the engine. Walk down the
    cabin's middle, find where the dash top falls away and where the cowl picks it up, and lay a panel across in the
    dash's own colour."""
    from kit import box
    from eracab import trim_look
    ytop = cab.roof - .05
    zs = np.arange(cab.zf + .5, cab.zf + 1.9, .02)
    hs = []
    for z in zs:
        t, _ = _ray(P, T, (0, ytop, z), (0, -1, 0), ytop)
        hs.append(None if t is None else ytop - t)
    z0 = y0 = z1 = y1 = top_z = top_y = None
    for i in range(1, len(zs)):
        if hs[i - 1] is None:
            continue
        if z0 is None:
            # (the dash's edge rounds off over a few samples: measure the fall from the last of its flat top)
            if cab.hipy < hs[i - 1] < cab.hipy + .40:   # (a dash top; the visors and roof console stand higher)
                top_z, top_y = zs[i - 1], hs[i - 1]
            if top_z is not None and zs[i] - top_z < .09 and (hs[i] is None or hs[i] < top_y - .15):
                z0, y0 = top_z, top_y
        elif hs[i] is not None and abs(hs[i] - y0) < .10:
            z1, y1 = zs[i], hs[i]
            break
    if z1 is None:
        print("dash fill: none")
        return
    # the dash top's own colour: the up-facing triangles just behind the edge (the edge itself is a dark trim lip)
    cen = P[T].mean(1)
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    fn /= np.linalg.norm(fn, axis=1, keepdims=True) + 1e-12
    near = (fn[:, 1] > .8) & (np.abs(cen[:, 1] - y0) < .04) & (cen[:, 2] > z0 - .25) & (cen[:, 2] < z0 - .05) & (np.abs(cen[:, 0]) < .5)
    if near.any():
        col = np.median(C[T[near, 0]][:, :3], axis=0)
    else:
        col = C[T[np.argmin(np.linalg.norm(cen - (0, y0, z0 - .10), axis=1)), 0]][:3]
    col = trim_look(tuple(np.clip(_tone(np.array([col], float), .05, .62)[0], 0, 1)), SOFT)   # (toned like the dash)
    # it runs down to the windscreen's lower edge and stops there (past the glass it stood outside the cab)
    if glass is not None:
        gP, gT = glass[0], glass[5]
        gc = gP[gT].mean(1)
        ws = gc[(np.abs(gc[:, 0]) < .5) & (gc[:, 2] > z0 - .1) & (gc[:, 2] < z0 + .8)]
        if len(ws):
            lo = ws[ws[:, 1] < ws[:, 1].min() + .02]
            z1, y1 = float(lo[:, 2].mean()) - .012, float(ws[:, 1].min()) - .004
    # (its back edge tucks 2.5 cm under the dash top's edge: laid level with it, the two surfaces crossed where the
    # dash top curves, a stepped light/dark seam right of the wheel)
    a = np.array([0, y0 - .025, z0 - .03]); b = np.array([0, y1 - .006, z1])
    fw = (b - a) / np.linalg.norm(b - a); up = np.cross(fw, (1, 0, 0)); up *= np.sign(up[1])
    B = np.c_[(1, 0, 0), up, fw]
    box(out, (a + b) / 2, (cab.halfw, .005, np.linalg.norm(b - a) / 2), col, B, 0)
    # the defroster: a long slot near the glass with its fins across it
    slot = b - fw * .06 + up * .0052
    box(out, slot, (cab.halfw * .62, .0006, .016), trim_look((.02, .02, .022), MOULDED), B, 0)
    for k in np.arange(-cab.halfw * .60, cab.halfw * .60, .028):
        box(out, slot + B[:, 0] * k + up * .001, (.0018, .0012, .015), trim_look((.07, .07, .072), MOULDED), B, 0)
    print("dash fill: z %.2f-%.2f at y %.2f-%.2f" % (z0, z1, y0, y1))

def dress(m, cab, spec, body_code, parts_txt):
    """Floor mats in each footwell, the seat belts stowed down the B-pillars with their buckles beside the seats, and
    (where the make has one) its own shifter. Returns (part for the body, {moving piece: new mesh})."""
    import parts as P_
    from kit import look, box, cyl, prism
    from eracab import trim_look, text, ball, torus, lathe, Yu, Xl, Zf
    P, N, C, M, U, T = m["body"]
    out = Part("dress")
    # floor mats: a clear shape with rounded corners, darker than the carpet, a pale bound edge round them standing a
    # few millimetres proud, the carpet's pile on top, a rubber heel pad under the driver's heel
    mat = trim_look(spec.get("mat", (.06, .06, .063)), spec.get("mat_code", CARPET))
    edge = trim_look(spec.get("mat_edge", (.24, .24, .245)), SOFT)
    mc = np.array(spec.get("mat", (.06, .06, .063)), float)
    heel = trim_look(tuple(mc * .75), SOFT)                     # (moulded took the shader's dust: a pale streak)
    rib = trim_look(tuple(np.minimum(mc * 1.45, 1)), SOFT)
    rows = [(s, .50, .27, .21) for s in cab.front] + [(s, .42, .21, .21) for s in cab.rear if abs(s[0]) > .15]
    n_mats = 0
    for s, dz, hz, hw in rows:
        x = float(s[0]); zc = float(s[2]) + dz
        yf = _floor_level(P, T, body_code, x, zc, hw, hz, cab.hipy - .12)
        if yf is None:
            continue
        # fit it to the flat of the footwell: walk out from its middle until the floor rises (tunnel, sill, toe board)
        # and keep 2 cm clear of that, so the bound edge lies on the floor on every side, never under a wall
        def flat_to(dx, dz, most):
            prev = yf
            for k in np.arange(.02, most + .06, .01):
                # (cast from just above the floor: a seat cushion overhangs a rear mat's back edge)
                t, _ = _ray(P, T, (x + dx * k, yf + .07, zc + dz * k), (0, -1, 0), .12)
                if t is None or yf + .07 - t > max(prev, yf) + .012:   # (a rear floor may slope gently: follow it)
                    return k - .02
                prev = yf + .07 - t
            return most
        # (a direction the walk can't read, a seat cushion over the floor or a ribbed floor, keeps the plain size)
        xl, xr, zb, zt = [f if f >= .08 else most for f, most in
                          ((flat_to(-1, 0, hw), hw), (flat_to(1, 0, hw), hw), (flat_to(0, -1, hz), hz), (flat_to(0, 1, hz), hz))]
        x += (xr - xl) / 2; zc += (zt - zb) / 2
        hw = min(hw, (xl + xr) / 2 - .012); hz = min(hz, (zb + zt) / 2 - .012)
        B = np.eye(3)
        c = np.array([x, yf + .006, zc])
        box(out, c + B[:, 1] * .002, (hw, .004, hz), mat, B, .026)                    # the pile
        # the binding: a rolled band all round the pile's edge, standing 3 mm above it (it sat under the pile's top
        # before, so a dark mat read as a flat panel)
        bw = .010
        for sx in (-1, 1):
            box(out, c + B[:, 1] * .0045 + B[:, 0] * sx * (hw + bw * .4), (bw, .0045, hz + bw * 1.4), edge, B, .004)
            box(out, c + B[:, 1] * .0045 + B[:, 2] * sx * (hz + bw * .4), (hw + bw * 1.4, .0045, bw), edge, B, .004)
        if spec.get("mat_code") == SOFT:
            # a work van's rubber mat: raised ribs run front to back across it (a carpet mat in a deep van footwell
            # read as a black hole in the shade; rubber keeps its sheen and its grooves)
            rr = trim_look(tuple(np.minimum(mc * 1.12, 1)), SOFT)   # (the heel pad's pale ribs read as paint here)
            for k in np.arange(-hw + .03, hw - .02, .032):
                box(out, c + B[:, 1] * .0068 + B[:, 0] * k, (.0045, .0014, hz - .03), rr, B, .001)
        if s[0] > .15 and s[2] > cab.zf - .3:                                       # the driver's heel pad
            hp = c + B[:, 1] * .0062 + B[:, 2] * (hz * .40) - B[:, 0] * .03
            box(out, hp, (.085, .0010, .065), heel, B, .010)
            for k in range(7):                                                      # its ribs
                box(out, hp + B[:, 1] * .0022 + B[:, 2] * (-.05 + .0167 * k), (.075, .0016, .0035), rib, B, .001)
        n_mats += 1
    # seat belts: the webbing flat against the B-pillar's face from shoulder height down to the sill, kept below the
    # side window so it never stands up in the driver's view; a dark plastic D-ring cover at its top; a buckle on a
    # stalk inboard of each seat
    web = trim_look(spec.get("belt", (.07, .07, .072)), CLOTH)
    plate = look(12, (.40, .40, .41))                                                 # METAL (the latch plate)
    blk = trim_look((.05, .05, .052), MOULDED)
    red = look(0, (.55, .06, .05))
    d = m.get("door_front_L")
    n_belts = 0
    if d is not None:
        dP = d[0]
        zb = float(dP[:, 2].min()) - .030                                             # just behind the door: the B-pillar
        S = np.array(cab.front)
        for s in S:
            side = np.sign(s[0])
            band = (np.abs(dP[:, 1] - (cab.hipy + .25)) < .12)
            xin = float(np.abs(dP[band, 0]).min()) - .006 if band.any() else abs(s[0]) + .30
            sill = float(dP[band, 1].max()) if band.any() else cab.hipy + .45
            top = min(cab.hipy + .50, sill - .02)                                     # under the window line
            bot = cab.floor + .10
            xs = side * xin
            box(out, (xs - side * .004, top + .012, zb), (.006, .022, .020), blk, None, .006)   # D-ring cover
            Bk = np.array([[0, 0, 1], [0, 1, 0], [-1, 0, 0]], float).T
            box(out, (xs - side * .0015, (top + bot) / 2, zb), (.019, (top - bot) / 2, .0011), web, Bk, 0)
            box(out, (xs - side * .0045, cab.hipy + .10, zb), (.0025, .026, .015), plate, None, .003)   # latch plate
            bx = s[0] - side * .27
            b0 = np.array([bx, cab.hipy - .04, s[2] - .06])
            cyl(out, b0, b0 + (0, .10, .02), .010, blk, 10)
            box(out, b0 + (0, .13, .025), (.014, .030, .020), blk, None, .006)
            box(out, b0 + (0, .161, .025), (.008, .002, .010), red, None, .001)
            n_belts += 1
    # the footwells' front wall: a dark panel closing the toe board up to the dash's underside (light from the bay
    # showed through as a thin bright line)
    cp = (U[:, 1] < -.5) if False else None
    # (a cab whose floor runs flat to the windscreen, like the step van's, has no toe board to close: footwell_wall=False)
    for side in ((1, -1) if spec.get("footwell_wall", True) else ()):
        sel = (body_code == CARPET)
        cen = P[T].mean(1)
        # (only the floor proper: a van's carpeted engine cover reaches up under the windscreen, and a wall built at
        # its far end stood up as two black slabs at the glass)
        q = cen[sel & (cen[:, 0] * side > .08) & (cen[:, 1] < cab.hipy - .20)]
        if len(q) < 3:
            continue
        zf = float(q[:, 2].max()) + .004
        x0, x1 = .08, (abs(np.array(cab.front)[:, 0]).max() + .28)
        y0, y1 = float(q[q[:, 2] > zf - .06][:, 1].min()) - .01, cab.hipy + .22
        t, _ = _ray(P, T, (side * (x0 + x1) / 2, y0 + .06, zf - .02), (0, 1, 0), y1 - y0)
        if t is not None:                                                           # up to the dash's underside, no higher
            y1 = min(y1, y0 + .06 + t + .01)
        box(out, (side * (x0 + x1) / 2, (y0 + y1) / 2, zf), ((x1 - x0) / 2, (y1 - y0) / 2, .004), trim_look((.05, .05, .052), CARPET), None, 0)
    # a clutch (a manual's third pedal): the brake's own pedal, to its left
    if spec.get("shifter") == "manual" and "pedal_brake" in m and not any(k.startswith("pedal_clutch") for k in m):
        bp = m["pedal_brake"]
        side = 1.0 if np.array(cab.front)[:, 0].max() > 0 else -1.0
        q = Part("clutch")
        Pc = np.array(bp[0], float) + (side * spec.get("clutch_dx", .12), 0, 0)
        q.ch = [(Pc, np.array(bp[1]), np.array(bp[2]), np.array(bp[3]), np.array(bp[4]), np.array(bp[5]))]
        out.ch += q.ch
    # screws: the door cards' and kick panels' own, small dark crosshead screws where a trim panel would be held
    door_add = {}

    def screw(c, nrm, into=None):
        into = out if into is None else into
        nrm = np.asarray(nrm, float); nrm /= np.linalg.norm(nrm)
        cyl(into, c - nrm * .0008, c + nrm * .0012, .0042, look(12, (.16, .16, .17)), 12)
        t = np.cross(nrm, (0, 1, 0) if abs(nrm[1]) < .9 else (1, 0, 0)); t /= np.linalg.norm(t); u = np.cross(nrm, t)
        Bx = np.c_[t, u, nrm]
        box(into, c + nrm * .0013, (.0028, .0005, .0004), look(0, (.02, .02, .02)), Bx, 0)
        box(into, c + nrm * .0013, (.0005, .0028, .0004), look(0, (.02, .02, .02)), Bx, 0)
    n_screws = 0
    for dn in ("door_front_L", "door_front_R", "door_rear_L", "door_rear_R"):
        if dn not in m:
            continue
        dPn = m[dn][0]
        sd = 1.0 if dPn[:, 0].mean() > 0 else -1.0
        xi = float(np.abs(dPn[:, 0]).min())
        z0, z1 = float(dPn[:, 2].min()), float(dPn[:, 2].max())
        # along the card's lower edge, where the card meets the door's bottom
        yb = cab.floor + .14
        for zz in (z0 + .09, z1 - .12):
            near = (np.abs(dPn[:, 1] - yb) < .03) & (np.abs(dPn[:, 2] - zz) < .03)
            if near.any():
                xx = float(np.abs(dPn[near, 0]).min()) - .0015
                screw(np.array([sd * xx, yb, zz]), (-sd, 0, 0), door_add.setdefault(dn, Part(dn))); n_screws += 1
    # switch markings: a small pale arrow on each window switch's top (the doors' little dark keys on the armrest)
    n_marks = 0
    wht = look(0, (.78, .78, .76))
    for dn in ("door_front_L", "door_front_R", "door_rear_L", "door_rear_R"):
        if dn not in m:
            continue
        Pd, Nd, Cd, Md, Ud, Td = m[dn]
        lab, k = _comps(Pd, Td)
        order = np.argsort(lab)
        bounds = np.searchsorted(lab[order], np.arange(k + 1))
        for i in range(k):
            idx = order[bounds[i]:bounds[i + 1]]
            if len(idx) < 8:
                continue
            Q = Pd[Td[idx].ravel()]
            lo, hi = Q.min(0), Q.max(0)
            ext = hi - lo
            if ext.max() > .035 or ext.max() < .008 or not (cab.hipy + .05 < hi[1] < cab.hipy + .45):
                continue
            if _lum(Cd[Td[idx, 0]]).mean() > .25:
                continue
            c = np.array([(lo[0] + hi[0]) / 2, hi[1] + .0004, (lo[2] + hi[2]) / 2])
            q = door_add.setdefault(dn, Part(dn))
            box(q, c + (0, 0, .002), (.0012, .0003, .0035), wht, None, 0)                  # the arrow's stem
            box(q, c + (.0016, 0, .0045), (.0020, .0003, .0007), wht, np.array([[.7, 0, -.7], [0, 1, 0], [.7, 0, .7]]).T, 0)
            box(q, c + (-.0016, 0, .0045), (.0020, .0003, .0007), wht, np.array([[.7, 0, .7], [0, 1, 0], [-.7, 0, .7]]).T, 0)
            n_marks += 1
    print("dress: screws", n_screws, "switch marks", n_marks)
    if spec.get("floor_pan"):
        # (the news trucks: built up from the kennel van, their pack lost the cab's floor pan and tunnel, so with the
        # door open the road and the propshaft showed under the pedals) a ribbed rubber floor and the tunnel over it
        from kit import box as box_
        y, x, z0, z1, ty, tx = spec["floor_pan"]
        rub = trim_look((.085, .085, .09), SOFT)
        box_(out, (0, y - .012, (z0 + z1) / 2), (x, .012, (z1 - z0) / 2), rub, None, .004)
        box_(out, (0, (y + ty) / 2, (z0 + .15 + z1) / 2), (tx, (ty - y) / 2, (z1 - z0 - .15) / 2), rub, None, .02)
    if spec.get("gear"):
        gear(out, P, T, cab, spec["gear"], spec)
    if spec.get("dash_fill"):
        dash_fill(out, P, T, C, cab, m.get("glass_body"))
    if spec.get("step_well"):
        step_well(out, P, T, m, cab)
    if spec.get("column_cover"):
        column_cover(out, m.get("steering_wheel"), cab, (P, T))
    moved = {}
    if spec.get("shifter") == "manual" and "gear_lever" in m:
        piv = read_pivots(parts_txt)["gear_lever"][0]
        g = Part("gear_lever")
        g0 = np.array(piv, float)
        lea = trim_look(spec.get("boot", (.06, .06, .062)), LEATHER)
        chrome = look(12, (.80, .80, .82))
        torus(g, g0 + (0, .004, 0), Yu, .056, .006, chrome, 36, 8)
        prof = [(.054, 0)] + [(.054 - .032 * t + .004 * np.sin(t * 9 * np.pi), .080 * t) for t in np.linspace(.08, 1, 14)] + [(.012, .086)]
        lathe(g, prof, g0, Yu, lea, 28)
        cyl(g, g0 + (0, .084, 0), g0 + (0, .14, -.012), .007, chrome, 10)
        kb = g0 + (0, .16, -.014)
        ball(g, kb, (.024, .028, .026), look(0, (.05, .05, .052)), 22, 14, .9)
        cyl(g, kb + (0, .025, 0), kb + (0, .029, 0), .016, chrome, 20)
        for i, ch_ in enumerate(spec.get("gears", "123456")):
            text(g, ch_, .006, kb + (-.008 + .008 * (i % 3), .0295, .006 - .010 * (i // 3)), Xl, -Zf, look(0, (.92, .92, .9)), .0002)
        if spec.get("thread"):
            pass
        moved["gear_lever"] = g
    print("dress: mats", n_mats, "belts", n_belts, "shifter", "gear_lever" in moved, out.tris(), "triangles")
    return out, moved, door_add


# --- rebuilding: the car's shell stays, its seats, dash, console and wheel are the era kit's (oneoffs/eracab.py) ---

def _tiny(at):
    """A single 1 mm triangle where a moving piece's mesh was (the game keeps the piece; nothing of it shows)."""
    P = np.array([at, at + (.001, 0, 0), at + (0, .001, 0)], float)
    N = np.tile((0., 0., -1.), (3, 1))
    return (P, N, np.full((3, 3), .05), np.zeros(3, np.int32), np.zeros((3, 2)), np.array([[0, 1, 2]]))


def measure(m, seats, size, pivots):
    """The car's own numbers the kit lays its parts out by."""
    g = m["glass_body"][0]
    f = g[g[:, 2] > .3]
    cowl = float(f[:, 1].min())
    win = float(f[f[:, 1] < cowl + .03][:, 2].max())          # the windscreen's foot
    d = m["door_front_L"][0]
    S = np.array(seats)
    hip = S[np.argmax(S[:, 0] * 10 + S[:, 2])]                # the driver's (left, front)
    band = (d[:, 1] > hip[1] + .05) & (d[:, 1] < hip[1] + .40)
    inner = float(np.abs(d[band, 0]).min())                   # the front door card's face
    return dict(cowl=cowl, win=win, inner=inner, hip=hip, wheel=np.array(pivots["steering_wheel"][0]),
                tilt=float(np.degrees(np.arctan2(-pivots["steering_wheel"][1][1], pivots["steering_wheel"][1][2]))))


def read_pivots(path):
    out = {}
    for line in open(path):
        w = line.split()
        if len(w) >= 10 and w[0] == "piece":
            out[w[1]] = ([float(v) for v in w[4:7]], [float(v) for v in w[7:10]])
    return out


def kit_spec(spec, me, parts_txt):
    """An oneoffs spec (S) for the era kit from what was measured and the make's choices (spec["cab"])."""
    axles, tyre, track = None, None, None
    for line in open(parts_txt):
        w = line.split()
        if w and w[0] == "axles":
            axles = [float(v) for v in w[1:3]]
        elif w and w[0] == "tyre":
            tyre = [float(v) for v in w[1:3]]
        elif w and w[0] == "track":
            track = [float(v) for v in w[1:3]]
    hip, wc = me["hip"], me["wheel"]
    C = {
        "era": "modern",
        "hip": (float(hip[2]) - .01, float(hip[1]) + .133),
        "hx": float(hip[0]),
        "floor": float(hip[1]) - .30,
        "wheel": tuple(wc),
        "dash": float(wc[2]) + .27,
        "dashy": me["cowl"] - .06,
        "ddep": max(.12, min(.27, me["win"] - (wc[2] + .27) + .10)),
        "sw": .25, "sback": .62, "headrest": True,
    }
    C.update(spec.get("cab", {}))
    S = {"cab": C, "name": spec["name"], "maker": spec["make"], "year": spec["year"], "zf": axles[0], "zr": axles[1],
         "R": tyre[0], "tw": tyre[1], "trf": track[0], "trr": track[1], "_cowl": me["cowl"] - .035}
    return S


def rebuild(m, cab, spec, parts_txt, verbose=True):
    """Takes the model's own seats, dash, console and wheel out and puts the era kit's in. Returns the kit's part
    (for the body) and the changed moving pieces."""
    import eracab
    import parts as P_
    seats, size = read_parts(parts_txt)
    piv = read_pivots(parts_txt)
    me = measure(m, seats, size, piv)
    S = kit_spec(spec, me, parts_txt)
    C = S["cab"]
    w = me["inner"] - .02
    P, N, Co, M, U, T = m["body"]
    lab, k = _comps(P, T)
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    dz0 = cab.zf + .30                                        # the dash's room: from the knees to the windscreen's foot
    drop = np.zeros(len(T), bool)
    n = {"seats": 0, "dash": 0, "console": 0}
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if not len(idx):
            continue
        Q = P[T[idx].ravel()]
        lo, hi = Q.min(0), Q.max(0)
        if (hi - lo)[[0, 2]].min() > 1.0:
            continue                                          # the floor pan, the roof: the shell
        if cab.seat_of(lo, hi) and hi[1] > cab.hipy - .05:
            drop[idx] = True; n["seats"] += 1
        elif np.all(lo >= (-w - .10, cab.floor + .02, dz0)) and np.all(hi <= (w + .10, me["cowl"] + .05, me["win"] + .06)):
            drop[idx] = True; n["dash"] += 1
        elif np.all(lo >= (-.20, cab.floor - .02, cab.zr + .15)) and np.all(hi <= (.20, cab.hipy + .30, dz0 + .10)):
            drop[idx] = True; n["console"] += 1
    if verbose:
        print("taken out:", n, int(drop.sum()), "triangles")
    m["body"] = (P, N, Co, M, U, T[~drop])
    kitp = Part("kit")
    eracab.GRID, eracab.GRID_REAR = spec.get("grid", (.006, .010))
    eracab.build(kitp, S, w, True)
    if len(cab.rear):
        rw = min(w - .12, .68)
        eracab.bench(kitp, (0, C["hip"][1] + .02, float(cab.zr) - .01), rw, C["sback"] * .96, C, True)
    # the firewall behind the dash (the model's went with its dash)
    from looks import tone
    P_.box(kitp, (0, (me["cowl"] + C["floor"]) / 2, C["dash"] + .30), (w - .02, (me["cowl"] - C["floor"]) / 2, .008), tone((.10, .10, .105)))
    for ch in range(len(kitp.ch)):                            # the cabin's own: no road mud, the cabin's light
        Pk, Nk, Ck, Mk, Uk, Tk = kitp.ch[ch]
        bare = (Uk[:, 1] > -.5) & (Mk == PLAIN)              # (a lamp's, a screen's or metal's uv says what it is: those stay)
        if bare.any():
            Uk = Uk.copy(); Uk[bare] = (0., -1.); kitp.ch[ch] = (Pk, Nk, Ck, Mk, Uk, Tk)
    # its shading: ambient occlusion baked with the car's shell round it (the model's own parts carry theirs), lifted
    # as the cabins of our own cars are (the game lights a cabin again: build.inside_lift)
    shell = Part("shell")
    shell.ch = [m["body"]] + [m[k] for k in m if k.startswith("door_")]
    import bpy
    for ob in list(bpy.data.objects):                         # (Blender's start-up scene: its cube would join the bake)
        bpy.data.objects.remove(ob, do_unlink=True)
    ao = pack.bake({"c": kitp}, 32, .30, others=[shell])
    kitp = pack.shade(kitp, .70 + .30 * ao["c"])
    st = dict(spec.get("steer", {}))
    wheel, _ = P_.steering(me["wheel"], tilt=me["tilt"], fine=True, **st)
    moved = {"steering_wheel": wheel}
    for name in ("needle_speed", "needle_tach", "glovebox", "gear_lever"):
        if name in m and name in piv:
            moved[name] = _tiny(np.array(piv[name][0]) + (0, -.05, .05))
    if verbose:
        print("kit:", kitp.tris(), "triangles; wheel", wheel.tris(), "; hip", C["hip"], "dash", round(C["dash"], 3), "w", round(w, 3))
    return kitp, moved


def _wheel_frame(piv):
    c = np.array(piv[0], float)
    ax = np.array(piv[1], float); ax /= np.linalg.norm(ax)
    up = np.array([0, 1., 0]) - ax * ax[1]; up /= np.linalg.norm(up)
    side = np.cross(up, ax)
    return c, ax, up, side


def reshape_wheel(mesh, piv, spec):
    """Sets the makes' wheels apart on the model's own wheel: a sports make's rim flattened across the bottom, an
    electric car's flattened top and bottom (a squared-off wheel), a truck's a size up."""
    shape, k = spec.get("wheel_shape"), spec.get("wheel_scale", 1.0)
    if not shape and k == 1.0:
        return mesh
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    c, ax, up, side = _wheel_frame(piv)
    d = P - c
    a, v, h = d @ ax, d @ up, d @ side
    r = np.sqrt(v * v + h * h).max()
    def flat(v, lim):
        over = np.maximum(-v - lim, 0)
        return np.where(-v > lim, -(lim + over * .18), v)
    if shape in ("flatbottom", "squircle"):
        v = flat(v, .80 * r)
    if shape == "squircle":
        v = -flat(-v, .84 * r)
    v, h = v * k, h * k
    P = c + np.outer(a, ax) + np.outer(v, up) + np.outer(h, side)
    return (P, N, C, M, U, T)


def tint_cluster(mesh, piv, tint):
    """The make's instrument light: the lit marks of the dials behind the wheel take its colour (same brightness)."""
    P, N, C, M, U, T = (np.array(a) for a in mesh)
    c, ax, up, side = _wheel_frame(piv)
    d = P - c
    a, v, h = d @ ax, d @ up, d @ side
    lit = (M == 14) & (np.abs(h) < .20) & (v > -.06) & (v < .26) & (a > .03) & (a < .40)
    lit &= (C.max(1) - C.min(1)) < .25                       # the white and pale marks, not the red needles
    if lit.any():
        L = _lum(C[lit])
        t = np.asarray(tint, float); t = t / max(_lum(t[None])[0], 1e-3)
        C = C.copy(); C[lit] = np.clip(L[:, None] * t, 0, 1)
    print("cluster: tinted", int(lit.sum()), "lit points")
    return (P, N, C, M, U, T)


def game_marks(out, body0, parts_txt):
    """The game's own guess at the inside (OneOffCars.cpp markCarInside), made here on what recab left unmarked. The
    game makes that guess only on a pack with no marks at all; once recab marks the cabin it takes every unmarked
    surface for the outside, so a truck's chrome fuel tank under the cab (the game's guess had it in) came out
    road-grimed in streaks. Same rule as the game: above the sill, inside the body's outline less 5 cm, away from
    the wheel arches; inward-facing paint and trim too."""
    ln = {l.split()[0] + (" " + l.split()[1] if l.startswith("axle") else ""): l.split() for l in open(parts_txt) if l.strip()}
    fz, rz = (float(v) for v in ln["axles"][1:3]) if "axles" in ln else (0.0, 0.0)
    tr = [float(v) for v in ln.get("track", ["track", "0", "0"])[1:3]]
    fr = float(np.abs(out["wheel_front"].ch[0][0][:, 1]).max()) if "wheel_front" in out else .34
    rr = float(np.abs(out["wheel_rear"].ch[0][0][:, 1]).max()) if "wheel_rear" in out else fr
    axles = ((fz, fr, tr[0] / 2), (rz, rr, (tr[1] if tr[1] > .1 else tr[0]) / 2))
    z0, z1 = float(body0[:, 2].min()), float(body0[:, 2].max())
    step = max(z1 - z0, 1e-3) / 40
    B = np.vstack([c[0] for c in out["body"].ch])
    ext = np.zeros(40)
    np.maximum.at(ext, np.clip(((B[:, 2] - z0) / step).astype(int), 0, 39), np.abs(B[:, 0]))
    n = 0
    for name, q in out.items():
        if name.startswith(("wheel_", "brake_", "glass")):
            continue
        chs = []
        for (P, N, C, M, U, T) in q.ch:
            P, N, M, U = (np.asarray(a) for a in (P, N, M, U))
            wide = ext[np.clip(((P[:, 2] - z0) / step).astype(int), 0, 39)]
            pm = (M == 0) | (M == 12)
            inside = (P[:, 1] > .30) & (np.abs(P[:, 0]) < wide - .05) & (P[:, 2] > z0 + .15) & (P[:, 2] < z1 - .15)
            for az, ar, ah in axles:
                if fz == 0.0 and rz == 0.0:
                    break
                wx = ah if ah > .1 else wide - .15
                inside &= ~(((P[:, 1] - ar) ** 2 + (P[:, 2] - az) ** 2 < (ar + .12) ** 2) & (np.abs(P[:, 0]) > wx - .30))
            within = (np.abs(P[:, 0]) < wide + .02) & (P[:, 2] > z0 - .02) & (P[:, 2] < z1 + .02)
            side = np.where(P[:, 0] < 0, -1.0, 1.0) * N[:, 0]
            inner = within & (pm | (M == 11)) & (((N[:, 1] < -.4) & (P[:, 1] > .6)) | ((side < -.5) & (P[:, 1] > .30)))
            sel = ((inside & pm) | inner) & (U[:, 1] > -.5)
            if sel.any():
                U = U.copy()
                U[sel, 1] = -1.0
                n += int(sel.sum())
            chs.append((P, N, C, M, U, T))
        q.ch = chs
    print("game marks: %d vertices the game took for the inside" % n)


def bake_cabin(out, added, first):
    """Ambient occlusion on the cabin: the trimmed surfaces of the body and doors, what dress() added and the wheel,
    baked with the whole car round them, lifted as our own cars' cabins are (.70 + .30 ao)."""
    import bpy
    for ob in list(bpy.data.objects):                         # (Blender's start-up cube would join the bake)
        bpy.data.objects.remove(ob, do_unlink=True)
    subs, back = {}, {}
    for name in ["body"] + [k for k in out if k.startswith("door_")]:
        P, N, C, M, U, T = out[name].ch[0]
        sel = (T >= first[name]).all(1)
        if not sel.any():
            continue
        used, inv = np.unique(T[sel], return_inverse=True)
        q = Part(name)
        q.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]
        subs[name] = q
        back[name] = used
    for i, a in enumerate(added):
        subs["add%d" % i] = a
    for k in ("steering_wheel", "gear_lever"):
        if k in out:
            subs[k] = out[k]
    subs = {k: q for k, q in subs.items() if q.ch and sum(len(c[5]) for c in q.ch)}   # (an empty part has nothing to bake)
    shell = Part("shell")
    shell.ch = [out[k].ch[0] for k in out if k == "body" or k.startswith("door_")]
    ao = pack.bake(subs, 32, .30, others=[shell])
    for k, q in subs.items():
        # light colours take half the shading: on white the bake's noise in tight corners read as dirty smudges
        lum = _lum(np.concatenate([c[2] for c in q.ch]))
        sh = pack.shade(q, np.where(lum > .55, .93 + .07 * ao[k], np.where(lum > .40, .85 + .15 * ao[k], .70 + .30 * ao[k])))
        if k in back:
            P, N, C, M, U, T = out[k].ch[0]
            C = C.copy()
            C[back[k]] = sh.ch[0][2]
            out[k].ch[0] = (P, N, C, M, U, T)
        elif k.startswith("add"):
            added[int(k[3:])].ch = sh.ch
        else:
            out[k].ch = sh.ch
    print("cabin AO baked:", {k: q.tris() for k, q in subs.items()})


def outside_lost(orig, out, cab):
    """The tool may only change the cabin: per part, the triangles outside the cabin's box (the body's nose, grille,
    lamps, panels) must all still be there. (A cleanup step meant for an edge-on shelf under the dash once took a
    van's grille slats and cars' nose pieces with it.) Returns [(part, kept, had)] for every part that lost any."""
    lost = []
    for name, mesh in orig.items():
        P, T = np.asarray(mesh[0], float), np.asarray(mesh[5])
        if not len(T):
            continue
        had = int((~cab.inside(P[T].mean(1))).sum())
        if not had:
            continue
        kept = 0
        q = out.get(name)
        for ch in (q.ch if q is not None else []):
            Pq, Tq = np.asarray(ch[0], float), np.asarray(ch[5])
            if len(Tq):
                kept += int((~cab.inside(Pq[Tq].mean(1))).sum())
        if kept < had:
            lost.append((name, kept, had))
    return lost


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    slug, src, dst = args[:3]
    parts = sys.argv[sys.argv.index("--parts") + 1] if "--parts" in sys.argv else os.path.join(os.path.dirname(src), slug + ".parts")
    spec = dict(SPECS[slug])
    if "--check" in sys.argv:
        # recab.py SLUG ORIGINAL FINISHED --check: only the outside-the-cabin check, on a pack built before
        seats, size = read_parts(parts)
        cab = Cabin(seats, size)
        for k in ("floor", "z0", "z1", "roof"):
            if k in spec:
                setattr(cab, k, float(spec[k]))
        done = pack.read(dst)
        out = {}
        for name, mesh in done.items():
            q = Part(name)
            q.ch = [mesh]
            out[name] = q
        lost = outside_lost(pack.read(src), out, cab)
        print(slug + ":", "FAILED, lost outside the cabin: " + ", ".join("%s %d of %d" % x for x in lost) if lost else "outside the cabin intact")
        sys.exit(2 if lost else 0)
    # the make's cabin choices (colours, trim codes, gauges, shift) as its build_car style gives them
    sty = os.path.join(HERE, "..", "styles", slug + ".json")
    if os.path.exists(sty):
        import json
        cabs = json.load(open(sty)).get("cab", {})
        spec["cab"] = {k: (tuple(v) if isinstance(v, list) and not (v and isinstance(v[0], int) and isinstance(v[1], list)) else
                           ((v[0], tuple(v[1]), *v[2:]) if isinstance(v, list) else v)) for k, v in cabs.items()}
    spec["cab"] = dict(spec.get("cab", {}), **spec.get("cabx", {}))   # the make's dash: screen, vents, dials, climate
    seats, size = read_parts(parts)
    cab = Cabin(seats, size)
    cab.front_bench = bool(spec.get("front_bench"))
    if "floor" in spec:   # a van's floor sits far below its seats (hip - .32 is a car's)
        cab.floor = float(spec["floor"])
    if "z0" in spec:      # a bus: the whole saloon behind the driver, not just a car's two rows
        cab.z0 = float(spec["z0"])
    if "z1" in spec:      # a cab with its hood right under the windscreen: the cabin stops at the glass
        cab.z1 = float(spec["z1"])
    if "roof" in spec:    # a bus's arched ceiling: all of it inside the cabin, so it isn't coded in a zigzag band
        cab.roof = float(spec["roof"])
    m = pack.read(src)
    bp = spec.get("body_part")
    if bp:
        # a tilt cab (the pumper): the cabin is its own moving piece, not in the body. It is worked on as "body" and
        # the two swap back before writing
        m = {("body" if k == bp else bp if k == "body" else k): v for k, v in m.items()}
    out = {}
    added = []
    kitp, moved = (None, {})
    if "--rebuild" in sys.argv:
        kitp, moved = rebuild(m, cab, spec, parts)
        added.append(kitp)
    door_add = {}
    first = {}                                               # per mesh: where its trimmed (cabin) vertices begin
    for name, mesh in m.items():
        P, N, C, M, U, T = mesh
        first[name] = len(P)
        if name == "body" and "--rebuild" not in sys.argv:
            # a thin shelf the model has across both footwells under the dash, seen edge-on as a pale line floating
            # over the footwells' front wall: taken out (the footwell wall dress() closes stands behind it)
            lab, k = _comps(P, T)
            order = np.argsort(lab)
            bounds = np.searchsorted(lab[order], np.arange(k + 1))
            gone = np.zeros(len(T), bool)
            for i in range(k):
                idx = order[bounds[i]:bounds[i + 1]]
                if not len(idx):
                    continue
                Q = P[T[idx].ravel()]
                lo, hi = Q.min(0), Q.max(0)
                if not spec.get("keep_shelf") and (hi - lo)[1] < .015 and (hi - lo)[0] > .9 and lo[2] > cab.zf + .8 and hi[2] < cab.z1 and cab.floor + .15 < lo[1] < cab.hipy + .25:   # (not the grille's slats)
                    gone[idx] = True
            if gone.any():
                print("body: took out", int(gone.sum()), "triangles of an edge-on shelf")
                T = T[~gone]
                mesh = (P, N, C, M, U, T)
                m["body"] = mesh
        if name == "body" and spec.get("dials"):
            P, n_open = open_cluster(np.asarray(P, float), np.asarray(T), np.asarray(C), np.asarray(M), cab)
            print("cluster: moved", n_open, "covering panels behind the dial faces")
            mesh = (P, N, C, M, U, T)
            m["body"] = mesh
        if name == "body":
            code, seat = classify_body(P, N, C, M, U, T, cab, spec)
            if "--rebuild" not in sys.argv:
                dp, dmoved, door_add = dress(m, cab, spec, code, parts)
                added.append(dp)
                moved.update(dmoved)
            st = TR.seam_stitch(P, N, T, np.where(seat)[0], spec["thread"], crease=spec.get("crease", 44.0),
                                min_len=spec.get("stitch_min", .012), max_turn=spec.get("stitch_turn", 100.0),
                                min_run=spec.get("stitch_run", .12), fcol=C[T[np.where(seat)[0], 0]],
                                valley_run=spec.get("valley_run", .35))
            if spec.get("stitches", True):   # (a heat-welded vinyl bench has none: dashes on every pleat lit up pale)
                added.append(st)
            else:
                st = Part("stitch")
            print("body: coded", int((code > 0).sum()), "of", len(T), "triangles; seats", int(seat.sum()), "stitches", st.tris())
            if spec.get("keep_floor"):
                # a van's and the access cab's floor is vvslov's glossy rubber: the sky in it gave it its shape, and
                # as matte carpet it read as a hole. It keeps its own material; the mats still lie on it
                if spec.get("floor_lift"):
                    # a bus's saloon floor modelled near-black: it read as a pit down the aisle. Lifted to a charcoal
                    # rubber, its hue and gloss kept (vertices shared with the walls move too: only the floor's own)
                    fl = code == CARPET
                    other = np.zeros(len(P), bool)
                    other[T[~fl].ravel()] = True
                    vs = np.setdiff1d(np.unique(T[fl].ravel()), np.where(other)[0])
                    C = np.array(C, float)
                    C[vs, :3] = _tone(C[vs, :3], spec["floor_lift"], 1.0, knee=1.0)
                    mesh = (P, N, C, M, U, T)
                code = np.where(code == CARPET, 0, code)
            if spec.get("mark_rest"):
                # what stays untrimmed inside the cabin (chrome, lettering, the parts leave_bright keeps) is still the
                # inside: uv.y -1, or the game takes it for the outside and cakes it in road grime
                P_, N_, C_, M_, U_, T_ = (np.asarray(a_) for a_ in mesh)
                ce = P_[T_].mean(1)
                gx = float(np.abs(m["glass_body"][0][:, 0]).max()) if "glass_body" in m else cab.halfw
                # (only within the glass's width and above the floor: the cabin box also takes in the fuel tank and
                # steps under the doors, which went dark marked as inside)
                rest = (code <= 0) & cab.inside(ce) & (np.abs(ce[:, 0]) < gx + .03) & (ce[:, 1] > cab.floor - .02)
                vi = np.unique(T_[rest].ravel())
                U_ = U_.copy()
                U_[vi[U_[vi, 1] > -.5], 1] = -1.0
                mesh = (P_, N_, C_, M_, U_, T_)
                print("body: marked inside, untrimmed", int(rest.sum()))
            mesh = apply(mesh, code, spec)
            if spec.get("cluster"):
                mesh = tint_cluster(mesh, read_pivots(parts)["steering_wheel"], spec["cluster"])
        elif name.startswith("door_"):
            side = 1.0 if P[:, 0].mean() > 0 else -1.0
            code = classify_door(P, N, C, M, U, T, cab, spec, side)
            print(name + ": coded", int((code > 0).sum()), "of", len(T))
            mesh = apply(mesh, code, spec)
        elif name in moved:
            q = Part(name)
            q.ch = moved[name].ch if hasattr(moved[name], "ch") else [moved[name]]
            out[name] = q
            continue
        elif name == "steering_wheel":
            code = np.where(M[T[:, 0]] == PLAIN, float(spec["wheel"]), 0.0)
            hub = P[T].mean(1)
            c0 = P.mean(0)
            # the rim (the ring's outer half), not the hub and spokes: moulded plastic there
            r = np.linalg.norm((hub - c0)[:, [0, 1]], axis=1)
            code[(code > 0) & (r < .75 * r.max())] = MOULDED

            def wear(Q, kc, c0=c0):
                # hands at ten to two: the rim's upper sides
                d = Q - c0
                a = np.arctan2(d[:, 1], np.abs(d[:, 0]))
                return np.where(kc == spec["wheel"], .0018 * np.clip(1 - np.abs(a - .6) / .5, 0, 1), 0.0)
            if "wheel_gain" in spec:   # a glossy coloured wheel turned matte reads lighter: back to how it read
                C = np.array(C, float)
                C[:, :3] = np.clip(C[:, :3] * spec["wheel_gain"], 0, 1)
                mesh = (P, N, C, M, U, T)
            mesh = apply(mesh, code, spec, wear)
            mesh = reshape_wheel(mesh, read_pivots(parts)["steering_wheel"], spec)
            print("steering wheel: coded", int((code > 0).sum()), "shape", spec.get("wheel_shape", "round"))
        elif name.startswith(("gear_lever", "glovebox", "visor_")):
            code = np.where(M[T[:, 0]] == PLAIN, float(MOULDED), 0.0)
            mesh = apply(mesh, code, spec)
        q = Part(name)
        q.ch = [tuple(np.asarray(a) for a in mesh)]
        out[name] = q
    if "--rebuild" not in sys.argv and "--no-ao" not in sys.argv:
        bake_cabin(out, added, first)
    for st in added:
        out["body"].ch += st.ch
    for dn, q in (door_add.items() if "--rebuild" not in sys.argv else []):
        out[dn].ch += q.ch
    if bp:
        out = {(bp if k == "body" else "body" if k == bp else k): v for k, v in out.items()}
    if spec.get("game_marks"):
        game_marks(out, pack.read(src)["body"][0], parts)
    lost = outside_lost(pack.read(src), out, cab)
    if lost:
        print("FAILED: geometry outside the cabin was lost:", ", ".join("%s %d of %d" % x for x in lost))
        sys.exit(2)
    pack.write(dst, out)
    print("wrote", dst)


if __name__ == "__main__":
    main()
