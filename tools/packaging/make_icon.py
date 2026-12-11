#!/usr/bin/env python3
"""Draws MusicBrew's icon and logo: a cup of coffee seen from above that is also a knob.

The handle is the knob's pointer and the amber arc is the level, turned up past halfway. The app icon sits on the
dark Copper Kettle green with a brass rim, like the knobs in the app. The mark, for light backgrounds and the web,
drops the tile and uses Studio White's orange for the level. Sizes of 32 px and below get a thicker arc and drop the
fine detail so it still shows. The name is lowercase "musicbrew" in Red Hat Display Bold, turned into outlines so
no font is needed. Drawn here from shapes, so it is ours.

Needs: pip install cairosvg fonttools

    python3 make_icon.py ../..        (the repository's top folder)

Writes packaging/icons (the app icon as SVG and PNG at 16 to 512 px) and docs/brand (the mark and the logos).
"""
import math, os, sys
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
import cairosvg


def arc(cx, cy, r, a0, a1):
    p = lambda a: (cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
    x0, y0 = p(a0); x1, y1 = p(a1); large = 1 if (a1 - a0) % 360 > 180 else 0
    return f"M{x0:.1f} {y0:.1f}A{r} {r} 0 {large} 1 {x1:.1f} {y1:.1f}"


DEFS = ('<linearGradient id="cr" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#F6D58E"/>'
        '<stop offset="1" stop-color="#B8862E"/></linearGradient>'
        '<radialGradient id="cc" cx=".42" cy=".38" r=".7"><stop offset="0" stop-color="#6B3517"/>'
        '<stop offset="1" stop-color="#2E1408"/></radialGradient>')
TILE = ('<radialGradient id="ct" cx=".5" cy=".35" r=".75"><stop offset="0" stop-color="#1E352D"/>'
        '<stop offset="1" stop-color="#0C1512"/></radialGradient>')


def cup(small, track, level, hole):
    """The cup knob on a 256 box: track arc, level arc, handle (pointer), brass rim, coffee."""
    sw, r = (22, 92) if small else (13, 96)
    hw, hh = (58, 40) if small else (50, 32)
    out = [f'<path d="{arc(128, 128, r, 135, 405)}" fill="none" stroke="{track}" stroke-width="{sw}" stroke-linecap="round"/>',
           f'<path d="{arc(128, 128, r, 135, 315)}" fill="none" stroke="{level}" stroke-width="{sw}" stroke-linecap="round"/>',
           f'<g transform="rotate(-45 128 128)"><rect x="168" y="{128 - hh / 2}" width="{hw}" height="{hh}" rx="{hh / 2}" fill="url(#cr)"/>'
           + (f'<rect x="{168 + hh * .56:.0f}" y="{128 - hh * .22:.0f}" width="{hw - hh * .9:.0f}" height="{hh * .44:.0f}" rx="{hh * .22:.0f}" fill="{hole}"/>' if not small else '')
           + '</g>',
           f'<circle cx="128" cy="128" r="{66 if small else 62}" fill="url(#cr)"/>',
           f'<circle cx="128" cy="128" r="{52 if small else 50}" fill="url(#cc)"/>']
    if not small:
        out.append('<path d="M98 116a32 32 0 0 1 40-20" fill="none" stroke="#D9A066" stroke-width="6" stroke-linecap="round" opacity=".8"/>'
                   '<circle cx="128" cy="128" r="50" fill="none" stroke="#8A4C24" stroke-width="4"/>')
    return "".join(out)


def icon(small=False):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>' + TILE + DEFS + '</defs>'
            '<rect x="8" y="8" width="240" height="240" rx="56" fill="url(#ct)" stroke="#3B5A49" stroke-width="4"/>'
            + cup(small, "#2E443B", "#FFB22E", "#16251F") + '</svg>')


def mark(small=False):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>' + DEFS + '</defs>'
            + cup(small, "#E6DFD2", "#FF6A2B", "#FBF8F2") + '</svg>')


def wordmark(font_path):
    global gs, cmap, upm
    f = TTFont(font_path); gs = f.getGlyphSet(); cmap = f.getBestCmap(); upm = f['head'].unitsPerEm


def word(text, x0, base, size, track=-0.01):
    s = size / upm; x = x0; paths = []
    for ch in text:
        g = cmap[ord(ch)]; pen = SVGPathPen(gs); gs[g].draw(pen)
        d = pen.getCommands()
        if d: paths.append(f'<path transform="translate({x:.2f} {base:.2f}) scale({s:.5f} {-s:.5f})" d="{d}"/>')
        x += gs[g].width * s + track * size
    return paths, x


def lockup(art, c1, c2):
    size, base, gap, side = 120, 200, 36, 180
    inner = art[art.index('</defs>') + 7:art.rindex('</svg>')]
    defs = art[art.index('<defs>') + 6:art.index('</defs>')]
    m, x1 = word("music", side + gap, base, size)
    b, x2 = word("brew", x1, base, size)
    W, H = int(x2 + 8), 260
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}"><defs>{defs}</defs>'
            f'<g transform="translate(0 40) scale({side / 256})">{inner}</g>'
            f'<g fill="{c1}">{"".join(m)}</g><g fill="{c2}">{"".join(b)}</g></svg>')


def png(svg, path, size):
    cairosvg.svg2png(bytestring=svg.encode(), write_to=path, output_width=size, output_height=size)


if __name__ == '__main__':
    root = sys.argv[1]
    icons, brand = os.path.join(root, 'packaging', 'icons'), os.path.join(root, 'docs', 'brand')
    os.makedirs(brand, exist_ok=True)
    wordmark(os.path.join(root, 'resources', 'fonts', 'RedHatDisplay-Bold.ttf'))
    open(os.path.join(icons, 'musicbrew.svg'), 'w').write(icon())
    for size in (16, 24, 32, 48, 64, 128, 256, 512):
        png(icon(size <= 32), os.path.join(icons, f'musicbrew-{size}.png'), size)
    open(os.path.join(brand, 'musicbrew-mark.svg'), 'w').write(mark())
    open(os.path.join(brand, 'musicbrew-mark-small.svg'), 'w').write(mark(True))
    png(mark(), os.path.join(brand, 'musicbrew-mark-512.png'), 512)
    png(mark(True), os.path.join(brand, 'musicbrew-mark-32.png'), 32)
    for name, (art, c1, c2) in {'musicbrew-logo-on-dark': (icon(), '#F3E6C8', '#FFB22E'),
                                'musicbrew-logo-on-light': (mark(), '#1E1A16', '#E2481A')}.items():
        svg = lockup(art, c1, c2)
        open(os.path.join(brand, name + '.svg'), 'w').write(svg)
        cairosvg.svg2png(bytestring=svg.encode(), write_to=os.path.join(brand, name + '.png'), output_width=1200)
