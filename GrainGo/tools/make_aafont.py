#!/usr/bin/env python3
"""Genera un font AAFont (4 bit di opacità per pixel) da un file TTF per GrainGo.

uso: make_aafont.py font.ttf nome altezza_maiuscole [peso] > nome.h
  altezza_maiuscole: altezza in pixel della lettera H sullo schermo,
                     oppure "px10" per indicare direttamente il corpo in pixel
  peso: per i font variabili (asse 'wght'), es. 400, 500, 700
"""
import sys
from PIL import ImageFont

FIRST, LAST = 0x20, 0x7E


def load(path, size, weight):
    # layout BASIC: avanzamenti e glifi con lo stesso hinting di FreeType (spaziatura regolare)
    f = ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)
    if weight is not None:
        try:
            axes = f.get_variation_axes()
            vals = []
            for a in axes:
                name = a.get('name', b'')
                name = name.decode() if isinstance(name, bytes) else str(name)
                if name.lower().startswith('weight') or a.get('tag') == b'wght':
                    vals.append(weight)
                elif name.lower().startswith('optical'):
                    vals.append(max(a['minimum'], min(a['maximum'], size)))
                else:
                    vals.append(a.get('default', a['minimum']))
            f.set_variation_by_axes(vals)
        except Exception:
            pass
    return f


def cap_height(f):
    x0, y0, x1, y1 = f.getbbox('H', anchor='ls')
    return -y0


def pick_size(path, cap, weight):
    best = None
    for s in range(5, 90):
        f = load(path, s, weight)
        d = abs(cap_height(f) - cap)
        if best is None or d < best[0]:
            best = (d, s)
    return best[1]


def build(path, name, cap, weight):
    if isinstance(cap, str) and cap.startswith('px'):
        size = int(cap[2:])
        cap = cap_height(load(path, size, weight))
    else:
        size = pick_size(path, int(cap), weight)
    f = load(path, size, weight)
    ascent, descent = f.getmetrics()
    bits = bytearray()
    glyphs = []
    for code in range(FIRST, LAST + 1):
        ch = chr(code)
        adv = int(round(f.getlength(ch) * 16))  # 1/16 di pixel
        if ch == ' ':  # ai corpi piccoli l'hinting stringe troppo lo spazio tra le parole
            adv = max(adv, int(round(size * 0.30 * 16)))
        mask, (ox, oy) = f.getmask2(ch, mode='L', anchor='ls')
        w, h = mask.size
        off = len(bits)
        if w and h:
            data = bytes(mask)
            for y in range(h):
                row = data[y * w:(y + 1) * w]
                for x in range(0, w, 2):
                    a = (row[x] + 8) // 17
                    b = (row[x + 1] + 8) // 17 if x + 1 < w else 0
                    bits.append((a << 4) | b)
        else:
            w = h = 0
        glyphs.append((off, w, h, adv, ox, oy))
    out = []
    out.append(f'// {name}: generato da {path.split("/")[-1]} (corpo {size}px, maiuscole {cap}px'
               + (f', peso {weight}' if weight else '') + ') — licenza SIL OFL')
    out.append('#pragma once')
    out.append('#include "../../aafont.h"')
    out.append(f'static const uint8_t {name}_bits[] = {{')
    for i in range(0, len(bits), 24):
        out.append('  ' + ','.join(f'0x{v:02X}' for v in bits[i:i + 24]) + ',')
    out.append('};')
    out.append(f'static const AAGlyph {name}_glyphs[] = {{')
    for (off, w, h, adv, ox, oy), code in zip(glyphs, range(FIRST, LAST + 1)):
        c = chr(code).replace('\\', 'backslash')
        out.append(f'  {{{off},{w},{h},{adv},{ox},{oy}}}, // {c}')
    out.append('};')
    out.append(f'static const AAFont {name} = {{{name}_bits, {name}_glyphs, 0x{FIRST:02X}, 0x{LAST:02X}, '
               f'{ascent + descent}, {ascent}}};')
    return '\n'.join(out) + '\n', size, len(bits)


if __name__ == '__main__':
    path, name, cap = sys.argv[1], sys.argv[2], sys.argv[3]
    weight = int(sys.argv[4]) if len(sys.argv) > 4 else None
    text, size, n = build(path, name, cap, weight)
    sys.stdout.write(text)
    sys.stderr.write(f'{name}: corpo {size}px, {n} byte\n')
