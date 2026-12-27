"""Gambar logo Rimakata: SVG, ikon aplikasi 144 px (yang 180 terpotong di layar utama Disc), dan logo dengan nama."""
import math, sys
from PIL import Image, ImageDraw, ImageFont
GROUND, INK, PINK, CREAM = "#3B0D22", "#FFE9EE", "#FF86A5", "#FFDDB0"
TICKS, PLAYED = 60, 38
ROWS = [(60, 50, PINK), (90, 66, CREAM), (120, 42, PINK)]  # y, awal baris, warna titik (rima A-B-A)
BAR_END, DOT_X, DOT_R, BAR_H = 103, 126, 9.5, 14

def shapes():
    yield "circle", (90, 90, 90), GROUND
    for i in range(TICKS):
        a = i / TICKS * 2 * math.pi
        s, c = math.sin(a), -math.cos(a)
        yield "line", (90 + s * 75, 90 + c * 75, 90 + s * 82, 90 + c * 82), PINK if i <= PLAYED else "#6E3A4D"
    for y, x, dot in ROWS:
        yield "bar", (x, y - BAR_H / 2, BAR_END, y + BAR_H / 2), INK
        yield "circle", (DOT_X, y, DOT_R), dot

def svg():
    o = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 180 180" role="img" aria-label="Rimakata">']
    for kind, g, col in shapes():
        if kind == "circle": o.append(f'<circle cx="{g[0]}" cy="{g[1]}" r="{g[2]}" fill="{col}"/>')
        elif kind == "line": o.append('<path d="M%.2f %.2fL%.2f %.2f" stroke="%s" stroke-width="3" stroke-linecap="round"/>' % (*g, col))
        else: o.append(f'<rect x="{g[0]}" y="{g[1]}" width="{g[2]-g[0]}" height="{g[3]-g[1]}" rx="{BAR_H/2}" fill="{col}"/>')
    return "\n".join(o) + "\n</svg>\n"

def png(size):
    k = size * 4 / 180
    im = Image.new("RGBA", (size * 4, size * 4), (59, 13, 34, 0)); d = ImageDraw.Draw(im)
    def dot(x, y, r, c): d.ellipse([(x - r) * k, (y - r) * k, (x + r) * k - 1, (y + r) * k - 1], fill=c)
    for kind, g, col in shapes():
        if kind == "circle": dot(*g, col)
        elif kind == "line":
            d.line([v * k for v in g], fill=col, width=round(3 * k)); dot(g[0], g[1], 1.5, col); dot(g[2], g[3], 1.5, col)
        else: d.rounded_rectangle([v * k for v in g], BAR_H / 2 * k, fill=col)
    return im.resize((size, size), Image.LANCZOS)

out = sys.argv[1]
open(f"{out}/logo.svg", "w", encoding="utf-8").write(svg())
png(144).save(f"{out}/icon.png", optimize=True)
for name, ink in (("logo-terang", "#3B0D22"), ("logo-gelap", "#FFE9EE")):
    f = ImageFont.truetype(f"{out}/fonts/rhd-black.ttf", 210)
    im = Image.new("RGBA", (1400, 400), (0, 0, 0, 0)); im.alpha_composite(png(340), (30, 30))
    ImageDraw.Draw(im).text((420, 200), "Rimakata", font=f, fill=ink, anchor="lm")
    im.crop((0, 0, im.getbbox()[2] + 30, 400)).save(f"{out}/{name}.png", optimize=True)
