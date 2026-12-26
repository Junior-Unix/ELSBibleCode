#!/usr/bin/env python3
"""Icone do app (ferramenta Python; o app e C puro): oliveira 8-bit
renderizada da foto assets/olive-reference.png para SVG pixel + PNG/ICNS.
Silhueta natural da foto (copa irregular, tronco fino retorcido), sem
formato de cogumelo/bomba atomica. Sem dependencias."""
import struct, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
S, GRID = 1024, 64

def read_png(path):
    data = Path(path).read_bytes()
    assert data[:8] == b'\x89PNG\r\n\x1a\n'
    pos, idat, w, h, depth, ctype = 8, bytearray(), 0, 0, 8, 6
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos+8]); pos += 8
        chunk = data[pos:pos+length]; pos += length + 4
        if kind == b'IHDR':
            w, h, depth, ctype = struct.unpack('>IIBB', chunk[:10])
        elif kind == b'IDAT':
            idat += chunk
        elif kind == b'IEND':
            break
    assert depth == 8 and ctype in (2, 6), (depth, ctype)
    ch = 4 if ctype == 6 else 3
    raw = zlib.decompress(bytes(idat))
    stride = w * ch
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        filt = raw[p]; p += 1
        line = bytearray(raw[p:p+stride]); p += stride
        for i in range(stride):
            a = line[i-ch] if i >= ch else 0
            b = prev[i]
            c = prev[i-ch] if i >= ch else 0
            if filt == 1: line[i] = (line[i] + a) & 255
            elif filt == 2: line[i] = (line[i] + b) & 255
            elif filt == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif filt == 4:
                pa, pb, pc = abs(b-c), abs(a-c), abs(a+b-2*c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        prev = line
        for x in range(w):
            i, o = x * ch, (y * w + x) * 4
            out[o:o+3] = line[i:i+3]
            out[o+3] = line[i+3] if ch == 4 else 255
    return w, h, out

def is_background(r, g, b):
    return min(r, g, b) > 218 and max(r, g, b) - min(r, g, b) < 26

def pixel_grid():
    w, h, px = read_png(ROOT / 'assets' / 'olive-reference.png')
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 4
            if not is_background(px[i], px[i+1], px[i+2]):
                xs.append(x); ys.append(y)
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    side = max(x1 - x0, y1 - y0) + 1
    pad = side // 20
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    side += pad * 2
    x0, y0 = cx - side / 2, cy - side / 2
    cells = []
    for gy in range(GRID):
        row = []
        for gx in range(GRID):
            sx0, sx1 = int(x0 + gx * side / GRID), int(x0 + (gx + 1) * side / GRID)
            sy0, sy1 = int(y0 + gy * side / GRID), int(y0 + (gy + 1) * side / GRID)
            acc, n, total = [0, 0, 0], 0, 0
            for yy in range(max(0, sy0), min(h, sy1)):
                for xx in range(max(0, sx0), min(w, sx1)):
                    total += 1
                    i = (yy * w + xx) * 4
                    if is_background(px[i], px[i+1], px[i+2]):
                        continue
                    for c in range(3): acc[c] += px[i+c]
                    n += 1
            if total == 0 or n / total < 0.16:
                row.append(None); continue
            color = tuple(max(0, min(255, round((((acc[c] / n) - 128) * 1.3 + 104) / 24) * 24)) for c in range(3))
            row.append(color)
        cells.append(row)
    # remove componentes isolados (marca d'agua/artefatos da foto)
    seen = [[False] * GRID for _ in range(GRID)]
    for sy in range(GRID):
        for sx in range(GRID):
            if cells[sy][sx] is None or seen[sy][sx]:
                continue
            stack, comp = [(sx, sy)], []
            seen[sy][sx] = True
            while stack:
                x, y = stack.pop(); comp.append((x, y))
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        nx, ny = x + dx, y + dy
                        if 0 <= nx < GRID and 0 <= ny < GRID and not seen[ny][nx] and cells[ny][nx] is not None:
                            seen[ny][nx] = True; stack.append((nx, ny))
            if len(comp) < 24:
                for x, y in comp:
                    cells[y][x] = None
    print('foto', w, h, 'recorte', round(x0), round(y0), side)
    return cells

def render(cells):
    px = bytearray(S * S * 4)
    cell = S / GRID
    for gy, row in enumerate(cells):
        for gx, color in enumerate(row):
            if color is None: continue
            for y in range(round(gy * cell), round((gy + 1) * cell)):
                base = (y * S + round(gx * cell)) * 4
                for x in range(round((gx + 1) * cell) - round(gx * cell)):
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
                    for c in range(4): acc[c] += px[i+c]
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

def write_svg(cells):
    cell = S / GRID; rects = []
    for gy, row in enumerate(cells):
        gx = 0
        while gx < GRID:
            color = row[gx]
            if color is None:
                gx += 1; continue
            start = gx
            while gx < GRID and row[gx] == color: gx += 1
            rects.append('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" fill="#%02x%02x%02x"/>'
                         % (start * cell, gy * cell, (gx - start) * cell, cell, *color))
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" shape-rendering="crispEdges">'
           + ''.join(rects) + '</svg>\n')
    (ROOT / 'assets' / 'AppIcon.svg').write_text(svg)
    print('AppIcon.svg rects', len(rects))

def main():
    cells = pixel_grid()
    px = render(cells)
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
    write_svg(cells)
    print('AppIcon.icns', len(icns))

if __name__ == '__main__':
    main()
