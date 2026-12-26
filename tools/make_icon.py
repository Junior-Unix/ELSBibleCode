#!/usr/bin/env python3
"""Icone do app: Tabuas da Lei em azul-safira (sem dependencias).
Gera assets/AppIcon-1024.png, tamanhos menores e assets/AppIcon.icns."""
import math, struct, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
S = 1024
# duas tabuas: (x0, x1, topo do arco, base)
TABLETS = [(150, 492, 120, 904), (532, 874, 120, 904)]

def tablet_sdf(x, y, t):
    x0, x1, top, base = t
    cx, r = (x0 + x1) / 2, (x1 - x0) / 2
    cy = top + r
    if y < cy:
        return math.hypot(x - cx, y - cy) - r
    # retangulo com cantos inferiores arredondados
    dx = max(x0 - x, x - x1)
    dy = max(cy - y, y - base)
    if dx <= 0 and dy <= 0:
        return max(dx, dy)
    return math.hypot(max(dx, 0), max(dy, 0)) if (dx > 0 and dy > 0) else max(dx, dy)

def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))

def render():
    px = bytearray(S * S * 4)
    top_c, mid_c, bot_c = (43, 108, 230), (18, 63, 184), (7, 28, 104)  # safira
    edge_c, gold, pale = (147, 197, 255), (245, 197, 66), (235, 243, 255)
    for y in range(S):
        for x in range(S):
            d = min(tablet_sdf(x + .5, y + .5, t) for t in TABLETS)
            alpha = max(0.0, min(1.0, 0.5 - d))
            if alpha <= 0:
                continue
            t = y / S
            color = lerp(top_c, mid_c, t * 2) if t < .5 else lerp(mid_c, bot_c, (t - .5) * 2)
            # brilho diagonal de safira
            shine = max(0.0, 1 - abs((x + y) / S - .75) * 2.2) * .18
            color = tuple(min(255, round(c + 255 * shine)) for c in color)
            if d > -14:  # borda clara
                color = lerp(edge_c, color, max(0.0, (-d) / 14))
            elif d > -30:  # filete dourado interno
                color = gold
            # cinco linhas (mandamentos) em cada tabua
            for (x0, x1, top, base) in TABLETS:
                for row in range(5):
                    ly = 400 + row * 92
                    width = (x1 - x0 - 120) * (1.0, .82, .94, .74, .88)[row]
                    lx0 = (x0 + x1 - width) / 2
                    if lx0 <= x <= lx0 + width and ly <= y <= ly + 26:
                        # extremidades arredondadas da linha
                        ex = min(x - lx0, lx0 + width - x)
                        if ex > 4 or abs(y - (ly + 13)) < 9:
                            color = pale if row % 2 == 0 else gold
            i = (y * S + x) * 4
            px[i:i+4] = bytes((*color, round(255 * alpha)))
    return px

def write_png(path, size, px, src=S):
    # reduz por media de caixa a partir do render 1024
    step = src // size
    raw = bytearray()
    for y in range(size):
        raw.append(0)
        for x in range(size):
            acc = [0, 0, 0, 0]
            for dy in range(step):
                base = ((y * step + dy) * src + x * step) * 4
                for dx in range(step):
                    i = base + dx * 4
                    for c in range(4):
                        acc[c] += px[i + c]
            n = step * step
            raw += bytes(v // n for v in acc)
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    png = (b'\x89PNG\r\n\x1a\n'
           + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
           + chunk(b'IDAT', zlib.compress(bytes(raw), 9))
           + chunk(b'IEND', b''))
    Path(path).write_bytes(png)
    return png

def main():
    px = render()
    sizes = {1024: 'ic10', 512: 'ic09', 256: 'ic08', 128: 'ic07', 64: 'ic12', 32: 'ic11'}
    entries = []
    for size, kind in sizes.items():
        png = write_png(ROOT / 'assets' / ('AppIcon-%d.png' % size), size, px)
        entries.append((kind, png))
        print(size, len(png))
    total = 8 + sum(8 + len(png) for _, png in entries)
    icns = bytearray(b'icns' + struct.pack('>I', total))
    for kind, png in entries:
        icns += kind.encode() + struct.pack('>I', 8 + len(png)) + png
    (ROOT / 'assets' / 'AppIcon.icns').write_bytes(bytes(icns))
    print('AppIcon.icns', len(icns))

if __name__ == '__main__':
    main()
