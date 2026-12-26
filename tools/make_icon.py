#!/usr/bin/env python3
"""Icone do app: oliveira 8-bit natural, copa verde-oliva e tronco marrom.
Gera assets/AppIcon-1024.png, tamanhos menores, AppIcon.icns e AppIcon.svg."""
import hashlib, math, struct, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
S, GRID = 1024, 48
CELL = S / GRID

def hash01(x, y):
    return int(hashlib.md5(bytes((x, y))).hexdigest()[:4], 16) / 65535.0

def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))

def gradient(t):
    # gradiente verde-oliva natural
    top, mid, bot = (154, 183, 120), (107, 142, 72), (62, 96, 48)
    return lerp(top, mid, t * 2) if t < .5 else lerp(mid, bot, (t - .5) * 2)


def _seg_dist(x, y, x1, y1, x2, y2):
    vx, vy = x2 - x1, y2 - y1
    t = max(0.0, min(1.0, ((x - x1) * vx + (y - y1) * vy) / (vx * vx + vy * vy)))
    return math.hypot(x - (x1 + t * vx), y - (y1 + t * vy))

def cell_color(x, y):
    """Oliveira como foto, 8-bit: copa larga, tronco grosso retorcido (gnarled).
    Verde-oliva e marrom naturais. Grade 48x48."""
    t = y / (GRID - 1)
    base = gradient(t)
    # copa larga e achatada, varios lobos irregulares (guarda-chuva de oliveira)
    lobes = [(11,14,10,7),(24,10,14,8),(37,14,10,7),(17,17,12,6),(31,17,12,6),(24,15,16,7)]
    in_canopy = any(((x-cx)/rx)**2 + ((y-cy)/ry)**2 < 1.0 for cx, cy, rx, ry in lobes)
    in_canopy = in_canopy and hash01(x, y) > 0.05
    # galhos grossos do tronco para a copa
    branches = [(24,24,10,16),(24,23,38,16),(24,22,17,13),(24,22,31,13),(23,25,14,19),(25,25,34,19)]
    in_branch = any(_seg_dist(x, y, *b) < 1.6 for b in branches)
    # tronco retorcido: centro serpenteia, largura varia com nos/bulbos
    trunk = False; knot = False; groove = False; highlight = False
    if 20 <= y <= 43:
        k = (y - 20) / 23.0
        center = 24 + 3.2 * math.sin(k * 4.4) - 1.5 * k
        half = 4.6 - 1.6 * k + 1.1 * math.exp(-((y - 34) / 3.5) ** 2) + 0.7 * math.exp(-((y - 26) / 2.5) ** 2)
        if abs(x - center) <= half:
            trunk = True
            # sulcos da casca seguindo a torcao + luz na borda
            groove = ((x - center + y * 0.45) % 3.2) < 1.0
            highlight = (x - center) < -half + 1.4
            knot = ((x - (center + 0.5)) / 1.6) ** 2 + ((y - 33) / 2.4) ** 2 < 1.0
    # raizes espalhadas e solo
    roots = any(_seg_dist(x, y, 23, 42, rx, 46) < 1.3 for rx in (12, 17, 24, 31, 36))
    ground = y in (45, 46) and 6 <= x <= 42 and hash01(x, 99) > 0.18
    if in_canopy and not (trunk or in_branch):
        if hash01(x * 3, y * 7) > 0.94:  # azeitonas azul-vivo
            return lerp((96, 128, 58), (52, 82, 40), t)  # azeitonas verdes
        shade = hash01(x, y * 2)
        # luz no topo da copa, sombra embaixo (gradiente azul)
        light = max(0.0, 1.0 - y / 24.0)
        if shade < 0.35:
            return lerp(base, (196, 218, 154), 0.35 + 0.4 * light)  # folhas ao sol
        if shade > 0.78 or y > 19:
            return lerp(base, (44, 74, 38), 0.5)  # folhas em sombra
        return base
    if trunk or in_branch or roots:
        if knot:
            return (38, 24, 14)  # oco/no escuro do tronco
        color = lerp((130, 94, 62), (74, 50, 32), t)  # tronco marrom
        if groove:
            color = lerp(color, (52, 34, 20), 0.65)  # sulcos da casca
        if highlight:
            color = lerp(color, (176, 140, 98), 0.55)  # luz no tronco
        return color
    if ground:
        return lerp((110, 92, 58), (70, 58, 36), t)  # solo marrom
    return None

def render():
    px = bytearray(S * S * 4)
    for gy in range(GRID):
        for gx in range(GRID):
            color = cell_color(gx, gy)
            if color is None:
                continue
            for y in range(round(gy * CELL), round((gy + 1) * CELL)):
                base = (y * S + round(gx * CELL)) * 4
                for x in range(round((gx + 1) * CELL) - round(gx * CELL)):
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
            rects.append('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" fill="#%02x%02x%02x"/>'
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
