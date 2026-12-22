"""Flat pictures of badges: SVG for signs, ads, dealerships and the contact sheet.

The shading is the same for every badge (light from the top left): metals get a polished
gradient and a bevel highlight, enamel a soft sheen, glow a bloom.
"""
import itertools

import geom as G
from badge import METALS, hexrgb

_ids = itertools.count()


def _d(g, flip=True):
    out = []
    for p in G.polys(g):
        for ring in [p.exterior] + list(p.interiors):
            pts = list(ring.coords)
            out.append('M' + ' L'.join('%.4f %.4f' % (x, -y if flip else y) for x, y in pts) + 'Z')
    return ' '.join(out)


def _hex(rgb):
    return '#%02x%02x%02x' % tuple(max(0, min(255, int(c * 255))) for c in rgb)


def _shade(rgb, k):
    return tuple(min(1.0, c * k) for c in rgb)


def _metal_grad(gid, rgb):
    stops = [(0, 1.18), (0.35, 1.0), (0.5, 0.48), (0.56, 0.62), (0.8, 1.05), (1, 0.75)]
    s = ''.join('<stop offset="%g" stop-color="%s"/>' % (o, _hex(_shade(rgb, k))) for o, k in stops)
    return '<linearGradient id="%s" x1="0" y1="0" x2="0.25" y2="1">%s</linearGradient>' % (gid, s)


def _flat_grad(gid, rgb, top=1.12, bottom=0.82):
    return ('<linearGradient id="%s" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="%s"/>'
            '<stop offset="1" stop-color="%s"/></linearGradient>' % (gid, _hex(_shade(rgb, top)), _hex(_shade(rgb, bottom))))


def finish_rgb(f):
    if isinstance(f, tuple):
        return hexrgb(f[1])
    if f in METALS:
        return METALS[f][0]
    return {'black': (0.03, 0.03, 0.035), 'white': (0.93, 0.93, 0.9), 'paint': (0.55, 0.08, 0.08)}[f]


def badge_svg(b, size=200, pad=0.08, background=None, paint='#8c1414'):
    x0, y0, x1, y1 = b.bounds()
    w, h = x1 - x0, y1 - y0
    m = max(w, h) * pad
    vb = (x0 - m, -(y1 + m), w + 2 * m, h + 2 * m)
    uid = next(_ids)
    defs = []
    body = []
    # Shared filters: drop shadow and bevel lighting.
    sh, bev, glow = 'sh%d' % uid, 'bv%d' % uid, 'gl%d' % uid
    k = max(w, h)
    defs.append('<filter id="%s" x="-20%%" y="-20%%" width="140%%" height="140%%"><feGaussianBlur in="SourceAlpha" '
                'stdDeviation="%g"/><feOffset dx="%g" dy="%g"/><feComponentTransfer><feFuncA type="linear" '
                'slope="0.55"/></feComponentTransfer><feMerge><feMergeNode/><feMergeNode in="SourceGraphic"/>'
                '</feMerge></filter>' % (sh, 0.008 * k, 0.006 * k, 0.01 * k))
    defs.append('<filter id="%s"><feGaussianBlur in="SourceAlpha" stdDeviation="%g" result="b"/>'
                '<feSpecularLighting in="b" surfaceScale="%g" specularConstant="0.9" specularExponent="22" '
                'lighting-color="#ffffff" result="s"><feDistantLight azimuth="225" elevation="42"/>'
                '</feSpecularLighting><feComposite in="s" in2="SourceAlpha" operator="in" result="s2"/>'
                '<feComposite in="SourceGraphic" in2="s2" operator="arithmetic" k1="0" k2="1" k3="0.75" k4="0"/>'
                '</filter>' % (bev, 0.006 * k, 3.0))
    defs.append('<filter id="%s" x="-30%%" y="-30%%" width="160%%" height="160%%"><feGaussianBlur stdDeviation="%g" '
                'result="g"/><feMerge><feMergeNode in="g"/><feMergeNode in="g"/><feMergeNode in="SourceGraphic"/>'
                '</feMerge></filter>' % (glow, 0.02 * k))
    layers = sorted(b.layers, key=lambda l: l.z1)
    for i, l in enumerate(layers):
        f = l.finish
        gid = 'g%d_%d' % (uid, i)
        if isinstance(f, tuple) and f[0] == 'glow':
            rgb = hexrgb(f[1])
            fill = _hex(rgb)
            filt = glow
        elif f == 'paint':
            rgb = hexrgb(paint)
            defs.append(_flat_grad(gid, rgb, 1.25, 0.7))
            fill, filt = 'url(#%s)' % gid, bev
        elif isinstance(f, str) and f in METALS:
            defs.append(_metal_grad(gid, METALS[f][0]))
            fill, filt = 'url(#%s)' % gid, bev
        else:
            rgb = finish_rgb(f)
            defs.append(_flat_grad(gid, rgb, 1.2 if f != 'black' else 4.0, 0.8))
            fill, filt = 'url(#%s)' % gid, (bev if l.z1 - l.z0 > 0.025 else None)
        d = _d(l.shape)
        raised = i > 0 and l.z0 > 0.02
        g = '<path d="%s" fill="%s" fill-rule="evenodd"%s/>' % (d, fill, ' filter="url(#%s)"' % filt if filt else '')
        if raised or i == 0:
            g = '<g filter="url(#%s)">%s</g>' % (sh, g)
        body.append(g)
    bg = '<rect x="%g" y="%g" width="%g" height="%g" fill="%s"/>' % (vb[0], vb[1], vb[2], vb[3], background) if background else ''
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%g %g %g %g" width="%d" height="%d">'
            '<defs>%s</defs>%s%s</svg>' % (vb[0], vb[1], vb[2], vb[3], size * vb[2] / max(vb[2], vb[3]),
                                         size * vb[3] / max(vb[2], vb[3]), ''.join(defs), bg, ''.join(body)))


def shape_svg(g, colour='#e8e8e8', size=200, pad=0.06):
    """A plain one-colour picture of a shape (wordmarks on signs)."""
    x0, y0, x1, y1 = g.bounds
    w, h = x1 - x0, y1 - y0
    m = max(w, h) * pad
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%g %g %g %g" height="%d"><path d="%s" fill="%s" '
            'fill-rule="evenodd"/></svg>' % (x0 - m, -(y1 + m), w + 2 * m, h + 2 * m, size, _d(g), colour))
