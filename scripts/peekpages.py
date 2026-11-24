"""Lee los volcados [peek] de DIVAEX_PEEK y muestra, cuando cambian, los campos de las
páginas de la lista de canciones (objeto 0x08D21560, 2 páginas de 368 bytes):
estado +308, subestado +312, temporizador +260 (float) y las banderas +0 y +24.

    python scripts/peekpages.py build/bench/panel.txt [base_hex] [ms_por_muestra]
"""
import re
import struct
import sys

path = sys.argv[1]
base = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x08D21560
step = float(sys.argv[3]) if len(sys.argv) > 3 else 500.0
size = 736

snaps, cur = [], {}
for line in open(path, encoding="utf-8", errors="replace"):
    m = re.match(r"\[peek\] ([0-9A-F]{8}):((?: [0-9A-F]{8})+)", line)
    if not m:
        continue
    a = int(m.group(1), 16)
    for i, w in enumerate(m.group(2).split()):
        cur[a + 4 * i] = int(w, 16)
    if a == base + size - 16:
        snaps.append(cur)
        cur = {}


def f(v):
    return struct.unpack("<f", struct.pack("<I", v))[0]


prev = None
for i, s in enumerate(snaps):
    row = []
    for p in (0, 1):
        b = base + 368 * p
        if b + 312 not in s:
            continue
        row.append("p%d est=%d sub=%d t=%.2f f0=%02X f24=%02X" % (
            p, s[b + 308], s[b + 312], f(s[b + 260]), s[b] & 0xFF, s[b + 24] & 0xFF))
    line = " | ".join(row)
    if line != prev:
        print("%6.1fs  %s" % ((i + 1) * step / 1000.0, line))
        prev = line
