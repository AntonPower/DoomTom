#!/usr/bin/env python3
"""Baut das Symbol fuer das TomTom-Menue aus dem Doom-Schriftzug (M_DOOM) der WAD-Datei.
Laut Programm ttn: BMP, unkomprimiert, 24 Bit, hoechstens 90 x 60, im Ordner SdkRegistry, Name im 3. Feld der COMMAND-Zeile.
Reines Rot (255, 0, 0) zeichnet ttn nicht, es ist die durchsichtige Farbe. Halbdurchsichtig gibt es nicht.
Aufruf: symbol.py doom1.wad ausgabe.bmp"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
n, o = struct.unpack('<II', d[4:12]); lump = {}
for i in range(n):
    p, l, name = struct.unpack('<II8s', d[o + 16 * i:o + 16 * i + 16]); lump.setdefault(name.rstrip(b'\0').decode('latin-1'), d[p:p + l])
pal = lump['PLAYPAL'][:768]; g = lump['M_DOOM']; w, h = struct.unpack('<HH', g[:4])
W, H = 90, 60
px = [[None] * w for _ in range(h)]
for x in range(w):
    q = struct.unpack_from('<I', g, 8 + 4 * x)[0]
    while g[q] != 255:
        for k in range(g[q + 1]): c = g[q + 3 + k]; px[g[q] + k][x] = pal[3 * c:3 * c + 3]
        q += g[q + 1] + 4
s = max(w / W, h / H); x0 = (W - w / s) / 2; y0 = (H - h / s) / 2; N = 6
rows = []
for y in range(H):
    r = bytearray()
    for x in range(W):
        a = [0, 0, 0]; m = 0
        for j in range(N):
            for i in range(N):
                u = int((x + (i + .5) / N - x0) * s // 1); v = int((y + (j + .5) / N - y0) * s // 1)
                if 0 <= u < w and 0 <= v < h and px[v][u]:
                    m += 1
                    for k in range(3): a[k] += px[v][u][k]
        c = [q // m for q in a] if 2 * m >= N * N else [255, 0, 0]
        if 2 * m >= N * N and c[0] >= 248 and c[1] < 4 and c[2] < 8: c[0] = 240      # Schrift nie durchsichtig
        r += bytes(reversed(c))
    rows.append(bytes(r) + b'\0' * (-len(r) % 4))
body = b''.join(reversed(rows))
open(sys.argv[2], 'wb').write(b'BM' + struct.pack('<IHHI', 54 + len(body), 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, W, H, 1, 24, 0, len(body), 2835, 2835, 0, 0) + body)
print(w, h, '->', W, H, 'Massstab', round(s, 2))
