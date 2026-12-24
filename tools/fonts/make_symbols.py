#!/usr/bin/env python3
"""Draws resources/fonts/MusicBrewSymbols.ttf: the few signs the interface uses that Red Hat Display and Share Tech Mono do not have.
Desktops find them in other fonts; Android shows a solid block instead. Every shape is drawn here, from nothing.  Needs fonttools."""
import math, os
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

def area(p): return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))
def ring(p, hole=False):      # TrueType: outlines run clockwise, holes the other way
    return p if (area(p) < 0) != hole else p[::-1]
def bar(x0, y0, x1, y1, w):
    d = math.hypot(x1 - x0, y1 - y0); nx, ny = -(y1 - y0) / d * w / 2, (x1 - x0) / d * w / 2
    return [(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)]
def circle(cx, cy, r, rx=None, tilt=0.0):
    rx = rx or r; out = []
    for i in range(32):
        a = math.tau * i / 32; x, y = rx * math.cos(a), r * math.sin(a)
        out.append((cx + x * math.cos(tilt) - y * math.sin(tilt), cy + x * math.sin(tilt) + y * math.cos(tilt)))
    return out
G = {      # code: (width, outlines, holes)
    0x25C4: (760, [[(700, 690), (700, 10), (60, 350)]], []),
    0x25BA: (760, [[(60, 690), (700, 350), (60, 10)]], []),
    0x25B4: (660, [[(50, 130), (330, 570), (610, 130)]], []),
    0x25BE: (660, [[(50, 560), (610, 560), (330, 120)]], []),
    0x25B8: (560, [[(70, 620), (510, 340), (70, 60)]], []),
    0x2715: (640, [bar(90, 110, 550, 570, 84), bar(90, 570, 550, 110, 84)], []),
    0x270E: (740, [bar(240, 190, 570, 520, 150), [(90, 40), (150, 206), (256, 100)], bar(600, 550, 650, 600, 150)], []),
    0x21B3: (700, [bar(130, 640, 130, 220, 72), bar(94, 220, 480, 220, 72), [(450, 370), (650, 220), (450, 70)]], []),
    0x1F4C1: (860, [[(70, 90), (70, 620), (350, 620), (420, 540), (790, 540), (790, 90)]], [[(136, 156), (136, 420), (724, 420), (724, 156)]]),
    0x266F: (520, [bar(180, 0, 180, 680, 50), bar(340, 40, 340, 720, 50), bar(70, 190, 450, 270, 84), bar(70, 430, 450, 510, 84)], []),
    0x266D: (460, [bar(110, 40, 110, 760, 54), circle(225, 190, 150, 120, -0.5)], [circle(222, 192, 100, 62, -0.5)]),
}
def draw(outer, holes):
    pen = TTGlyphPen(None)
    for p in [ring(o) for o in outer] + [ring(h, True) for h in holes]:
        pen.moveTo((round(p[0][0]), round(p[0][1])))
        for q in p[1:]: pen.lineTo((round(q[0]), round(q[1])))
        pen.closePath()
    return pen.glyph()
names = ['.notdef'] + ['u%04X' % c for c in G]
glyphs = {'.notdef': draw([[(60, 0), (60, 700), (440, 700), (440, 0)]], [[(110, 50), (110, 650), (390, 650), (390, 50)]])}
glyphs.update({'u%04X' % c: draw(o, h) for c, (w, o, h) in G.items()})
fb = FontBuilder(1000, isTTF=True)
fb.setupGlyphOrder(names); fb.setupCharacterMap({c: 'u%04X' % c for c in G}); fb.setupGlyf(glyphs)
fb.setupHorizontalMetrics({'.notdef': (500, 60), **{'u%04X' % c: (w, glyphs['u%04X' % c].xMin) for c, (w, _, _) in G.items()}})
fb.setupHorizontalHeader(ascent=800, descent=-200)
fb.setupNameTable({'familyName': 'MusicBrew Symbols', 'styleName': 'Regular'}); fb.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200); fb.setupPost()
fb.font['head'].created = fb.font['head'].modified = 0; fb.font.recalcTimestamp = False
fb.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'resources', 'fonts', 'MusicBrewSymbols.ttf'))
