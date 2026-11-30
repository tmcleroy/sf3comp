#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
#
# The sf3comp icon, written as icon.svg: "III" over "COMP", flat faces with a deep drop down and to the right like a
# 90s arcade logo, filled in bands of fire colours (yellow to red, after the colours of 3rd Strike's title screen)
# inside a gold outline. The letters are open-licence fonts' outlines (fonts/: Cinzel Black for III, Rubik Mono One
# for COMP, both SIL OFL 1.1). Drawn from scratch: no maker's logo, no lettering or art from a game.
#
#   python3 assets/icon/icon.py && <recomp-common>/tools/make_icons.sh assets/icon/icon.svg assets/icon android/app/src/main/res
#
# Needs fontTools and shapely (pip install fonttools shapely). The tile and colours follow recomp-common's
# docs/ICONS.md. The SVG has no transform= and no gradients, as make_icons.sh's renderer needs: polygons, and paths of
# straight lines (even-odd, for the holes in O and P); the tile is the only shape with rx="224".
import io
import math
import os

from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from shapely import affinity
from shapely.geometry import Point, Polygon
from shapely.ops import unary_union

HERE = os.path.dirname(os.path.abspath(__file__))
FIRE = ['#fff4b0', '#ffd640', '#ffae2b', '#ff861c', '#f05a1a', '#c8331a']  # (the face's bands, top to bottom)
GOLD, GOLD_DARK = '#ffc93c', '#a8650c'                                      # (the outline and its outer edge)
DROP = ['#8a2a0c', '#6a1e08', '#4a1406', '#2e0c04']                         # (the drop's walls, lit to dark)


def font(name, weight=None):
    f = TTFont(os.path.join(HERE, 'fonts', name))
    if weight:  # (Cinzel is a variable font: its Black)
        f = instancer.instantiateVariableFont(f, {'wght': weight})
        buf = io.BytesIO(); f.save(buf); buf.seek(0); f = TTFont(buf)
    return f


class Flat(BasePen):
    """A glyph's outline as straight-line contours (curves cut into short lines)."""
    def __init__(self, glyphs):
        super().__init__(glyphs); self.contours = []; self.c = []
    def _moveTo(self, p): self.c = [p]
    def _lineTo(self, p): self.c.append(p)
    def _curveToOne(self, a, b, c):
        p = self.c[-1]
        for k in range(1, 9):
            t = k / 8; u = 1 - t
            self.c.append(tuple(u**3 * p[i] + 3 * u * u * t * a[i] + 3 * u * t * t * b[i] + t**3 * c[i] for i in (0, 1)))
    def _qCurveToOne(self, a, b):
        p = self.c[-1]
        for k in range(1, 7):
            t = k / 6; u = 1 - t
            self.c.append(tuple(u * u * p[i] + 2 * u * t * a[i] + t * t * b[i] for i in (0, 1)))
    def _closePath(self):
        if len(self.c) > 2: self.contours.append(self.c)
        self.c = []
    _endPath = _closePath


def text(f, s, track=0):
    glyphs = f.getGlyphSet(); cmap = f.getBestCmap(); x = 0; parts = []
    for ch in s:
        g = glyphs[cmap[ord(ch)]]; pen = Flat(glyphs); g.draw(pen); shape = None
        for c in pen.contours:  # (even-odd: a contour inside another is a hole)
            p = Polygon([(x + a, -b) for a, b in c]).buffer(0)
            shape = p if shape is None else shape.symmetric_difference(p)
        if shape is not None: parts.append(shape)
        x += g.width + track
    return unary_union(parts)


def fit(shape, width, cx, top):
    x0, y0, x1, y1 = shape.bounds; s = width / (x1 - x0)
    shape = affinity.scale(shape, s, s, origin=(x0, y0))
    x0, y0, x1, y1 = shape.bounds
    return affinity.translate(shape, cx - (x0 + x1) / 2, top - y0)


