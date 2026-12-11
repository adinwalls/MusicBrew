#!/usr/bin/env python3
"""Draws MusicBrew's icon and logo: a coffee bean whose crease is a sound wave.

The app icon is the copper bean with an amber wave on the dark Copper Kettle green. The orange bean (Studio White's
colour) is the mark for light backgrounds and the web. Sizes of 32 px and below get a bolder, simpler wave so it
still shows. The name is lowercase "musicbrew" in Red Hat Display Bold, turned into outlines so no font is needed.
Drawn here from shapes, so it is ours.

Needs: pip install cairosvg fonttools shapely

    python3 make_icon.py ../..        (the repository's top folder)

Writes packaging/icons (the app icon as SVG and PNG at 16 to 512 px) and docs/brand (the mark and the logos).
"""
import math, os, sys
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
import cairosvg


def crease(small):
    N=80; pts=[]
    for i in range(N+1):
        t=i/N; y=-84+168*t
        if small: x=10*math.sin(2*math.pi*t)+20*math.sin(math.pi*t)**1.4*math.sin(7*math.pi*t)
        else: x=10*math.sin(2*math.pi*t)+15*math.sin(math.pi*t)**1.4*math.sin(13*math.pi*t)
        pts.append(f"{x:.1f} {y:.1f}")
    return "M"+" L".join(pts)
def bean(small, fill, crease_col, uid, cut=False):
    sw=14 if small else 8
    if cut:
        from shapely.geometry import Point, LineString
        from shapely import affinity
        e=affinity.scale(Point(0,0).buffer(1,resolution=64),78,100)
        pts=[tuple(map(float,p.split())) for p in crease(small)[1:].split(" L")]
        c=LineString(pts).buffer(sw/2,cap_style=1,join_style=1,resolution=16)
        g=affinity.translate(affinity.rotate(e.difference(c),32,origin=(0,0)),128,128)
        polys=getattr(g,"geoms",[g]); d=""
        for p in polys:
            for ring in [p.exterior,*p.interiors]:
                xy=list(ring.coords); d+="M"+" L".join(f"{x:.1f} {y:.1f}" for x,y in xy)+"Z"
        return f'<path fill="{fill}" fill-rule="evenodd" d="{d}"/>'
    return (f'<g transform="translate(128 130) rotate(32)"><ellipse rx="78" ry="100" fill="{fill}"/>'
            f'<path d="{crease(small)}" fill="none" stroke="{crease_col}" stroke-width="{sw}" stroke-linejoin="round" stroke-linecap="round"/></g>')
COP='<linearGradient id="bc" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#EC9656"/><stop offset="1" stop-color="#B4561F"/></linearGradient>'
ORA='<linearGradient id="bo" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FF7A3D"/><stop offset="1" stop-color="#E2481A"/></linearGradient>'
def icon_copper(small=False):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>'
     '<linearGradient id="tg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1D312A"/><stop offset="1" stop-color="#101B17"/></linearGradient>'+COP+'</defs>'
     '<rect x="8" y="8" width="240" height="240" rx="56" fill="url(#tg)" stroke="#3B5A49" stroke-width="4"/>'
     + bean(small,"url(#bc)","#FFB22E","c")+'</svg>')
def icon_orange(small=False):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>'
     '<linearGradient id="tl" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FBF8F2"/><stop offset="1" stop-color="#EDE7DC"/></linearGradient>'+ORA+'</defs>'
     '<rect x="8" y="8" width="240" height="240" rx="56" fill="url(#tl)" stroke="#D9D1C2" stroke-width="4"/>'
     + bean(small,"url(#bo)","#FBF8F2","o")+'</svg>')
def mark_orange(small=False, vb="0 0 256 256"):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}"><defs>{ORA}</defs>'+bean(small,"url(#bo)",None,"m",cut=True)+'</svg>'


def wordmark(font_path):
    global f, gs, cmap, upm
    f = TTFont(font_path); gs = f.getGlyphSet(); cmap = f.getBestCmap(); upm = f['head'].unitsPerEm


def word(text, x0, base, size, track=-0.01):
    s=size/upm; x=x0; paths=[]
    for ch in text:
        g=cmap[ord(ch)]; pen=SVGPathPen(gs); gs[g].draw(pen)
        d=pen.getCommands()
        if d: paths.append(f'<path transform="translate({x:.2f} {base:.2f}) scale({s:.5f} {-s:.5f})" d="{d}"/>')
        x+=gs[g].width*s+track*size
    return paths, x
def lockup(icon_svg_inner, defs, c1, c2, name):
    size=120; base=200; gap=36; icon=180
    m,x1=word("music", icon+gap, base, size)
    b,x2=word("brew", x1, base, size)
    W=int(x2+8); H=260
    svg=(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}"><defs>{defs}</defs>'
         f'<g transform="translate(0 40) scale({icon/256})">{icon_svg_inner}</g>'
         f'<g fill="{c1}">{"".join(m)}</g><g fill="{c2}">{"".join(b)}</g></svg>')
    return svg


def inner(svg):
    a = svg.index('</defs>') + 7
    return svg[a:svg.rindex('</svg>')], svg[svg.index('<defs>') + 6:svg.index('</defs>')]


def png(svg, path, size):
    cairosvg.svg2png(bytestring=svg.encode(), write_to=path, output_width=size, output_height=size)


if __name__ == '__main__':
    root = sys.argv[1]
    icons, brand = os.path.join(root, 'packaging', 'icons'), os.path.join(root, 'docs', 'brand')
    os.makedirs(brand, exist_ok=True)
    wordmark(os.path.join(root, 'resources', 'fonts', 'RedHatDisplay-Bold.ttf'))
    open(os.path.join(icons, 'musicbrew.svg'), 'w').write(icon_copper())
    for size in (16, 24, 32, 48, 64, 128, 256, 512):
        png(icon_copper(size <= 32), os.path.join(icons, f'musicbrew-{size}.png'), size)
    open(os.path.join(brand, 'musicbrew-mark.svg'), 'w').write(mark_orange())
    open(os.path.join(brand, 'musicbrew-mark-small.svg'), 'w').write(mark_orange(True))
    png(mark_orange(), os.path.join(brand, 'musicbrew-mark-512.png'), 512)
    png(mark_orange(True), os.path.join(brand, 'musicbrew-mark-32.png'), 32)
    for name, (art, c1, c2) in {'musicbrew-logo-on-dark': (icon_copper(), '#F3E6C8', '#FFB22E'),
                                'musicbrew-logo-on-light': (mark_orange(), '#1E1A16', '#E2481A')}.items():
        i, d = inner(art)
        svg = lockup(i, d, c1, c2, name)
        open(os.path.join(brand, name + '.svg'), 'w').write(svg)
        cairosvg.svg2png(bytestring=svg.encode(), write_to=os.path.join(brand, name + '.png'), output_width=1200)
