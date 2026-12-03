#!/usr/bin/env python3
"""Dependency-free PNG statistics for the atmosphere A/B captures.

Prints a single line:
    pixels=<w>x<h> mean=<mean abs diff per channel> differing=<pct> max=<max channel diff>

Used by scripts/test_atmosphere.sh to assert, without a golden-image
dependency, that
  * enabling the atmosphere actually changes the frame,
  * raising the fog density changes it more,
  * a quality tier change stays small (the model, not the sampling, drives it).

Exit status 0 on success, 2 when the images cannot be read/compared (size
mismatch), so the shell script can distinguish "no difference" from "broken
capture".
"""
import struct
import sys
import zlib


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    i = 8
    idat = b""
    w = h = ct = None
    while i < len(data):
        length = struct.unpack(">I", data[i:i + 4])[0]
        typ = data[i + 4:i + 8]
        chunk = data[i + 8:i + 8 + length]
        i += 12 + length
        if typ == b"IHDR":
            w, h, _bd, ct = struct.unpack(">IIBB", chunk[:10])
        elif typ == b"IDAT":
            idat += chunk
        elif typ == b"IEND":
            break
    raw = zlib.decompress(idat)
    ch = {0: 1, 2: 3, 4: 2, 6: 4}[ct]
    stride = w * ch
    out = bytearray()
    prev = bytearray(stride)
    pos = 0
    for _ in range(h):
        f = raw[pos]
        pos += 1
        line = bytearray(raw[pos:pos + stride])
        pos += stride
        if f == 1:
            for x in range(ch, stride):
                line[x] = (line[x] + line[x - ch]) & 255
        elif f == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 255
        elif f == 3:
            for x in range(stride):
                a = line[x - ch] if x >= ch else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
        elif f == 4:
            for x in range(stride):
                a = line[x - ch] if x >= ch else 0
                b = prev[x]
                c = prev[x - ch] if x >= ch else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        out += line
        prev = line
    return w, h, ch, bytes(out)


def main():
    if len(sys.argv) != 3:
        print("usage: png_diff.py A.png B.png", file=sys.stderr)
        return 2
    try:
        w, h, ch, a = read_png(sys.argv[1])
        w2, h2, ch2, b = read_png(sys.argv[2])
    except Exception as exc:  # noqa: BLE001 - CLI tool, print the reason
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if (w, h) != (w2, h2):
        print(f"error: size mismatch {w}x{h} vs {w2}x{h2}", file=sys.stderr)
        return 2
    n = w * h
    total = 0
    differing = 0
    maxd = 0
    for i in range(0, n * ch, ch):
        d = abs(a[i] - b[i]) + abs(a[i + 1] - b[i + 1]) + abs(a[i + 2] - b[i + 2])
        total += d
        if d > 6:
            differing += 1
        if d > maxd:
            maxd = d
    print(f"pixels={w}x{h} mean={total / (n * 3):.4f} "
          f"differing={100.0 * differing / n:.4f} max={maxd}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