def polygons(shape):
    return [p for p in (shape.geoms if hasattr(shape, 'geoms') else [shape]) if isinstance(p, Polygon) and p.area > 0.5]


def path(shape, fill):
    out = []
    for p in polygons(shape):
        d = ' '.join('M' + ' L'.join('%.1f %.1f' % c for c in list(r.coords)[:-1]) + ' Z' for r in [p.exterior, *p.interiors])
        out.append('<path d="%s" fill="%s" fill-rule="evenodd"/>' % (d, fill))
    return out


def bands(shape, colours):
    """shape filled in horizontal bands, top to bottom (a gradient in steps)."""
    x0, y0, x1, y1 = shape.bounds; n = len(colours); out = []
    for i, c in enumerate(colours):
        a = y0 + (y1 - y0) * i / n - (1e4 if i == 0 else 0)
        b = y0 + (y1 - y0) * (i + 1) / n + (1e4 if i == n - 1 else 0)
        out += path(shape.intersection(Polygon([(x0 - 50, a), (x1 + 50, a), (x1 + 50, b), (x0 - 50, b)])), c)
    return out


def drop(shape, dx, dy):
    """The walls of shape pushed back by (dx, dy), each coloured by the way it faces (light from the top left), the
    farthest drawn first."""
    walls = []; length = math.hypot(dx, dy)
    for p in polygons(shape.buffer(0)):
        for ring in [p.exterior, *p.interiors]:
            cs = list(ring.coords)
            for a, b in zip(cs, cs[1:]):
                ex, ey = b[0] - a[0], b[1] - a[1]; l = math.hypot(ex, ey)
                if l < 0.01: continue
                nx, ny = ey / l, -ex / l
                if p.contains(Point((a[0] + b[0]) / 2 + nx * 0.5, (a[1] + b[1]) / 2 + ny * 0.5)): nx, ny = -nx, -ny
                if nx * dx + ny * dy <= 0: continue  # (faces away from the drop: behind the face)
                lit = (-nx * 0.6 - ny * 0.8 + 1) / 2
                colour = DROP[min(len(DROP) - 1, int((1 - lit) * len(DROP)))]
                key = ((a[0] + b[0]) * dx + (a[1] + b[1]) * dy) / 2 / length
                walls.append((key, [a, b, (b[0] + dx, b[1] + dy), (a[0] + dx, a[1] + dy)], colour))
    out = path(affinity.translate(shape, dx, dy), DROP[0])
    for _, q, c in sorted(walls, key=lambda w: w[0]):
        out.append('<polygon points="%s" fill="%s" stroke="%s" stroke-width="0.8"/>' % (' '.join('%.1f,%.1f' % t for t in q), c, c))
    return out


# III above COMP: III 430 wide; 40 clear under III's drop; COMP 480 wide; the whole a little low of the middle
iii = fit(text(font('Cinzel-wght.ttf', 900), 'III'), 430, 0, 0)
comp = fit(text(font('RubikMonoOne-Regular.ttf'), 'COMP', 60), 480, 0, iii.bounds[3] + 44 + 24 + 40)
height = comp.bounds[3]
iii, comp = (affinity.translate(s, 512, 490 - height / 2) for s in (iii, comp))

out = ['<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">',
       '<!-- Made by icon.py: edit that, not this. -->',
       '<rect width="1024" height="1024" rx="224" fill="#0d1016"/>']
for word, depth, rim, gold in ((iii, 44, 12, 7), (comp, 24, 7, 4)):
    outline = word.buffer(rim, join_style=1)
    out += drop(outline, depth * 0.5, depth)
    out += path(outline, GOLD_DARK)
    out += path(word.buffer(gold, join_style=1), GOLD)
    out += bands(word, FIRE)
out.append('</svg>')

with open(os.path.join(HERE, 'icon.svg'), 'w') as f:
    f.write('\n'.join(out) + '\n')
