#!/usr/bin/env python3
"""Setzt BMP-Bilder (320x240, 24 Bit) zu einem PNG-Bogen zusammen. Aufruf: bogen.py ausgabe.png bild.bmp ..."""
import sys, zlib, struct
files = sys.argv[2:]; W = 3; H = (len(files) + W - 1) // W
rows = [bytearray(W * 324 * 3) for _ in range(H * 244)]
for i, f in enumerate(files):
    d = open(f, 'rb').read()[54:]
    for y in range(240):
        r = bytearray(d[(239 - y) * 960:(240 - y) * 960]); r[0::3], r[2::3] = r[2::3], r[0::3]
        rows[i // W * 244 + y][i % W * 972:i % W * 972 + 960] = r
c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[1], 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', W * 324, H * 244, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(b''.join(b'\0' + bytes(r) for r in rows))) + c(b'IEND', b''))
