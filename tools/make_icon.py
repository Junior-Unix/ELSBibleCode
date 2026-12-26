#!/usr/bin/env python3
"""Icone do app: oliveira 8-bit, somente gradiente azul (sem amarelo/branco).
Gera assets/AppIcon-1024.png, tamanhos menores, AppIcon.icns e AppIcon.svg."""
import hashlib, math, struct, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
S, GRID = 1024, 32
CELL = S // GRID

def hash01(x, y):
    return int(hashlib.md5(bytes((x, y))).hexdigest()[:4], 16) / 65535.0

def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))

def gradient(t):
    # somente gradiente azul-safira
    top, mid, bot = (86, 165, 255), (24, 84, 214), (7, 30, 112)
    return lerp(top, mid, t * 2) if t < .5 else lerp(mid, bot, (t - .5) * 2)

def cell_color(x, y):
    """Cor 8-bit da celula (x, y) da grade 32x32, ou None (transparente)."""
    t = y / (GRID - 1)
    base = gradient(t)
    # copa da oliveira: elipse com recortes pixelados
    dx, dy = (x - 15.5) / 11.5, (y - 10.5) / 8.5
    in_canopy = dx * dx + dy * dy < 1.0 and hash01(x, y) > 0.06
    # tronco e galhos
    trunk = (14 <= x <= 17 and 17 <= y <= 28) or (x == 15 and y == 29) or (x == 16 and y == 29)
    branch = (x, y) in {(13,17),(12,16),(11,15),(18,17),(19,16),(20,15),(14,16),(17,16)}
    # raizes e solo pixelado
    ground = y == 30 and 7 <= x <= 24 and hash01(x, 99) > 0.15
    ground = ground or (y == 29 and x in (10, 11, 20, 21))
    if in_canopy:
        # azeitonas: pontos azul-vivo dentro da copa
        if hash01(x * 3, y * 7) > 0.93:
            return lerp((120, 200, 255), (70, 150, 255), t)
        shade = hash01(x, y * 2)
        if shade < 0.33:
            return lerp(base, (140, 200, 255), 0.55)   # folhas claras (azul)
        if shade > 0.78:
            return lerp(base, (5, 24, 92), 0.55)       # folhas em sombra (azul)
        return base
    if trunk or branch:
        return lerp((20, 70, 180), (6, 26, 96), t)    # tronco azul-escuro
    if ground:
        return lerp((45, 110, 230), (12, 48, 150), t)
    return None

def render():
    px = bytearray(S * S * 4)
    for gy in range(GRID):
        for gx in range(GRID):
            color = cell_color(gx, gy)
            if color is None:
                continue
            for y in range(gy * CELL, (gy + 1) * CELL):
                base = (y * S + gx * CELL) * 4
                for x in range(CELL):
                    i = base + x * 4
                    px[i:i+4] = bytes((*color, 255))
    return px

def write_png(path, size, px, src=S):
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

def write_svg():
    rects = []
    for gy in range(GRID):
        gx = 0
        while gx < GRID:
            color = cell_color(gx, gy)
            if color is None:
                gx += 1; continue
            start = gx
            while gx < GRID and cell_color(gx, gy) == color:
                gx += 1
            rects.append('<rect x="%d" y="%d" width="%d" height="%d" fill="#%02x%02x%02x"/>'
                         % (start * CELL, gy * CELL, (gx - start) * CELL, CELL, *color))
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" shape-rendering="crispEdges">'
           + ''.join(rects) + '</svg>\n')
    (ROOT / 'assets' / 'AppIcon.svg').write_text(svg)

def main():
    px = render()
    sizes = {1024: 'ic10', 512: 'ic09', 256: 'ic08', 128: 'ic07', 64: 'ic12', 32: 'ic11'}
    entries = []
    for size, kind in sizes.items():
        png = write_png(ROOT / 'assets' / ('AppIcon-%d.png' % size), size, px)
        entries.append((kind, png)); print(size, len(png))
    total = 8 + sum(8 + len(png) for _, png in entries)
    icns = bytearray(b'icns' + struct.pack('>I', total))
    for kind, png in entries:
        icns += kind.encode() + struct.pack('>I', 8 + len(png)) + png
    (ROOT / 'assets' / 'AppIcon.icns').write_bytes(bytes(icns))
    write_svg()
    print('AppIcon.icns', len(icns))

if __name__ == '__main__':
    main()
