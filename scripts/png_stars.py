#!/usr/bin/env python3
"""Star-field statistics for the night-sky capture test.

Prints:
    lit=<count> pct=<percent> maxrun=<px>

`lit` counts pixels above a luminance threshold, `maxrun` is the longest
horizontal run of consecutive lit pixels. A correct direction-space star field
produces a few thousand round dots (short runs); the two historical bugs
(world-position / screen-position hashing) produced per-pixel noise that
streaked into long runs along the horizon when the camera rotated.

Exit 0 on success, 2 when the image cannot be read.
"""
import sys

from png_diff import read_png

THRESHOLD = 60.0


def main():
    if len(sys.argv) != 2:
        print("usage: png_stars.py IMAGE.png", file=sys.stderr)
        return 2
    try:
        w, h, ch, px = read_png(sys.argv[1])
    except Exception as exc:  # noqa: BLE001 - CLI tool, print the reason
        print(f"error: {exc}", file=sys.stderr)
        return 2
    lit = 0
    max_run = 0
    for y in range(h):
        run = 0
        base = y * w * ch
        for x in range(w):
            i = base + x * ch
            lum = (px[i] + px[i + 1] + px[i + 2]) / 3.0
            if lum > THRESHOLD:
                lit += 1
                run += 1
                if run > max_run:
                    max_run = run
            else:
                run = 0
    print(f"lit={lit} pct={100.0 * lit / (w * h):.4f} maxrun={max_run}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
