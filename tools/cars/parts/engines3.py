"""Engine tops for longitudinal truck engines (library space as engines2: X across the car, Y back to front, Z up).

The medium trucks (Fraud F-650/F-750, Garland G-550/G-650/G-750, Internationale Workstir/Snowstir) were handed over
sharing one inline-six bay. Each make gets the engine its real class of truck carries:

  i6_diesel_top   an inline-six diesel as in a medium-duty International: one long cast rocker cover with its
                  bolts, lifting eyes front and back, six steel injector lines from the pump on the intake side
                  bent over to each injector, the long cast intake manifold with its grid heater and a swept
                  elbow turning up and forward into the crossover pipe to the air box, oil filler, the fuel filter
                  head on a bracket, CCV breather hose
  v8_gas_top      a big-block-size gas V8 as in the Fraud F-650/750 7.3: two cam covers leaning out of the vee with
                  coil-on-plug units and their loom, a composite intake manifold in the valley with eight runner
                  ribs and the engine's size moulded on, throttle body at the front with its boot to the air box,
                  fuel rail crossover, PCV hose
  v8_diesel_top   a turbo V8 diesel under its big moulded cover as in a Garland medium truck: the cover with ribs,
                  raised lettering and grommet bolts, the two cam cover edges showing at its sides, the oil filler
                  through it, the fuel filter housing in front of it, the turbo inlet in the valley with the big
                  intake tube forward to the air box

Each takes c = the middle of the head deck (the joint under the rocker/cam cover, on the engine's centre line for a
V), L = the head length along the car, air_at = the air box outlet (or None).
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector, Matrix
from engines2 import _m, _in, _tube, _ribbed, _bez, _letters, _coil, _bolt, _throttle

FWD = Vector((0, 1, 0)); UP = Vector((0, 0, 1))

def _m3():
    m = _m()
    m.update(steel=mat('e3_steel', (.42, .42, .43), .85, .38), red_cast=mat('e3_red_cast', (.13, .035, .03), .2, .6),
             gray_cast=mat('e3_gray_cast', (.20, .21, .22), .4, .6), filt=mat('e3_filter', (.55, .53, .48), 0, .7),
             blue_cast=mat('e3_blue_cast', (.06, .09, .16), .2, .55), yellow=mat('e3_yellow', (.24, .19, .045), 0, .65))
    return m

def _intake_pipe(m, p0, d0, air_at, r, name, via=None):
    """A moulded intake pipe from p0 (leaving along d0) to the air box, with rubber couplers and clamps at both ends;
    via = a point it passes (beside an engine cover rather than over it)."""
    if air_at is None: return
    tgt = Vector(air_at); d0 = Vector(d0).normalized()
    if via is None:
        pts = _bez(p0, p0 + d0 * .14, tgt + (p0 - tgt).normalized() * .08 + UP * .03, tgt, 16)
    else:
        via = Vector(via); dv = (tgt - p0).normalized()
        pts = _bez(p0, p0 + d0 * .10, via - dv * .10, via, 8)[:-1] + _bez(via, via + dv * .10, tgt + (via - tgt).normalized() * .06, tgt, 8)
    part(name, lambda bm: _tube(bm, pts[1:-1], r, 20), m['rubber'])
    def couplers(bm):
        for a, b in ((pts[0], pts[1]), (pts[-2], pts[-1])):
            _ribbed(bm, a, b, r + .004, 3, .003)
    part(name + '_cpl', couplers, m['cam'])
    def clamps(bm):
        for a, b in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            d = (b - a).normalized(); cyl(bm, a + d * .004, a + d * .014, r + .009, 22)
    part(name + '_clamps', clamps, m['bolt'])

def i6_diesel_top(c=(0, 0, 1.2), L=.66, air_at=None, tb_side=1, brand='INTERNATIONALE', badge='DT 7.6  DIESEL'):
    """tb_side = the side (+X/-X) the intake manifold and injection pump are on."""
    m = _m3(); c = Vector(c); s = float(tb_side); W = .19
    # the rocker cover: one long casting with a raised centre spine, a flange and its bolt row, cast ribs at the ends
    def cover(bm):
        rbox(bm, c + UP * .012, (W + .02, L * 1.02, .024), .006, 2)              # flange on the head
        rbox(bm, c + UP * .050, (W, L * .98, .060), .020, 3)
        rbox(bm, c + UP * .084 + Vector((-s * .02, 0, 0)), (W * .45, L * .90, .018), .008, 2)
        for k in range(7): rbox(bm, c + UP * .060 + Vector((s * W * .32, -L * .42 + k * L * .14, 0)), (W * .22, .012, .05), .004, 1)
    part('e3_rocker', cover, m['red_cast'])
    part('e3_rocker_bolts', lambda bm: [_bolt(bm, c + Vector((sx * (W * .5 + .002), -L * .47 + k * L * .094, .025)), r=.0058)
                                        for k in range(11) for sx in (1, -1)], m['bolt'])
    # lifting eyes, front and back
    def eyes(bm):
        for sy, sx in ((1, s), (-1, -s)):
            b = c + Vector((sx * (W * .5 + .03), sy * L * .50, .02))
            rbox(bm, b, (.012, .05, .05), .004, 1)
            cyl(bm, b + Vector((0, -.02, .03)), b + Vector((0, .02, .03)), .018, 18)
    part('e3_eyes', eyes, m['steel'])
    # the intake manifold along the pump side, its grid-heater block at the front and the elbow turning up and forward
    mx = c + Vector((s * (W * .5 + .055), 0, -.02))
    def manifold(bm):
        rbox(bm, mx, (.085, L * .94, .085), .025, 3)
        for k in range(6): rbox(bm, mx + Vector((-s * .045, -L * .39 + k * L * .156, -.015)), (.03, .07, .07), .01, 2)   # ports
        rbox(bm, mx + FWD * (L * .52), (.11, .07, .11), .012, 2)                                                  # grid heater
        cyl(bm, mx + FWD * (L * .56), mx + FWD * (L * .56 + .03) + UP * .04, .046, 24)
    part('e3_manifold', manifold, m['cast'])
    part('e3_heater_term', lambda bm: (cyl(bm, mx + FWD * (L * .52) + Vector((s * .058, 0, .02)), mx + FWD * (L * .52) + Vector((s * .078, 0, .02)), .007, 10),
                                       cyl(bm, mx + FWD * (L * .52) + Vector((s * .058, 0, -.02)), mx + FWD * (L * .52) + Vector((s * .078, 0, -.02)), .007, 10)), m['brass'])
    _intake_pipe(m, mx + FWD * (L * .56 + .03) + UP * .045, FWD + UP * 1.2, air_at, .045, 'e3_crossover')
    # six steel injector lines from the pump (low on the pump side, behind the manifold) up over it to each injector
    pump = c + Vector((s * (W * .5 + .12), -L * .35, -.10))
    def lines(bm):
        for k in range(6):
            inj = c + Vector((s * W * .30, -L * .39 + k * L * .156, .075))
            a = pump + Vector((0, k * .014, .03)); mid = Vector((inj.x + s * .13, inj.y - .03, inj.z + .02))
            _tube(bm, _bez(a, a + UP * .09, mid + Vector((s * .04, 0, .0)), inj, 12), .0042, 8)
    part('e3_inj_lines', lines, m['steel'])
    part('e3_injectors', lambda bm: [cyl(bm, c + Vector((s * W * .30, -L * .39 + k * L * .156, .07)), c + Vector((s * W * .30, -L * .39 + k * L * .156, .094)), .011, 12)
                                     for k in range(6)], m['bolt'])
    part('e3_line_clamps', lambda bm: [rbox(bm, c + Vector((s * (W * .5 + .09), -L * .39 + k * L * .156 + .04, .06)), (.012, .06, .014), .003, 1) for k in range(0, 6, 2)], m['rubber'])
    # oil filler on the cover, the CCV breather and its hose back to the intake
    fil = c + Vector((-s * W * .22, L * .30, .092))
    part('e3_filler', lambda bm: (cyl(bm, fil, fil + UP * .022, .030, 24), cyl(bm, fil + UP * .022, fil + UP * .030, .036, 6)), m['yellow'])
    _letters('OIL', fil + UP * .0305, .014, m['letter'])
    ccv = c + Vector((-s * W * .18, -L * .42, .09))
    part('e3_ccv', lambda bm: rbox(bm, ccv + UP * .02, (.07, .08, .045), .012, 2), m['cam'])
    part('e3_ccv_hose', lambda bm: _tube(bm, _bez(ccv + UP * .03, ccv + UP * .10, mx + Vector((0, -L * .30, .12)), mx + Vector((0, -L * .22, .045)), 12), .011, 12), m['rubber'])
    # fuel filter head on its bracket at the back corner, with the spin-on filter and water drain
    ff = c + Vector((-s * (W * .5 + .07), -L * .44, -.02))
    part('e3_ff_head', lambda bm: (rbox(bm, ff + UP * .05, (.07, .07, .04), .008, 2), rbox(bm, ff + Vector((s * .04, 0, .05)), (.02, .09, .012), .003, 1)), m['cast'])
    part('e3_ff', lambda bm: (cyl(bm, ff + UP * .03, ff - UP * .12, .042, 24), cyl(bm, ff - UP * .12, ff - UP * .125, .036, 24)), m['filt'])
    part('e3_ff_lines', lambda bm: (_tube(bm, _bez(ff + Vector((.02, .02, .07)), ff + Vector((.02, .05, .16)), pump + Vector((0, -.05, .10)), pump + Vector((0, -.02, .02)), 10), .0045, 8),
                                    _tube(bm, _bez(ff + Vector((-.02, .02, .07)), ff + Vector((-.02, .06, .14)), pump + Vector((-s * .03, -.06, .06)), pump + Vector((-s * .03, -.03, .0)), 10), .0045, 8)), m['rubber'])
    _letters(brand, c + Vector((-s * .02, -L * .12, .0935)), .030, m['letter'], rot_z=math.pi / 2)
    _letters(badge, c + Vector((-s * .02, L * .16, .0935)), .022, m['letter'], rot_z=math.pi / 2)

def v8_gas_top(c=(0, 0, 1.2), L=.58, air_at=None, tb_side=1, brand='FRAUD', badge='7.3  V8'):
    m = _m3(); c = Vector(c); lean = math.radians(28); half = .175
    for sg in (1, -1):                                          # the banks, at +X and -X, leaning out
        M = Matrix.Translation(c + Vector((sg * half, 0, .0))) @ Matrix.Rotation(sg * lean, 4, 'Y')
        def cam(bm):
            rbox(bm, (0, 0, .012), (.15, L * 1.0, .024), .006, 2)
            rbox(bm, (0, 0, .045), (.13, L * .96, .05), .016, 3)
            for k in range(5): rbox(bm, (sg * .035, -L * .40 + k * L * .2, .073), (.04, .012, .01), .003, 1)
        part('e3_cam%d' % sg, lambda bm, M=M, cam=cam: _in(bm, M, cam), m['cast'])   # cast aluminium cam covers either side of the black intake
        part('e3_cam_bolts%d' % sg, lambda bm, M=M: [_in(bm, M, lambda b, y=y, x=x: _bolt(b, (x, y, .026))) for y in (-L * .46, -L * .23, 0, L * .23, L * .46) for x in (-.073, .073)], m['bolt'])
        def coils(bm, sg=sg):                                   # four plugs per bank, on the outer side of each cover
            for k in range(4):
                y = -L * .36 + k * L * .24
                _in(bm, M, lambda b, y=y: _coil(b, (sg * .036, y, .04), (0, 0, 1), None, .07))
        part('e3_coils%d' % sg, coils, m['coil'])
        part('e3_conn%d' % sg, lambda bm, M=M, sg=sg: [_in(bm, M, lambda b, y=y: rbox(b, (sg * .056, -L * .36 + y * L * .24, .105), (.016, .02, .014), .002, 1)) for y in range(4)], m['conn'])
        pts = [M @ Vector((sg * .07, -L * .44 + t * L * .88, .112)) for t in (i / 9 for i in range(10))]
        part('e3_loom%d' % sg, lambda bm, pts=pts: _tube(bm, pts, .0075, 10), m['loom'])
    # the composite intake manifold in the valley: body, runner ribs fanning to both banks, the size moulded on top
    def intake(bm):
        rbox(bm, c + UP * .085, (.125, L * .90, .075), .028, 3)
        for k in range(4):
            y = -L * .36 + k * L * .24
            for sg in (1, -1):
                cyl(bm, c + Vector((sg * .04, y + sg * .02, .095)), c + Vector((sg * .115, y + sg * .02, .055)), .020, 14)
        rbox(bm, c + Vector((0, L * .47, .09)), (.12, .06, .09), .02, 2)
    part('e3_intake', intake, m['cover'])
    part('e3_rail', lambda bm: [cyl(bm, c + Vector((sg * .078, -L * .42, .118)), c + Vector((sg * .078, L * .40, .118)), .0085, 12) for sg in (1, -1)] +
                               [_tube(bm, _bez(c + Vector((.078, -L * .42, .118)), c + Vector((.078, -L * .5, .15)), c + Vector((-.078, -L * .5, .15)), c + Vector((-.078, -L * .42, .118)), 10), .005, 8)], m['steel'])
    _letters(brand, c + Vector((0, -L * .12, .1235)), .030, m['letter'], rot_z=math.pi / 2)
    _letters(badge, c + Vector((0, L * .17, .1235)), .034, m['letter'], rot_z=math.pi / 2)
    part('e3_intake_bolts', lambda bm: [_bolt(bm, c + Vector((sx * .07, sy * L * .40, .123)), r=.006) for sx in (1, -1) for sy in (1, -1)], m['bolt'])
    _throttle(m, c + Vector((0, L * .50, .09)), FWD, air_at, r=.040)
    pcv = c + Vector((-.13, L * .30, .11))
    part('e3_pcv', lambda bm: _tube(bm, _bez(pcv, pcv + UP * .05, c + Vector((-.05, L * .52, .16)), c + Vector((-.04, L * .52, .11)), 10), .008, 10), m['rubber'])
    fil = c + Vector((.19, L * .30, .09))
    part('e3_filler', lambda bm: (cyl(bm, fil, fil + UP * .02, .026, 20), cyl(bm, fil + UP * .02, fil + UP * .028, .031, 6)), m['cam'])

def v8_diesel_top(c=(0, 0, 1.2), L=.62, air_at=None, tb_side=1, brand='GARLAND', badge='6.6  TURBO DIESEL'):
    m = _m3(); c = Vector(c); half = .15; lean = math.radians(22)
    for sg in (1, -1):                                          # cam cover edges showing at the sides of the cover
        M = Matrix.Translation(c + Vector((sg * half, 0, 0))) @ Matrix.Rotation(sg * lean, 4, 'Y')
        part('e3_cam%d' % sg, lambda bm, M=M: _in(bm, M, lambda b: (rbox(b, (0, 0, .012), (.15, L, .024), .006, 2), rbox(b, (0, 0, .04), (.13, L * .96, .04), .014, 3))), m['cast'])
        part('e3_cam_bolts%d' % sg, lambda bm, M=M, sg=sg: [_in(bm, M, lambda b, y=y: _bolt(b, (sg * .073, y, .026))) for y in (-L * .46, -L * .23, 0, L * .23, L * .46)], m['bolt'])
    # the turbo in the valley at the back and the big intake tube from its inlet forward to the air box
    tb = c + Vector((0, -L * .30, .10))
    part('e3_turbo', lambda bm: (cyl(bm, tb + Vector((-.06, 0, 0)), tb + Vector((.06, 0, 0)), .065, 28), cyl(bm, tb + Vector((.06, 0, 0)), tb + Vector((.075, 0, 0)), .05, 28)), m['cast'])
    part('e3_turbo_housing', lambda bm: cyl(bm, tb + Vector((-.10, 0, 0)), tb + Vector((-.06, 0, 0)), .075, 28), m['gray_cast'])
    inlet = tb + Vector((.075, 0, 0))
    _intake_pipe(m, inlet + Vector((.012, 0, 0)), Vector((1, 0, 0)), air_at, .052, 'e3_intake_tube',
                 via=c + Vector((.25, L * .15, .09)))
    # the moulded cover: wide dome, raised edge, ribs, the lettering, a textured badge panel, four grommets
    top = c + Vector((0, L * .10, .17))
    def ecover(bm):
        rbox(bm, top, (.40, L * .72, .04), .02, 3)
        rbox(bm, top + UP * .022, (.32, L * .56, .014), .008, 2)
        for k in range(8): rbox(bm, top + Vector((-.17, -L * .30 + k * L * .085, .012)), (.012, .04, .012), .003, 1)
        for k in range(8): rbox(bm, top + Vector((.17, -L * .30 + k * L * .085, .012)), (.012, .04, .012), .003, 1)
    part('e3_ecover', ecover, m['cover'])
    part('e3_ecover_grom', lambda bm: [_bolt(bm, top + Vector((sx * .18, sy * L * .33, .02)), r=.008) for sx in (1, -1) for sy in (1, -1)], m['rubber'])
    _letters(brand, top + Vector((0, L * .16, .0305)), .036, m['letter'])
    _letters(badge, top + Vector((0, -L * .06, .0305)), .024, m['letter'])
    fil = top + Vector((-.14, -L * .28, .02))
    part('e3_filler', lambda bm: (cyl(bm, fil, fil + UP * .022, .03, 24), cyl(bm, fil + UP * .022, fil + UP * .030, .035, 6)), m['yellow'])
    # fuel filter housing in front of the cover, with its lines
    ff = c + Vector((-.06, L * .50, .10))
    part('e3_ff', lambda bm: (cyl(bm, ff, ff + UP * .11, .048, 26), cyl(bm, ff + UP * .11, ff + UP * .125, .054, 8)), m['cam'])
    part('e3_ff_lines', lambda bm: (_tube(bm, _bez(ff + Vector((.05, 0, .03)), ff + Vector((.10, -.04, .03)), c + Vector((.10, L * .30, .05)), c + Vector((.12, L * .22, .03)), 10), .005, 8),
                                    _tube(bm, _bez(ff + Vector((-.05, 0, .03)), ff + Vector((-.10, -.04, .03)), c + Vector((-.12, L * .30, .05)), c + Vector((-.12, L * .22, .03)), 10), .005, 8)), m['rubber'])
