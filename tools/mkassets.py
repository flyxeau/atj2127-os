#!/usr/bin/env python3
"""Generate payload/gen/assets.h: anti-aliased 4bpp fonts (Inter, OFL) and 4bpp icons.

Glyphs are cropped to their ink box and stored as packed 4-bit alpha (high nibble first).
Charset: ASCII 32..126 + a few French accented letters (by Unicode code point).
"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
FONT = os.path.join(ROOT, "assets", "Inter.ttf")
OUT = os.path.join(ROOT, "payload", "gen", "assets.h")

EXTRA = "éèêëàâçôùûîïÉÈÀ°·…×‹›←→↑↓"
CHARS = [chr(c) for c in range(32, 127)] + list(EXTRA)


def load(size, weight):
    f = ImageFont.truetype(FONT, size)
    f.set_variation_by_axes([min(max(size, 14), 32), weight])
    return f


def pack4(alpha_rows):
    out = bytearray()
    flat = [v for row in alpha_rows for v in row]
    if len(flat) % 2:
        flat.append(0)
    for i in range(0, len(flat), 2):
        out.append((flat[i] << 4) | flat[i + 1])
    return out


def q4(v):
    return min(15, (v * 15 + 127) // 255)


def gen_font(name, size, weight, chars=None):
    chars = chars or CHARS
    f = load(size, weight)
    ascent, descent = f.getmetrics()
    data = bytearray()
    glyphs = []
    for ch in chars:
        adv = round(f.getlength(ch))
        W, H = adv + size * 2, ascent + descent + 4
        im = Image.new("L", (W, H), 0)
        ImageDraw.Draw(im).text((size, ascent + 2), ch, font=f, fill=255, anchor="ls")
        bbox = im.getbbox()
        if bbox is None:
            glyphs.append((ord(ch), 0, 0, 0, 0, adv, len(data)))
            continue
        x0, y0, x1, y1 = bbox
        g = im.crop(bbox)
        rows = [[q4(g.getpixel((x, y))) for x in range(g.width)] for y in range(g.height)]
        off = len(data)
        data += pack4(rows)
        # xoff relative to pen, yoff relative to baseline (negative = above)
        glyphs.append((ord(ch), g.width, g.height, x0 - size, y0 - (ascent + 2), adv, off))
    lines = [f"/* {name}: Inter {size}px weight {weight} */",
             f"static const uint8_t {name}_data[{len(data)}] = {{"]
    for i in range(0, len(data), 24):
        lines.append("  " + ",".join(f"0x{b:02x}" for b in data[i:i + 24]) + ",")
    lines.append("};")
    lines.append(f"static const glyph_t {name}_glyphs[{len(glyphs)}] = {{")
    for cp, w, h, xo, yo, adv, off in glyphs:
        lines.append(f"  {{{cp},{w},{h},{xo},{yo},{adv},{off}}},")
    lines.append("};")
    lines.append(f"static const font_t {name} = {{ {name}_glyphs, {name}_data, {len(glyphs)}, {ascent}, {descent} }};")
    return "\n".join(lines), len(data)


# ---------------- icons (drawn at 4x, downsampled) ----------------
S = 4


def icon_canvas(n):
    return Image.new("L", (n * S, n * S), 0)


def finish(im, n):
    return im.resize((n, n), Image.LANCZOS)


def ic_palette(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    d.ellipse([N*0.06, N*0.06, N*0.94, N*0.94], fill=255)
    for cx, cy in ((0.32, 0.36), (0.55, 0.26), (0.72, 0.45)):
        r = N * 0.09
        d.ellipse([N*cx-r, N*cy-r, N*cx+r, N*cy+r], fill=0)
    d.ellipse([N*0.42, N*0.58, N*0.70, N*0.86], fill=0)
    return finish(im, n)


def ic_keys(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    d.rounded_rectangle([N*0.04, N*0.20, N*0.96, N*0.80], radius=N*0.28, fill=255)
    w = N * 0.07
    d.rectangle([N*0.20, N*0.50-w, N*0.42, N*0.50+w], fill=0)
    d.rectangle([N*0.31-w, N*0.39, N*0.31+w, N*0.61], fill=0)
    for cx, cy in ((0.66, 0.44), (0.78, 0.58)):
        r = N * 0.075
        d.ellipse([N*cx-r, N*cy-r, N*cx+r, N*cy+r], fill=0)
    return finish(im, n)


def ic_info(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    d.ellipse([N*0.06, N*0.06, N*0.94, N*0.94], fill=255)
    r = N * 0.075
    d.ellipse([N*0.5-r, N*0.27-r, N*0.5+r, N*0.27+r], fill=0)
    d.rounded_rectangle([N*0.43, N*0.42, N*0.57, N*0.76], radius=N*0.05, fill=0)
    return finish(im, n)


def ic_power(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    lw = int(N * 0.12)
    d.arc([N*0.12, N*0.14, N*0.88, N*0.90], start=-50, end=230, fill=255, width=lw)
    d.rounded_rectangle([N*0.5-lw/2, N*0.04, N*0.5+lw/2, N*0.50], radius=lw/2, fill=255)
    return finish(im, n)


def ic_note(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    d.ellipse([N*0.08, N*0.62, N*0.40, N*0.90], fill=255)
    d.ellipse([N*0.56, N*0.52, N*0.88, N*0.80], fill=255)
    d.rectangle([N*0.31, N*0.16, N*0.40, N*0.76], fill=255)
    d.rectangle([N*0.79, N*0.08, N*0.88, N*0.66], fill=255)
    d.polygon([(N*0.31, N*0.16), (N*0.88, N*0.06), (N*0.88, N*0.22), (N*0.31, N*0.32)], fill=255)
    return finish(im, n)


def ic_chevron(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    lw = int(N * 0.16)
    d.line([(N*0.32, N*0.16), (N*0.68, N*0.5), (N*0.32, N*0.84)], fill=255, width=lw, joint="curve")
    return finish(im, n)




def ic_clock(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    lw = int(N * 0.1)
    d.ellipse([N*0.08, N*0.08, N*0.92, N*0.92], outline=255, width=lw)
    d.line([(N*0.5, N*0.5), (N*0.5, N*0.24)], fill=255, width=lw)
    d.line([(N*0.5, N*0.5), (N*0.68, N*0.62)], fill=255, width=lw)
    r = lw * 0.8; d.ellipse([N*0.5-r, N*0.5-r, N*0.5+r, N*0.5+r], fill=255)
    return finish(im, n)


def ic_timer(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    lw = int(N * 0.1)
    d.ellipse([N*0.12, N*0.18, N*0.88, N*0.94], outline=255, width=lw)
    d.rounded_rectangle([N*0.38, N*0.02, N*0.62, N*0.12], radius=N*0.04, fill=255)
    d.pieslice([N*0.24, N*0.30, N*0.76, N*0.82], start=-90, end=40, fill=255)
    return finish(im, n)


def ic_snake(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    lw = int(N * 0.17)
    pts = [(N*0.16, N*0.80), (N*0.62, N*0.80), (N*0.62, N*0.50), (N*0.30, N*0.50), (N*0.30, N*0.22), (N*0.80, N*0.22)]
    d.line(pts, fill=255, width=lw, joint="curve")
    for p in pts:
        r = lw / 2; d.ellipse([p[0]-r, p[1]-r, p[0]+r, p[1]+r], fill=255)
    r = N*0.11; d.ellipse([N*0.82-r, N*0.22-r, N*0.82+r, N*0.22+r], fill=255)
    r = N*0.035; d.ellipse([N*0.85-r, N*0.19-r, N*0.85+r, N*0.19+r], fill=0)
    return finish(im, n)


def ic_grid(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    for x, y, f in ((0.08, 0.08, 255), (0.54, 0.08, 150), (0.08, 0.54, 150), (0.54, 0.54, 255)):
        d.rounded_rectangle([N*x, N*y, N*(x+0.38), N*(y+0.38)], radius=N*0.09, fill=f)
    return finish(im, n)


def ic_bricks(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    for row, y in enumerate((0.10, 0.26)):
        off = 0.0 if row == 0 else 0.15
        for k in range(3):
            x = 0.04 + off + k * 0.31
            if x + 0.27 <= 1.0:
                d.rounded_rectangle([N*x, N*y, N*(x+0.27), N*(y+0.12)], radius=N*0.03, fill=255)
    r = N*0.08; d.ellipse([N*0.56-r, N*0.60-r, N*0.56+r, N*0.60+r], fill=255)
    d.rounded_rectangle([N*0.24, N*0.82, N*0.76, N*0.92], radius=N*0.05, fill=255)
    return finish(im, n)


def ic_bulb(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    d.ellipse([N*0.22, N*0.08, N*0.78, N*0.64], fill=255)
    d.polygon([(N*0.32, N*0.50), (N*0.68, N*0.50), (N*0.62, N*0.74), (N*0.38, N*0.74)], fill=255)
    d.rounded_rectangle([N*0.37, N*0.78, N*0.63, N*0.84], radius=N*0.03, fill=255)
    d.rounded_rectangle([N*0.40, N*0.88, N*0.60, N*0.94], radius=N*0.03, fill=255)
    return finish(im, n)


def ic_spark(n):
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    def star(cx, cy, R, r):
        d.polygon([(cx, cy-R), (cx+r, cy-r), (cx+R, cy), (cx+r, cy+r), (cx, cy+R), (cx-r, cy+r), (cx-R, cy), (cx-r, cy-r)], fill=255)
    star(N*0.42, N*0.56, N*0.40, N*0.09)
    star(N*0.78, N*0.22, N*0.18, N*0.045)
    return finish(im, n)


def ic_gear(n):
    import math
    im = icon_canvas(n); d = ImageDraw.Draw(im); N = n * S
    c = N / 2; pts = []
    for k in range(48):
        a = k * 2 * math.pi / 48
        tooth = (k % 6) in (0, 1, 2)
        R = N * (0.46 if tooth else 0.36)
        pts.append((c + R * math.cos(a + 0.13), c + R * math.sin(a + 0.13)))
    d.polygon(pts, fill=255)
    r = N * 0.15; d.ellipse([c-r, c-r, c+r, c+r], fill=0)
    return finish(im, n)


ICONS = [(f"ic_{k}", fn, 36) for k, fn in (
    ("note", ic_note), ("palette", ic_palette), ("keys", ic_keys), ("info", ic_info), ("power", ic_power),
    ("clock", ic_clock), ("timer", ic_timer), ("snake", ic_snake), ("grid", ic_grid), ("bricks", ic_bricks),
    ("bulb", ic_bulb), ("spark", ic_spark), ("gear", ic_gear))]


def gen_icon(name, fn, n):
    im = fn(n)
    rows = [[q4(im.getpixel((x, y))) for x in range(n)] for y in range(n)]
    data = pack4(rows)
    body = ",".join(f"0x{b:02x}" for b in data)
    return (f"static const uint8_t {name}_data[{len(data)}] = {{{body}}};\n"
            f"static const icon_t {name} = {{ {n}, {n}, {name}_data }};"), len(data)


def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    parts = ["/* generated by tools/mkassets.py - do not edit.",
             " * Font: Inter (c) The Inter Project Authors, SIL Open Font License 1.1 (assets/OFL.txt). */",
             "#pragma once", "#include <stdint.h>",
             "typedef struct { uint16_t cp; uint8_t w, h; int8_t xo, yo; uint8_t adv; uint16_t off; } glyph_t;",
             "typedef struct { const glyph_t *g; const uint8_t *data; uint16_t n; uint8_t ascent, descent; } font_t;",
             "typedef struct { uint8_t w, h; const uint8_t *data; } icon_t;", ""]
    total = 0
    for name, size, weight, ch in (("f_small", 9, 500, None), ("f_body", 11, 500, None), ("f_title", 14, 700, None),
                                   ("f_big", 22, 800, list("MonOS ")), ("f_huge", 34, 600, list("0123456789:.-"))):
        s, n = gen_font(name, size, weight, ch)
        parts.append(s); total += n
    for name, fn, n in ICONS:
        s, k = gen_icon(name, fn, n)
        parts.append(s); total += k
    open(OUT, "w").write("\n".join(parts) + "\n")
    print(f"{OUT}: {total} octets de donnees")


if __name__ == "__main__":
    main()
